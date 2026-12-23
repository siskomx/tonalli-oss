# Security model

What Tonalli tries to protect, how, and where it stops. It was written from a review of the code by its own
developers. **No independent security review has been done**, so do not rely on Tonalli where being wrong could
put someone in danger.

## What is protected

| Data | Protection | Not protected against |
| --- | --- | --- |
| Notes | SQLCipher database with a random 256-bit key, wrapped with the passphrase (Argon2id, 19 MiB, 2 passes; XChaCha20-Poly1305). A recovery key opens it too. | A weak passphrase, someone with the recovery key, malware on the device, or someone using it while notes are open |
| Saved radio and server chats | SQLCipher database | Someone who can read the app's storage: the key file is beside it |
| Saved local AI conversations, files, history, bookmarks | Only the device's own lock and storage encryption | Anyone who can read the app's storage |
| Backups | Notes stay encrypted as above | Everything else in the ZIP is readable. Whoever has the backup can try Notes passphrases without limit. |
| Admin password | Argon2id hash. Prevents changes by people sharing the device. | It is not encryption and does not hide anything |

## Nearby sharing
- Off until started. Stopping it, or removing a device, ends access at once.
- HTTPS with a certificate made on the device. Browsers warn about it; compare the fingerprint shown in the app.
- A random code lasts 5 minutes. Five wrong tries lock an address for 5 minutes, and 20 a minute from everyone
  together stop pairing.
- Connected devices reach a fixed list of read-only pages plus the room chat. Notes, files, settings, Admin and
  backup are not on that server. Backup files are left out even if renamed.
- **Everything not hidden is shared.** The Sharing page shows the list before starting.
- **TV mode has no code and no encryption**, because TVs do not support them. Anyone on the network can open the
  selected media while it is on.

## Downloads and updates
- Catalog downloads are checked against a SHA-256 in a catalog signed by the publisher.
- Updates install only when signed by the key the user entered. Checking is off by default.
- Books run in a restricted frame that cannot reach the app's controls.

## For an outside reviewer
Start here, most important first:

1. Notes and backup: `crates/core/src/notes.rs`, `notes/`, `backup.rs`, `server/notes.rs`, `server/backup.rs`
2. The nearby server: `crates/core/src/server/lan/`, `server.rs` (`content_router`), `server/shared_media.rs`
3. The app's own local server and its cookies: `crates/core/src/server/auth.rs`, `server/admin.rs`
4. Untrusted books and documents: `zim.rs`, `documents.rs`, `workshop/`, `web-stub/src/features/article/frame.js`
5. Signatures: `catalog.rs`, `update.rs`, `update/`
6. TV mode: `crates/core/src/server/tv/`
7. The optional chat server: `broker/`

Existing tests for these are in `crates/core/tests` (`backup.rs`, `notes.rs`, `server_lan.rs`, `admin.rs`) and
`web-stub/tests/e2e/malicious.spec.mjs`.

Questions we would most like answered:

- Can a malicious book, document or shared file reach Notes, files or Admin?
- Can a device on the same network read anything without the code, or anything private with it?
- Is the Argon2id cost right now that backups leave the device? It is near the usual minimum, to suit older phones.
- Should local AI conversations be encrypted like the other chats?
