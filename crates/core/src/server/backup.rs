//! Backup and restore for this device's own app; never mounted on the LAN content router.
use super::{
    files::{error as media_error, locked, token},
    notes::{error as notes_error, Problem, MAX_INPUT},
    ServerState,
};
use crate::{
    backup::{self, Backup, BackupError},
    media::{MediaError, MediaStore},
    notes::{Notes, Unlock},
};
use axum::{
    extract::State,
    http::{HeaderMap, StatusCode},
    response::{IntoResponse, Response},
    Json,
};
use serde::Deserialize;
use serde_json::{json, Value};
use std::sync::Arc;
use zeroize::Zeroizing;

enum Failure {
    Locked,
    Notes(Problem),
    Backup(BackupError),
}
impl<T: Into<BackupError>> From<T> for Failure {
    fn from(error: T) -> Self {
        Self::Backup(error.into())
    }
}
fn problem(error: BackupError) -> Result<Problem, MediaError> {
    Ok(match error {
        BackupError::NotBackup => (StatusCode::BAD_REQUEST, "not_backup"),
        BackupError::Damaged => (StatusCode::UNPROCESSABLE_ENTITY, "backup_damaged"),
        BackupError::Newer => (StatusCode::CONFLICT, "backup_newer"),
        BackupError::BackupPassword => (StatusCode::CONFLICT, "backup_password"),
        BackupError::CurrentPassword => (StatusCode::CONFLICT, "current_password"),
        BackupError::Notes(error) => notes_error(error),
        BackupError::Media(error) => return Err(error),
    })
}
fn response(failure: Failure) -> Response {
    let (status, code) = match failure {
        Failure::Locked => return locked(),
        Failure::Notes(problem) => problem,
        Failure::Backup(error) => match problem(error) {
            Ok(problem) => problem,
            Err(error) => return media_error(error),
        },
    };
    (status, Json(json!({"error":code}))).into_response()
}
async fn work(
    state: Arc<ServerState>,
    headers: HeaderMap,
    operation: impl FnOnce(&ServerState, MediaStore) -> Result<Value, Failure> + Send + 'static,
) -> Response {
    let result = tokio::task::spawn_blocking(move || {
        if !state.admin.permits(&token(&headers)) {
            return Err(Failure::Locked);
        }
        operation(&state, MediaStore::open(&state.data_dir)?)
    })
    .await;
    match result {
        Ok(Ok(value)) => Json(value).into_response(),
        Ok(Err(failure)) => response(failure),
        Err(_) => media_error(MediaError::Catalog),
    }
}

#[derive(Deserialize)]
#[serde(deny_unknown_fields)]
pub(super) struct Create {
    /// The user's local day, only used in the file name.
    date: String,
}
pub(super) async fn create(
    State(state): State<Arc<ServerState>>,
    headers: HeaderMap,
    Json(body): Json<Create>,
) -> Response {
    work(state, headers, move |state, store| {
        let staged = tempfile::Builder::new()
            .prefix(".notes-backup-")
            .tempdir_in(&state.data_dir)?;
        // Holding the vault keeps every writer out while the encrypted files are copied.
        let notes = state
            .notes
            .run(state.notes.admission(), |_| {
                Notes::copy_encrypted(&state.data_dir.join("notes.db"), staged.path())
                    .map_err(notes_error)
            })
            .map_err(Failure::Notes)?;
        let created = backup::create(
            &state.data_dir,
            &store,
            &body.date,
            notes.then(|| staged.path()),
        )?;
        Ok(json!(created))
    })
    .await
}

#[derive(Deserialize)]
#[serde(deny_unknown_fields)]
pub(super) struct Restore {
    id: String,
    passphrase: Option<String>,
    recovery_key: Option<String>,
    /// Only needed when this device already has notes under a different password.
    current_passphrase: Option<String>,
}
pub(super) async fn restore(
    State(state): State<Arc<ServerState>>,
    headers: HeaderMap,
    Json(body): Json<Restore>,
) -> Response {
    let passphrase = body.passphrase.map(Zeroizing::new);
    let recovery = body.recovery_key.map(Zeroizing::new);
    let current = body.current_passphrase.map(Zeroizing::new);
    let long = |value: &Option<Zeroizing<String>>| {
        value.as_ref().is_some_and(|text| text.len() > MAX_INPUT)
    };
    if passphrase.is_some() && recovery.is_some()
        || long(&passphrase)
        || long(&recovery)
        || long(&current)
    {
        return response(Failure::Notes((StatusCode::BAD_REQUEST, "invalid_request")));
    }
    let key = token(&headers);
    work(state, headers, move |state, store| {
        let mut backup = Backup::open(store.source(&body.id)?)?;
        // Checking a large backup takes a while; permission may have ended meanwhile.
        if !state.admin.permits(&key) {
            return Err(Failure::Locked);
        }
        let notes = if !backup.has_notes() {
            json!({"status":"none"})
        } else if passphrase.is_none() && recovery.is_none() {
            json!({"status":"skipped"})
        } else {
            let recovery = match recovery {
                Some(text) => Some(text.parse().map_err(|_| BackupError::BackupPassword)?),
                None => None,
            };
            let unlock = match (&passphrase, &recovery) {
                (_, Some(key)) => Unlock::Recovery(key),
                (Some(text), None) => Unlock::Passphrase(text),
                (None, None) => return Err(BackupError::BackupPassword.into()),
            };
            // Most people use one password, so the backup's is tried here before asking.
            let current = current.as_ref().or(passphrase.as_ref());
            let added = state
                .notes
                .run(state.notes.admission(), |slot| {
                    backup
                        .restore_notes(
                            &state.data_dir.join("notes.db"),
                            unlock,
                            slot.as_ref(),
                            current.map(|text| text.as_str()),
                        )
                        .map_err(|error| {
                            problem(error).unwrap_or_else(|error| match error {
                                MediaError::Pack(crate::pack::PackError::NoSpace) => {
                                    (StatusCode::CONFLICT, "storage_full")
                                }
                                _ => (StatusCode::CONFLICT, "notes_unavailable"),
                            })
                        })
                })
                .map_err(Failure::Notes)?;
            json!({"status":"restored","added":added})
        };
        let files = backup.restore_files(&state.data_dir, &store)?;
        Ok(json!({"notes":notes,"files":files}))
    })
    .await
}
