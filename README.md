# Tonalli

A standalone offline knowledge and media app for Android and Windows, with a
shared React interface and Rust core. Licensed GPL-3.0-or-later.

Website: [English](https://siskomx.github.io/tonalli-oss/) and [español](https://siskomx.github.io/tonalli-oss/es/).

## Download and use

Get the Android APK, Windows ZIP or iPhone IPA from the
[latest release](https://github.com/siskomx/tonalli-oss/releases/latest); each file's SHA-256 is in
`SHA256.json`. A step-by-step guide with screenshots is in [walkthrough](walkthrough/README.md)
(Spanish: [guía rápida](walkthrough/LEEME.md)).

<p align="center">
  <img src="walkthrough/images/windows/07-library-book.png" alt="Library on Windows" width="48%">
  <img src="walkthrough/images/windows/02-get-content.png" alt="Get content on Windows" width="48%">
</p>
<p align="center">
  <img src="walkthrough/images/android/01-library.png" alt="Library on Android" width="23%">
  <img src="walkthrough/images/android/09-article.png" alt="Reading an article on Android" width="23%">
  <img src="walkthrough/images/android/20-maps.png" alt="Offline maps on Android" width="23%">
  <img src="walkthrough/images/android/21-notes.png" alt="Encrypted notes on Android" width="23%">
</p>

## What to expect

| Ready to try | Experimental: little tested, may change |
| --- | --- |
| Library and offline reading, maps, encrypted notes, files, music, videos, photos, recipes, sharing with nearby devices, backup | Local AI, radio (Meshtastic and [ESP32 messengers](#esp32-messengers-experimental)), chat server, TV mode, Workshop |

The iPhone app is a preview too, and its IPA must be signed before a phone will install it.

## Where the content comes from

Tonalli downloads content from other free projects and credits them in the app. [Kiwix](https://www.kiwix.org/) prepares and hosts
the books, from Wikipedia, Vikidia, Stack Exchange, DevDocs and dozens of community wikis. Map data is
© [OpenStreetMap](https://www.openstreetmap.org/copyright) contributors, packaged by Protomaps. AI models are by Qwen, Google
and the Index team. The app lists 623 items, each signed with its exact size and checksum: [how the list is made](docs/catalog/README.md).

## ESP32 messengers (experimental)

An ESP32 "Cheap Yellow Display" board can be a pocket messenger that works with or without a phone.
[Instructions and source](experiments/cyd-messenger/README.md).

- **Between boards:** encrypted text without a router, internet or phone. Each message shows who received it.
- **With Tonalli:** Chat -> People by radio finds the board and connects over Wi-Fi, Bluetooth or USB, whichever works.
- **From the board, if you allow it:** ask the AI and search the books on your phone or computer.
- **Alerts and location:** a red alert on every board, and how far away and in which direction someone is.
- **Page for browsers:** read and write from any device on the same Wi-Fi, after a PIN shown on the board.
- **Updates over Wi-Fi:** only files signed by the project are accepted, and a failed update goes back by itself.

**Boards:**
- **LCDWIKI E32R40T** (4 inch, ESP32-32E): releases after preview 5 include `Tonalli-ESP32-CYD-E32R40T.zip`, with the
  first install, the update and instructions.
- **RockBase NM-CYD-C5** (2.8 inch, ESP32-C5): new, and only if you [build it yourself](experiments/cyd-messenger/README.md#build).
  The firmware starts on a real board, but its touch, radio links and messages have not been tried yet.

Do not install one board's firmware on the other. Linking needs a Tonalli version after preview 5. The link was tried with one 4-inch board and an Android phone; messages between two boards have not been tried
on real hardware yet. Do not rely on it in an emergency.

Read the [privacy policy](PRIVACY.md) ([español](PRIVACIDAD.md)), the [changes](CHANGELOG.md) and
[how to report a security problem](SECURITY.md).

## In-app updates (optional, off by default)

In Tonalli open **Settings -> AI and updates -> App updates** and enter:

- Update address: `siskomx/tonalli-oss`
- Trusted publisher key: `5b08efb736aecf8bfe50d86c65db8df91ce8bcfd68839e55771e811dc15b9bbe`

Turn on **Check for updates** and press **Save**. Tonalli contacts only that address, only after you turn
this on, and installs an update only if its manifest is signed with the key above and the file hashes
match. Installs that already use `siskomx/tonalli-releases` keep working there.

**Forks:** publish your own updates with `scripts/publish-update.ps1 -Repo you/your-fork -AssetsDir <dir>
-KeyPath <your key>` (make a key with `cargo run -p spike-cli -- update-keygen --out <file>`). Users must
enter your fork's address and your public key, so a fork can never push updates to users of this project.
Keep private keys out of the repository.

## Source layout

- `crates/core`: ZIM reading/search, maps, encrypted Notes, content management,
  local sharing, media and optional AI.
- `android`: Android ARM64 shell and native integrations.
- `desktop`: Windows Tauri shell (separate Cargo workspace).
- `web-stub`: shared React GUI; the historical folder name is retained.
- `broker`: optional Node.js chat/MQTT service and Docker distribution.
- `experiments/cyd-messenger`: firmware for ESP32 messenger boards (PlatformIO).
- `third_party`, `LICENSES.md`, `NOTICE`: dependency licenses and provenance.

Tonalli is a **public preview**. The builds on the releases page work, but have been
tried on few devices, so keep a backup of anything important (Files -> Back up notes and
files). Local development records, screenshots, machine-specific instructions
and the original commit history are intentionally excluded from this repository.
No downloaded content packs, application databases, account data, signing keys,
credentials or compiled personal-device builds are included.

## Development

Install the Rust toolchain pinned in `rust-toolchain.toml`, Node.js/npm, and the
platform prerequisites for Android or Tauri/Windows as appropriate. Android
requires a locally configured SDK/NDK and JDK; native SQLCipher builds require
the corresponding compiler and OpenSSL build prerequisites. Configure tool paths
for your environment; existing helper scripts are development conveniences.

Build the shared UI from `web-stub` with `npm ci` then `npm run build`.
Core checks use `cargo test --workspace`. Desktop uses its own manifest at
`desktop/Cargo.toml`. Android build/package helpers are in `android/`.
See [broker instructions](broker/README.md) for direct Node.js and Docker use.
Large optional test packs listed in `docs/spike/packs.toml` are not bundled.

Native apps do not require Docker or a NOMAD server. Network sharing is opt-in;
private Notes/settings are not shared. Notes use SQLCipher without a plaintext
fallback. Preserve all third-party notices when redistributing adapted code.

## Inspiration and acknowledgments

Tonalli is an independent project. It is inspired by, and builds on, these
free/open-source projects; thank you to their authors and communities:

- [Project NOMAD](https://github.com/Crosstalk-Solutions/project-nomad) (Crosstalk Solutions, Apache-2.0): the offline-first "knowledge server" concept. Portions of the UI are adapted from it; see `NOTICE` and `third_party/project-nomad/`.
- [Kiwix](https://www.kiwix.org/) / [openZIM](https://openzim.org/) and [libzim](https://github.com/openzim/libzim): the ZIM format used for offline Wikipedia and other content.
- [Protomaps](https://protomaps.com/) / PMTiles: single-file offline map archives.
- [Meshtastic](https://meshtastic.org/): off-grid LoRa mesh messaging.
- [llama.cpp](https://github.com/ggml-org/llama.cpp): local, optional AI inference.
- [Ventoy](https://www.ventoy.net/): multiboot USB concepts that informed the ISO tooling.
- [Tauri](https://tauri.app/), [React](https://react.dev/), [SQLCipher](https://www.zetetic.net/sqlcipher/) and the Rust ecosystem.

Full third-party licenses are in `LICENSES.md`, `NOTICE` and `third_party/`.
Mention here does not imply endorsement by any of these projects.
