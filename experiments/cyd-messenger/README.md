# CYD messenger (experiment)

Turns "Cheap Yellow Display" boards into pocket text messengers. Boards talk directly to each other
with ESP-NOW: no router, internet or phone needed. A board can also link to Tonalli Chat over
Bluetooth, home Wi-Fi or USB (Windows); Tonalli picks the one that works. The board speaks the small part of
Meshtastic's client protocol that Tonalli uses. This is not Meshtastic firmware and cannot reach LoRa radios.

**Boards:**
- LCDWIKI E32R40T ("ESP32-32E", 4 inch, ST7796 320x480 screen, XPT2046 touch, 4 MB flash): build `cyd40`.
- RockBase NM-CYD-C5 (ESP32-C5, 2.8 inch, ST7789 240x320 screen, XPT2046 touch, 16 MB flash): build `cydc5`. New and
  not in the releases yet: it starts on a real board, but touch, radio links and messages have not been tried. It uses
  only 2.4 GHz, so that it can talk to the other boards. It has no speaker connector; alerts blink its color light.

Other boards need different pins in `src/board.h`.

## Install
For the 4-inch board, download `Tonalli-ESP32-CYD-E32R40T.zip` from a [release](https://github.com/siskomx/tonalli-oss/releases) after preview 5 and
follow the `README.txt` inside. To build it yourself, see [Build](#build).

## Use
1. First start: press and hold each of the four red dots until its ring turns green. Then a test screen shows the
   coordinates of five points and how far off each touch lands; choose **OK** or **Again** (or press BOOT for again).
   To repeat it later, use Settings > Adjust touch, or hold BOOT for 3 seconds.
2. On one board choose **Create a new group**. On the other choose **Join with a code** and type the 20 characters.
3. Write, or tap a ready-made message. Each message says who confirmed it: *Delivered: Tonalli + 2 CYD* means that Tonalli
   saved it and two other boards received it. *Tonalli did not confirm* appears if no answer comes in 10 seconds. In
   Tonalli, *Received by the CYD* means that the board has the message on its screen. No tick says that someone read it.

**Tonalli:** Chat > People by radio > Find radios, choose the board (`CYD_xxxx`, or its USB port on Windows) and tap
Connect. The first time over Bluetooth, type the PIN shown on the board; if the try times out meanwhile, connect again.
After that, Connect tries Wi-Fi first and then Bluetooth or USB, and does the same if the connection drops. One board
and Tonalli work without a group. Messages written in Tonalli are also sent to the group.

**Home Wi-Fi (optional):** Settings > Wi-Fi on the board, choose a 2.4 GHz network and type its password. Then Tonalli on
the same network can reach the board without Bluetooth, and boards of the same group also reach each other through the
router. While joined, a board uses the router's radio channel, so boards that are not on that network may not hear it
directly: put all of them on Wi-Fi, or none.

**Alerts:** *Need help* and *Come home* fill the other boards' screens with a red box, blink the red light and beep on
the speaker connector, for 30 seconds or until someone taps OK. Any message that starts with `!! ` does this, also from
Tonalli. A board without a speaker is silent.

**Location:** in Tonalli, *Send my location* sends the phone's position to the group. A board shows how far away it is and
in which direction if its own phone has sent a position too, and the coordinates otherwise.

**AI and books:** questions go only to the connected Tonalli, never to other boards. Allow them there first, below the
messages. The AI needs a model turned on in Tonalli and can be wrong; Books shows passages from books that have article
search.

**Page for browsers:** turn it on in Settings while on Wi-Fi and open the address shown, such as `http://cyd-1a2b.local`
or the number beside it. The board shows a PIN to log in; after every 5 wrong tries the wait for a new one doubles, up to about
an hour. Turning the page off and on at the board clears the wait, in case someone else on the network caused it.

## Safety of messages
- Every message, tick and name is encrypted and authenticated with XChaCha20-Poly1305 (Monocypher) and a key made
  from the group code. Each packet has a fresh random nonce, so reboots cannot repeat one.
- Counters saved on each board reject replayed messages, also after a restart.
- Anyone with the group code can read messages and pretend to be another member. If a board is lost, create a new
  group. The code is stored unencrypted in the board's flash.
- Someone nearby cannot read messages but can see that boards are talking, and can jam them.
- Tonalli's Wi-Fi link is encrypted and authenticated with a random key made by each board (`src/lanlink.h`). Tonalli
  receives that key only over paired Bluetooth or USB and keeps it in its encrypted chat history. Any phone that was
  paired once keeps access over Wi-Fi.
- Over Wi-Fi, group packets are the same encrypted ones, sent as UDP broadcasts on port 4406 of the local network. The
  Wi-Fi password is stored unencrypted in the board's flash, like the group code.
- The page for browsers is off by default and is plain HTTP: someone who can watch your network's traffic could read it
  and copy the login. The other links do not have this weakness.
- Do not rely on this in an emergency.

## Limits
200 bytes per message, no relaying, no history after a restart, no clock, 32 boards per group. Range is unmeasured.

## Build
Needs [PlatformIO](https://platformio.org/). From this folder:

```powershell
./test/run.ps1                 # protocol checks on the PC; needs g++
pio run                        # build
pio run -e cyd40 -t upload --upload-port COM5   # or -e cydc5
```

To test Wi-Fi with a single board, this program acts as a second one from a Windows PC on the same network. It asks for
the group code. Windows may ask to allow it on private networks:

```powershell
g++ -std=c++17 -O1 -Ilib/monocypher test/lan_peer.cpp .pio/host-test/monocypher.o -static -lws2_32 -o .pio/lan_peer.exe
.pio/lan_peer.exe 192.168.1.20    # this PC's own address
```

## Update over Wi-Fi
`./update.ps1` builds the firmware, signs it and prints where the signed `.cydfw` file is. The first run makes your secret
update key in `.cyd-messenger/update.key` in your user folder, outside this repository. **Keep a copy of that file and never
share or commit it:** anyone who has it can make firmware that your boards accept. Without it, boards can be updated only by
cable.

Install the first build by cable, because the board must learn your key and get room for two copies of the firmware. The
board's group, Wi-Fi and other settings stay:

```powershell
pio run -e cyd40 -t upload --upload-port COM5   # or -e cydc5
```

From then on, raise `CYD_VERSION` in `src/firmware.h`, run `./update.ps1`, log in to the board's page for browsers and choose
the file under **Update file**.

**Each kind of board has its own file:** `cyd-<version>.cydfw` for the 4-inch board and `cydc5-<version>.cydfw` for the C5.
A board refuses the other kind's file.

**From a server:** `update.ps1` also writes `.pio/cyd-latest.cydfw` and `.pio/cydc5-latest.cydfw`. Put the board's file on any web server that offers plain
`http://`, and save its address once on the board's page. Then use Settings > Check for updates on the board; it shows the
version and asks before installing. Nothing is checked or installed by itself. `https://` does not fit on this board. The
server and the network do not have to be trusted with the file, because of the signature, but they can hide a new version.

- The board refuses files that are unsigned, changed, signed with another key or older than what it runs.
- New firmware is on trial until the board is back on Wi-Fi with its page running. If that does not happen within 5 minutes,
  or the board crashes or loses power first, it goes back to the previous firmware.
- The screen does not react during the transfer. If Tonalli was connected, tap Connect again when the version changes.
- Released firmware, and a build made without `update.ps1`, accept updates signed by the Tonalli project
  (`include/release_key.h`). A build made with `update.ps1` accepts only yours, so changing between them needs a cable.

`./update.ps1 -Package <folder>` writes the ZIP that goes with releases: a first install, the signed update, instructions
and licenses. It refuses any key other than the project's.

Before the first upload, save what is on the board so it can be put back:

```powershell
esptool --port COM5 read-flash 0 0x400000 C:\somewhere\cyd-original.bin   # 0x1000000 for the C5
esptool --port COM5 write-flash 0 C:\somewhere\cyd-original.bin
```

## Range test
Put board A in a fixed spot at head height. Walk away with B, stopping every 25 m. At each stop send 10 messages and
write down how many say *Delivered*. Stop when fewer than 8 do. Repeat with **Long range** on in both boards.

## Licenses
This code: GPL-3.0-or-later. Included: Monocypher 4.0.2 (BSD-2-Clause or CC0, `lib/monocypher/LICENCE.md`);
Montserrat (OFL 1.1) and Font Awesome 5 Free (OFL 1.1) glyphs in `src/fonts`, converted with lv_font_conv 1.5.3.
Downloaded by the build: LovyanGFX, LVGL, NimBLE-Arduino and Espressif's Arduino core.
