//! One ordinary ZIP holding the encrypted Notes files and copies of the managed library files.
//! Notes stay encrypted inside it. A restore checks the whole backup first and only ever adds.
use crate::{
    documents::Positioned,
    download::check_space,
    media::{MediaError, MediaFile, MediaStore},
    notes::{Notes, NotesError, Unlock},
    pack::{PackError, PackSource},
};
use serde::{Deserialize, Serialize};
use sha2::{Digest, Sha256};
use std::{
    collections::HashSet,
    fs::File,
    io::{Read, Write},
    path::Path,
    sync::Arc,
};
use zip::{write::SimpleFileOptions, CompressionMethod, ZipArchive, ZipWriter};

const MANIFEST: &str = "tonalli-backup.json";
const VERSION: u32 = 1;
const MAX_MANIFEST: u64 = 32 * 1024 * 1024;
const NOTES: &str = "notes/notes.db";
const KEYS: &str = "notes/notes.keys";
/// Where new backups appear in the library.
const FOLDER: &str = "Backups";

#[derive(Debug, thiserror::Error)]
pub enum BackupError {
    #[error("This file is not a Tonalli backup")]
    NotBackup,
    #[error("The backup is incomplete or damaged; nothing was restored")]
    Damaged,
    #[error("This backup was made by a newer version")]
    Newer,
    #[error("The password does not open the notes in this backup")]
    BackupPassword,
    #[error("The notes already on this device need their own password")]
    CurrentPassword,
    #[error(transparent)]
    Notes(#[from] NotesError),
    #[error(transparent)]
    Media(#[from] MediaError),
}
impl From<PackError> for BackupError {
    fn from(error: PackError) -> Self {
        Self::Media(error.into())
    }
}
impl From<std::io::Error> for BackupError {
    fn from(error: std::io::Error) -> Self {
        Self::Media(error.into())
    }
}
/// A ZIP error while writing is a disk error.
fn written(error: zip::result::ZipError) -> BackupError {
    PackError::Io(error.to_string()).into()
}

#[derive(Clone, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
struct Entry {
    path: String,
    bytes: u64,
    sha256: String,
}
#[derive(Clone, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
struct FileEntry {
    name: String,
    folder: String,
    #[serde(flatten)]
    entry: Entry,
}
#[derive(Serialize, Deserialize)]
struct Manifest {
    version: u32,
    notes: Vec<Entry>,
    files: Vec<FileEntry>,
}

/// Recognised by content, so a renamed backup is still never shared or nested.
pub fn is_backup(source: &dyn PackSource) -> bool {
    let mut header = [0; 30 + MANIFEST.len()];
    let mut filled = 0;
    while filled < header.len() {
        match source.read_at(filled as u64, &mut header[filled..]) {
            Ok(count) if count > 0 && count <= header.len() - filled => filled += count,
            _ => return false,
        }
    }
    header.starts_with(b"PK\x03\x04") && &header[30..] == MANIFEST.as_bytes()
}

fn copy_hashed(input: &mut impl Read, output: &mut impl Write) -> std::io::Result<(u64, String)> {
    let mut buffer = [0; 65536];
    let (mut bytes, mut hasher) = (0, Sha256::new());
    loop {
        let count = input.read(&mut buffer)?;
        if count == 0 {
            return Ok((bytes, format!("{:x}", hasher.finalize())));
        }
        hasher.update(&buffer[..count]);
        output.write_all(&buffer[..count])?;
        bytes += count as u64;
    }
}

#[derive(Debug, Serialize)]
pub struct Created {
    pub file: MediaFile,
    pub files: usize,
    pub notes: bool,
}

/// `notes` is a directory filled by [`Notes::copy_encrypted`], when Notes exist.
pub fn create(
    root: &Path,
    store: &MediaStore,
    date: &str,
    notes: Option<&Path>,
) -> Result<Created, BackupError> {
    if date.len() != 10
        || !date.bytes().enumerate().all(|(index, byte)| match index {
            4 | 7 => byte == b'-',
            _ => byte.is_ascii_digit(),
        })
    {
        return Err(MediaError::Invalid.into());
    }
    let mut manifest = Manifest {
        version: VERSION,
        notes: vec![],
        files: vec![],
    };
    if let Some(directory) = notes {
        for path in [NOTES, KEYS] {
            let mut file = File::open(directory.join(path.trim_start_matches("notes/")))?;
            let (bytes, sha256) = copy_hashed(&mut file, &mut std::io::sink())?;
            manifest.notes.push(Entry {
                path: path.into(),
                bytes,
                sha256,
            });
        }
    }
    let mut used = HashSet::new();
    let mut ids = vec![];
    for row in store.list()? {
        if is_backup(store.source(&row.id)?.as_ref()) {
            continue;
        }
        // Readable paths, so the files can also be taken out with any ZIP program.
        let folder = if row.folder.is_empty() {
            "files".into()
        } else {
            format!("files/{}", row.folder)
        };
        let mut path = format!("{folder}/{}", row.name);
        let mut copy = 1;
        while !used.insert(path.to_lowercase()) {
            copy += 1;
            path = format!("{folder}/({copy}) {}", row.name);
        }
        ids.push(row.id);
        manifest.files.push(FileEntry {
            name: row.name,
            folder: row.folder,
            entry: Entry {
                path,
                bytes: row.bytes,
                sha256: row.sha256,
            },
        });
    }
    let header = serde_json::to_vec_pretty(&manifest)
        .map_err(|error| PackError::Corrupt(error.to_string()))?;
    let entries = || {
        manifest
            .notes
            .iter()
            .chain(manifest.files.iter().map(|file| &file.entry))
    };
    let total = entries().fold(header.len() as u64, |sum, entry| {
        sum.saturating_add(entry.bytes).saturating_add(4096)
    });
    check_space(fs2::available_space(root)?, total)?;

    let upload = store.begin(&format!("tonalli-backup-{date}.zip"), FOLDER)?;
    let mut archive = ZipWriter::new(upload.file()?);
    let stored = SimpleFileOptions::default().compression_method(CompressionMethod::Stored);
    archive.start_file(MANIFEST, stored).map_err(written)?;
    archive.write_all(&header)?;
    let mut write = |entry: &Entry, input: &mut dyn Read| -> Result<(), BackupError> {
        let options = stored.large_file(entry.bytes >= u32::MAX as u64);
        archive
            .start_file(entry.path.as_str(), options)
            .map_err(written)?;
        let (bytes, sha256) = copy_hashed(&mut &mut *input, &mut archive)?;
        if bytes != entry.bytes || sha256 != entry.sha256 {
            return Err(PackError::Checksum.into());
        }
        Ok(())
    };
    if let Some(directory) = notes {
        for entry in &manifest.notes {
            let mut file = File::open(directory.join(entry.path.trim_start_matches("notes/")))?;
            write(entry, &mut file)?;
        }
    }
    for (file, id) in manifest.files.iter().zip(&ids) {
        write(&file.entry, &mut Positioned::whole(store.source(id)?))?;
    }
    archive.finish().map_err(written)?.sync_all()?;
    Ok(Created {
        file: upload.finish()?,
        files: manifest.files.len(),
        notes: notes.is_some(),
    })
}

#[derive(Debug, Default, PartialEq, Eq, Serialize)]
pub struct RestoredFiles {
    pub added: usize,
    pub kept: usize,
}

/// A backup whose every entry has already been checked.
pub struct Backup {
    archive: ZipArchive<Positioned>,
    manifest: Manifest,
}
impl Backup {
    pub fn open(source: Arc<dyn PackSource>) -> Result<Self, BackupError> {
        if !is_backup(source.as_ref()) {
            return Err(BackupError::NotBackup);
        }
        let damaged = |_| BackupError::Damaged;
        let mut archive = ZipArchive::new(Positioned::whole(source)).map_err(damaged)?;
        let mut header = vec![];
        archive
            .by_name(MANIFEST)
            .map_err(damaged)?
            .take(MAX_MANIFEST + 1)
            .read_to_end(&mut header)
            .map_err(|_| BackupError::Damaged)?;
        if header.len() as u64 > MAX_MANIFEST {
            return Err(BackupError::Damaged);
        }
        #[derive(Deserialize)]
        struct Version {
            version: u32,
        }
        let version: Version = serde_json::from_slice(&header).map_err(|_| BackupError::Damaged)?;
        if version.version > VERSION {
            return Err(BackupError::Newer);
        }
        let manifest: Manifest =
            serde_json::from_slice(&header).map_err(|_| BackupError::Damaged)?;
        let notes: Vec<_> = manifest.notes.iter().map(|e| e.path.as_str()).collect();
        if !(notes.is_empty() || notes == [NOTES, KEYS])
            || manifest
                .files
                .iter()
                .any(|file| !crate::media::valid_destination(&file.name, &file.folder))
        {
            return Err(BackupError::Damaged);
        }
        let mut backup = Self { archive, manifest };
        let entries: Vec<_> = backup
            .manifest
            .notes
            .iter()
            .chain(backup.manifest.files.iter().map(|file| &file.entry))
            .cloned()
            .collect();
        for entry in &entries {
            backup.extract(entry, &mut std::io::sink())?;
        }
        Ok(backup)
    }
    pub fn has_notes(&self) -> bool {
        !self.manifest.notes.is_empty()
    }
    fn extract(&mut self, entry: &Entry, output: &mut impl Write) -> Result<(), BackupError> {
        let mut input = self
            .archive
            .by_name(&entry.path)
            .map_err(|_| BackupError::Damaged)?;
        // Backups are never compressed, so a small file cannot expand into a huge one.
        if input.compression() != CompressionMethod::Stored || input.size() != entry.bytes {
            return Err(BackupError::Damaged);
        }
        let mut buffer = [0; 65536];
        let (mut bytes, mut hasher) = (0u64, Sha256::new());
        loop {
            // A bad source is a damaged backup; a failed write keeps its own error.
            let count = input.read(&mut buffer).map_err(|_| BackupError::Damaged)?;
            if count == 0 {
                break;
            }
            bytes += count as u64;
            hasher.update(&buffer[..count]);
            output.write_all(&buffer[..count])?;
        }
        if bytes != entry.bytes || format!("{:x}", hasher.finalize()) != entry.sha256 {
            return Err(BackupError::Damaged);
        }
        Ok(())
    }

    /// Adds the backed-up notes. `open` is the unlocked vault here, if any; otherwise an existing
    /// vault is opened with `current`. Notes already present are not duplicated or replaced.
    pub fn restore_notes(
        &mut self,
        vault: &Path,
        unlock: Unlock<'_>,
        open: Option<&Notes>,
        current: Option<&str>,
    ) -> Result<usize, BackupError> {
        let root = vault.parent().ok_or(BackupError::Damaged)?;
        let entries = self.manifest.notes.clone();
        check_space(
            fs2::available_space(root)?,
            entries
                .iter()
                .fold(0, |sum: u64, entry| sum.saturating_add(entry.bytes))
                .saturating_mul(2),
        )?;
        // Both files are still encrypted while staged.
        let staged = tempfile::Builder::new()
            .prefix(".notes-restore-")
            .tempdir_in(root)?;
        for entry in &entries {
            let path = staged.path().join(entry.path.trim_start_matches("notes/"));
            let mut file = File::create_new(path)?;
            self.extract(entry, &mut file)?;
            file.sync_all()?;
        }
        let database = staged.path().join("notes.db");
        let incoming = Notes::open(&database, unlock).map_err(|error| match error {
            NotesError::UnlockFailed => BackupError::BackupPassword,
            other => other.into(),
        })?;
        let notes = incoming.search("")?;
        drop(incoming);
        if !vault.try_exists()? {
            Notes::install_copy(&database, vault)?;
            return Ok(notes.len());
        }
        if let Some(open) = open {
            return Ok(open.merge(&notes)?);
        }
        let current = current.ok_or(BackupError::CurrentPassword)?;
        let existing =
            Notes::open(vault, Unlock::Passphrase(current)).map_err(|error| match error {
                NotesError::UnlockFailed => BackupError::CurrentPassword,
                other => other.into(),
            })?;
        Ok(existing.merge(&notes)?)
    }

    /// Adds files that are not already here; never replaces or removes one.
    pub fn restore_files(
        &mut self,
        root: &Path,
        store: &MediaStore,
    ) -> Result<RestoredFiles, BackupError> {
        let rows = store.list()?;
        let present: HashSet<_> = rows
            .into_iter()
            .map(|row| (row.folder, row.name, row.sha256))
            .collect();
        let total = self.manifest.files.len();
        let missing: Vec<_> = self
            .manifest
            .files
            .iter()
            .filter(|file| {
                !present.contains(&(
                    file.folder.clone(),
                    file.name.clone(),
                    file.entry.sha256.clone(),
                ))
            })
            .cloned()
            .collect();
        if present.len() + missing.len() > crate::media::MAX_FILES {
            return Err(MediaError::Invalid.into());
        }
        check_space(
            fs2::available_space(root)?,
            missing
                .iter()
                .fold(0, |sum: u64, file| sum.saturating_add(file.entry.bytes)),
        )?;
        for file in &missing {
            let upload = store.begin(&file.name, &file.folder)?;
            self.extract(&file.entry, &mut upload.file()?)?;
            upload.finish()?;
        }
        Ok(RestoredFiles {
            added: missing.len(),
            kept: total - missing.len(),
        })
    }
}
