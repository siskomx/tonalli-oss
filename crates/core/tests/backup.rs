//! Backup and restore through the same local HTTP API the app uses.
use reqwest::{
    blocking::Client,
    header::{COOKIE, SET_COOKIE},
    Method,
};
use serde_json::{json, Value};
use std::{fs, io::Write, path::PathBuf, sync::Arc};
use tonalli_core::{
    media::MediaStore,
    notes::{Notes, Unlock},
    server::{LoopbackServer, PackRegistry, SharedMedia},
};

struct Device {
    root: tempfile::TempDir,
    server: LoopbackServer,
    client: Client,
    cookie: String,
    csrf: String,
    admin: String,
}
impl Device {
    fn new() -> Self {
        let root = tempfile::tempdir().unwrap();
        let web = root.path().join("web");
        fs::create_dir_all(&web).unwrap();
        fs::write(web.join("index.html"), "fixture").unwrap();
        let server = LoopbackServer::start(
            Arc::new(PackRegistry::default()),
            root.path().join("data"),
            web,
        )
        .unwrap();
        let client = Client::builder()
            .redirect(reqwest::redirect::Policy::none())
            .build()
            .unwrap();
        let launch = client.get(server.info().launch_url).send().unwrap();
        let cookie = launch
            .headers()
            .get_all(SET_COOKIE)
            .iter()
            .map(|x| x.to_str().unwrap().split(';').next().unwrap())
            .collect::<Vec<_>>()
            .join("; ");
        let mut device = Self {
            root,
            server,
            client,
            cookie,
            csrf: String::new(),
            admin: String::new(),
        };
        device.csrf = device.call(Method::GET, "/api/session", None).1["csrf"]
            .as_str()
            .unwrap()
            .into();
        device.admin = device.call(Method::POST, "/api/admin/open", None).1["token"]
            .as_str()
            .unwrap()
            .into();
        device
    }
    fn call(&self, method: Method, path: &str, body: Option<Value>) -> (u16, Value) {
        let mut request = self
            .client
            .request(
                method,
                format!("http://127.0.0.1:{}{path}", self.server.info().port),
            )
            .header(COOKIE, &self.cookie)
            .header("Sec-Fetch-Dest", "empty")
            .header("X-Tonalli-Csrf", &self.csrf)
            .header("X-Tonalli-Admin", &self.admin);
        if let Some(body) = body {
            request = request.json(&body);
        }
        let reply = request.send().unwrap();
        (reply.status().as_u16(), reply.json().unwrap_or(Value::Null))
    }
    fn post(&self, path: &str, body: Value) -> (u16, Value) {
        self.call(Method::POST, path, Some(body))
    }
    fn data(&self) -> PathBuf {
        self.root.path().join("data")
    }
    fn store(&self) -> MediaStore {
        MediaStore::open(&self.data()).unwrap()
    }
    fn add_file(&self, name: &str, folder: &str, bytes: &[u8]) -> String {
        let upload = self.store().begin(name, folder).unwrap();
        upload.file().unwrap().write_all(bytes).unwrap();
        upload.finish().unwrap().id
    }
    fn backup(&self) -> (Value, Vec<u8>) {
        let (status, value) = self.post("/api/backup", json!({"date":"2026-12-23"}));
        assert_eq!(status, 200, "{value}");
        let mut bytes = vec![];
        self.store()
            .export_to(value["file"]["id"].as_str().unwrap(), &mut bytes)
            .unwrap();
        (value, bytes)
    }
    fn notes(&self, passphrase: &str) -> Vec<(String, String)> {
        Notes::open(
            &self.data().join("notes.db"),
            Unlock::Passphrase(passphrase),
        )
        .unwrap()
        .search("")
        .unwrap()
        .into_iter()
        .map(|note| (note.title, note.body))
        .collect()
    }
    /// Library entries, so a refused restore can be shown to add nothing.
    fn names(&self) -> Vec<(String, String)> {
        self.store()
            .list()
            .unwrap()
            .into_iter()
            .map(|file| (file.folder, file.name))
            .collect()
    }
}
fn source() -> (Device, Vec<u8>) {
    let device = Device::new();
    assert_eq!(
        device
            .post("/api/notes/create", json!({"passphrase":"first password"}))
            .0,
        201
    );
    assert_eq!(
        device
            .post(
                "/api/notes",
                json!({"title":"Agua","body":"PLAINTEXT-MARKER"})
            )
            .0,
        201
    );
    device.add_file("receta.txt", "Cocina", b"pozole");
    device.add_file("receta.txt", "Cocina", b"another file with the same name");
    device.add_file("mapa ñ.txt", "", b"");
    let (value, bytes) = device.backup();
    assert_eq!(
        (&value["files"], &value["notes"]),
        (&json!(3), &json!(true))
    );
    (device, bytes)
}

