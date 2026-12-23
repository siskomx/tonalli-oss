# Release checklist

Use one copy per release. Test the **exact files** you will publish, on a real phone and a real PC.
A failed line stops the release. Write down the device models you used.

## 1. Before building
- [ ] CI and "Native test builds" are green on the commit to release.
- [ ] Version raised in `Cargo.toml` and moved from "Unreleased" in `CHANGELOG.md`.
- [ ] `python3 scripts/check-catalog.py` prints no FAIL. (Kiwix removes old editions.)
- [ ] Map assets refreshed: `python3 scripts/prepare-map-assets.py`.
- [ ] The Android signing key is backed up in two places. See [signing-key.md](signing-key.md).

## 2. Build
- [ ] `scripts/package-release-neutral.ps1` finishes, including its privacy check.

## 3. Test each app (Android, then Windows)
- [ ] **Update:** install the previous release, add a note, a file and a book. Install the new one over it.
      All three are still there and the notes open.
- [ ] **New install:** on a clean device, open the app and read a first article without help.
- [ ] **Airplane mode:** read an article, search, open a map, open a note.
- [ ] **Import:** add a file without an Admin password. Set a password, and it is now asked for.
- [ ] **Download:** get a small book, pause and resume it, then close and reopen the app halfway.
- [ ] **Backup:** make a backup, save it outside Tonalli, restore it on a *different* device. The notes
      open with the old passphrase and the files are there.
- [ ] **Sharing:** connect a second device with the code. It can read a shared book. It cannot open
      `/notes`, `/files` or `/settings`, and the backup is not in its list. Stop sharing: it loses access.
- [ ] **Language:** switch to Spanish and back.
- [ ] **Low space:** a download that does not fit says so and leaves everything else working.
- [ ] **iPhone** (if publishing the IPA): opens, reads an article, opens a note.

## 4. Publish
- [ ] Release notes in plain English and Spanish, copied from the changelog.
- [ ] SHA-256 of each uploaded file matches `SHA256.json`.
- [ ] Signed update published with `scripts/publish-update.ps1`.
- [ ] On a device with the previous release, the in-app update installs.

## Result

| Version | Date | Commit | Phone | PC | Result |
| --- | --- | --- | --- | --- | --- |
| | | | | | |
