# Changelog

Notable changes for people who use Tonalli. Newest first.

## Unreleased

### Added
- **ESP32 messenger on a second board**: the 2.8-inch NM-CYD-C5 (ESP32-C5), when you build it yourself. Each kind of
  board refuses update files made for the other.

## 0.1.0-preview.7 (2026-12-28)

### Added
- **Kiwix library.** Get content now has a search over 605 more free books, 46 of them in Spanish: Wikipedia by topic,
  dictionaries, community wikis, questions and answers, and programming manuals. Tonalli has not reviewed them.
- **Credits.** Every book and AI model shows its author, the original site and its license when it is known, before
  you download it and in your downloads.

## 0.1.0-preview.6 (2026-12-27)

### Added
- **Back up and restore** notes and files as one file (Files -> Back up notes and files). Notes stay
  encrypted. Restoring adds to what is already there and never replaces anything.
- Choose the app language in Settings, separately from the device.
- Windows menus and the page for connecting another device are in English and Spanish.
- Privacy policy, security model and release checklist.
- **Backup sources for downloads.** If the usual server for a book, AI model or map fails, Tonalli tries
  other public copies and continues where it stopped. Every book and model is still checked before use.
- A setting to download over any connection, including mobile data and VPN. It is off at first.

- **MedGemma 2, an optional health AI from Google** (experimental).
  It needs a device with 16 GB of memory and asks you to accept its terms and limits first. It is not a doctor.
- **Labels for what suits your device.** Books, AI models and maps show whether they fit, using the free
  space and memory of this device. What does not fit is listed apart, with the reason.
- **MedGemma 1.5, a lighter health AI** for devices with 8 GB (experimental). It gave dangerous
  answers about medicine doses and children when we tried it. The app says so before the download and in chat.
- **Translate**, a new screen that translates short texts on this device between Spanish, English, French,
  Portuguese, German, Italian and Chinese (experimental). It uses its own 1.3 GB AI model.
- Every AI model now shows the memory it needs before you download it, and says if your device has too little.
- **New books in the catalog:** six in Spanish about general topics, medicine, mathematics, study and travel, Vikidia for
  children, and Wikipedia in Simple English.
- **ESP32 messengers (experimental).** Firmware for a 4-inch LCDWIKI E32R40T board: encrypted text between boards, alerts,
  location, a page for browsers and signed updates over Wi-Fi. See `experiments/cyd-messenger`.
- Chat -> People by radio connects to these boards over Wi-Fi, Bluetooth or USB, uses whichever works and reconnects by
  itself. Messages show when the board received them.
- If you allow it, a board can ask the AI and search the books on this device.
- A button to send your location to a connected board.

### Changed
- The Detailed map of Mexico and the Standard map of Canada failed to download; they now work. Detailed maps of
  the United States and Canada (about 16 GB each) never worked and are no longer offered.
- Importing files no longer needs an Admin password unless you set one.
- A simpler, grouped menu and clearer first steps in Library, Notes and Maps.
- New Notes passphrases need at least 12 characters. Existing passphrases keep working.
- Local AI, radio, chat server, TV mode and Workshop are marked Experimental.
- Removing a connected device now also replaces the connection code, so it cannot rejoin with the old one.
- The Android app is no longer a debuggable build.
- One search finds radios on every kind of connection, and the last radio connects with one tap.

### Fixed
- Books, maps and AI models now also download over a network cable, not only Wi-Fi.
- A download that stops because there is no Wi-Fi or cable now says so, instead of only showing Paused.
- Search finds article titles whatever their capital letters.
- One busy connected device no longer uses up the request limit of the others.
- Invalid text from a radio no longer ends the radio session.
- The Windows updater says so when it could not fully return to the previous version.
- The map component was updated to fix a published security problem.
- Text contrast, keyboard focus, phone layout and missing Spanish error messages.
- Several maps of one country now show how detailed each one is.
- The zoom buttons of a map work right after switching to another one.
- The Android screens can be packaged when the project folder is reached through a link.

## 0.1.0-preview.5 (2026-11-23)

First public preview for Android, Windows and iPhone.