#[test]
fn a_backup_moves_notes_and_files_to_a_new_device_and_repeating_it_adds_nothing() {
    let (old, bytes) = source();
    assert!(!bytes
        .windows(16)
        .any(|window| window == b"PLAINTEXT-MARKER"));
    // Backups are not nested in later backups.
    assert_eq!(old.backup().0["files"], 3);

    let new = Device::new();
    let id = new.add_file("renamed.zip", "", &bytes);
    let restore = |body: Value| {
        let mut body = body;
        body["id"] = json!(id);
        new.post("/api/backup/restore", body)
    };
    let wrong = restore(json!({"passphrase":"not the password"}));
    assert_eq!(
        (wrong.0, &wrong.1["error"]),
        (409, &json!("backup_password"))
    );
    assert_eq!(new.names().len(), 1);
    assert!(!new.data().join("notes.db").exists());

    let done = restore(json!({"passphrase":"first password"}));
    assert_eq!(done.0, 200, "{}", done.1);
    assert_eq!(done.1["notes"], json!({"status":"restored","added":1}));
    assert_eq!(done.1["files"], json!({"added":3,"kept":0}));
    assert_eq!(
        new.notes("first password"),
        [("Agua".into(), "PLAINTEXT-MARKER".into())]
    );
    let again = restore(json!({"passphrase":"first password"}));
    assert_eq!(again.1["notes"]["added"], 0);
    assert_eq!(again.1["files"], json!({"added":0,"kept":3}));
    assert_eq!(new.names().len(), 4);
}

#[test]
fn restoring_onto_existing_notes_needs_their_password_and_keeps_every_note() {
    let (_old, bytes) = source();
    let new = Device::new();
    new.post("/api/notes/create", json!({"passphrase":"second password"}));
    new.post("/api/notes", json!({"title":"Mine","body":"stays"}));
    assert_eq!(new.call(Method::POST, "/api/notes/lock", None).0, 204);
    let id = new.add_file("b.zip", "", &bytes);
    let mut body = json!({"id":id,"passphrase":"first password"});
    let asked = new.post("/api/backup/restore", body.clone());
    assert_eq!(asked.1["error"], "current_password");
    assert_eq!(new.notes("second password").len(), 1);
    assert_eq!(new.names().len(), 1);
    body["current_passphrase"] = json!("second password");
    assert_eq!(new.post("/api/backup/restore", body).0, 200);
    assert_eq!(
        new.notes("second password"),
        [
            ("Mine".into(), "stays".into()),
            ("Agua".into(), "PLAINTEXT-MARKER".into())
        ]
    );
    // Without a password only the files come back, and the reply says so.
    let files_only = Device::new();
    let id = files_only.add_file("b.zip", "", &bytes);
    let reply = files_only.post("/api/backup/restore", json!({"id":id}));
    assert_eq!(reply.1["notes"]["status"], "skipped");
    assert_eq!(reply.1["files"]["added"], 3);
    assert!(!files_only.data().join("notes.db").exists());
}

#[test]
fn damaged_foreign_or_unapproved_backups_change_nothing() {
    let (old, bytes) = source();
    let new = Device::new();
    let mut flipped = bytes.clone();
    let at = bytes
        .windows(6)
        .position(|window| window == b"pozole")
        .unwrap();
    flipped[at] ^= 1;
    for (name, content, expected) in [
        ("flipped.zip", flipped, "backup_damaged"),
        (
            "short.zip",
            bytes[..bytes.len() / 2].to_vec(),
            "backup_damaged",
        ),
        ("other.zip", b"not a backup at all".to_vec(), "not_backup"),
    ] {
        let id = new.add_file(name, "", &content);
        let reply = new.post(
            "/api/backup/restore",
            json!({"id":id,"passphrase":"first password"}),
        );
        assert_eq!(reply.1["error"], expected, "{name}");
    }
    assert_eq!(new.names().len(), 3);
    assert!(!new.data().join("notes.db").exists());

    let mut locked = old;
    locked.admin = "0".repeat(64);
    assert_eq!(
        locked.post("/api/backup", json!({"date":"2026-12-23"})).0,
        423
    );
    assert_eq!(
        locked
            .post("/api/backup/restore", json!({"id":"a".repeat(32)}))
            .0,
        423
    );
}

#[test]
fn a_backup_is_never_shared_even_when_renamed() {
    let (device, bytes) = source();
    let backup = device.add_file("holiday.zip", "", &bytes);
    let ordinary = device.add_file("plain.txt", "", b"shared");
    let shared = SharedMedia::capture(&device.data(), std::slice::from_ref(&backup)).unwrap();
    assert!(shared.is_empty());
    let shared = SharedMedia::capture(&device.data(), &[backup, ordinary]).unwrap();
    assert!(!shared.is_empty());
}
