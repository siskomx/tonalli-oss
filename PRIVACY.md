# Privacy policy

*Español: [PRIVACIDAD.md](PRIVACIDAD.md). Last updated: 23 December 2026.*

**Tonalli has no accounts, no ads, no analytics and no tracking. The project does not run a server that
receives your data, and we cannot see what you read, write or store.**

## What stays on your device

Your notes, files, reading history, bookmarks, playlists, chats, settings and downloaded books and maps
are stored on your device only. Notes are encrypted with your passphrase. Saved radio and server chats are
encrypted too, but their key is kept on the same device. Saved local AI conversations and your other files
are not encrypted by Tonalli; they rely on your device's own lock and storage encryption.

## When Tonalli uses the internet

Only when you ask it to:

| You do this | Tonalli contacts |
| --- | --- |
| Download a book from the catalog | The Kiwix mirror `ftp.nluug.nl`. If it fails: `download.kiwix.org` and the mirrors it chooses, `mirror.accum.se`, `ftp.fau.de`, `mirrors.dotsrc.org`, `dumps.wikimedia.org`, `ftpmirror.your.org` |
| Download an AI model | `huggingface.co`, including its download servers. If it fails: `modelscope.cn`, `modelers.cn` and `hub.opencsg.com` (in China) and their download servers, `hf.huggingbay.xyz`, `hf-mirror.com` |
| Download a country map | `build-metadata.protomaps.dev` and `build.protomaps.com`. If they fail: `data.source.coop` |
| Turn on **Check for updates** (off by default) | GitHub, at the update address you entered |
| Connect to a chat server | The server address you entered |

Like any website, those services can see your internet address and what you download, and follow their
own privacy policies. Tonalli does not send them your name, notes, files or searches.

The optional local AI runs on your device. Your questions are not sent anywhere.

## Sharing with nearby devices

Sharing is off until you turn it on. While it is on, devices on the same network that enter your
code can read the books, maps and files you share, and can use the room chat. Notes, settings and
backup files are never shared.

**TV mode is different:** while it is on, anyone on the same network can open the photos, music and
videos you selected, without a code. Radio messages travel over the air and through other people's radios.
Messages sent through a chat server can be stored by whoever runs that server.

**ESP32 messengers:** if you allow a connected board to ask the AI and search the books, whoever holds it can do so while it
is connected. The board's page for browsers is not encrypted, so someone watching that network could read it.

## Permissions

- **Location:** showing your position on a map, and finding the Wi-Fi network for sharing. Your
  position is used on the device. Tonalli sends it only when you press *Send my location* in a chat with an ESP32
  messenger: it goes to that board and its group, and is saved in that chat.
- **Nearby devices, Bluetooth, Wi-Fi:** sharing with nearby devices and connecting a radio.
- **Notifications:** progress of downloads, sharing and playback.
- **Install apps (Android):** only for updates you choose to install.

## Backups

A backup is made only when you ask, and goes only where you save it. Notes stay encrypted inside it; your
other files do not.

## Deleting your data

Delete items inside the app, or uninstall it to remove everything. Uninstalling cannot be undone, so make a
backup first.

## Questions

Open an [issue](https://github.com/siskomx/tonalli-oss/issues). Do not include private information there. For
security problems, follow [SECURITY.md](SECURITY.md).
