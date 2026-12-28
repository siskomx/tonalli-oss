# Release checklist

Use one copy per release. Test the **exact files** you will publish, on a real phone and a real PC.
A failed line stops the release. Write down the device models you used.

## 1. Before building
- [ ] CI and "Native test builds" are green on the commit to release.
- [ ] Version raised in `Cargo.toml` and the three `Cargo.lock` files, moved from "Unreleased" in
      `CHANGELOG.md`, and notes written in `docs/releases/`.
- [ ] `python3 scripts/check-catalog.py` prints no FAIL. (Kiwix removes old editions.)
- [ ] Map assets refreshed: `python3 scripts/prepare-map-assets.py`.
- [ ] The Android signing key is backed up in two places. See [signing-key.md](signing-key.md).

## 2. Build
On the Windows computer that has the signing key, on the commit to release with no local changes:

- [ ] Run the "iOS spike" workflow on the same commit and unzip the `.ipa` it produces.
- [ ] The packaging script finishes, including its privacy check. Published previews include AI, so keep `-Ai`:

```powershell
./scripts/package-release-neutral.ps1 -Ai -Esp32 -IdentifiersFile C:\private\identifiers.json -Ipa C:\path\Tonalli-iOS-unsigned-test.ipa
```

- [ ] Less than 5 GB of free memory? Let GitHub compile: run "Native test builds" with its AI option on the same
      commit, put the contents of both artifacts in one folder and add `-NativeParts` with that folder. The APK is still
      signed here; the signing key never goes to GitHub.
- [ ] `-Esp32` adds the messenger firmware. It needs `pio` and `g++` on PATH and signs with your
      `.cyd-messenger/update.key`. **Keep a copy of that key:** installed boards accept only its updates over Wi-Fi. Its
      public half must be the one in `experiments/cyd-messenger/include/release_key.h`; the script checks it.
- [ ] The APK has the same signer as the published app. `apksigner verify --print-certs` must show
      `3f7313563abaa944bade2009d093298e7a46c66601e9a977eb19a20bcac07a72` as the certificate SHA-256.
      With any other value **do not publish**: nobody could update.

The files are in `target/release-local-ai`.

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
- [ ] **ESP32 board:** the update installs over Wi-Fi from the board's page, and Tonalli connects and sends both ways.
- [ ] **iPhone** (if publishing the IPA): opens, reads an article, opens a note.

## 4. Publish
Example for `0.1.0-preview.6`. Installed apps are offered the update only after the last command.

- [ ] Date set in `CHANGELOG.md`, and "Checked" in the release notes says only what was really tested.
- [ ] Draft release made on the tested commit, then looked over and published on GitHub:

```powershell
gh release create v0.1.0-preview.6 --draft --target COMMIT --title "Tonalli preview 6" --notes-file docs/releases/0.1.0-preview.6.md (Get-ChildItem target/release-local-ai -File).FullName
```

- [ ] SHA-256 of each uploaded file matches `SHA256.json`.
- [ ] Signed update published, after a run with `-DryRun` added looked right:

```powershell
./scripts/publish-update.ps1 -Repo siskomx/tonalli-oss -AssetsDir target\release-local-ai -Notes docs\releases\0.1.0-preview.6-update.txt
```

- [ ] On a device with the previous release, the in-app update installs.

## Result

| Version | Date | Commit | Phone | PC | Result |
| --- | --- | --- | --- | --- | --- |
| | | | | | |
