# The Android signing key

Android accepts an update only if it is signed with the same key as the installed app. If the key is lost,
nobody can update: people would have to uninstall, which **erases their notes**.

Today's previews are signed with the *debug* key of one computer (`.android/debug.keystore` in the user
folder). It has a publicly known password and is easily lost.

## Do now
1. Copy `debug.keystore` to two offline places, for example two USB drives kept apart.
2. Never commit it or send it to anyone.

3. Check that you copied the right key. The SHA-256 fingerprint of the key that signed preview 5 is
   `3f7313563abaa944bade2009d093298e7a46c66601e9a977eb19a20bcac07a72`. This shows yours (the debug password is
   `android`); `keytool` prints it in capitals with colons:

```bash
keytool -list -v -keystore debug.keystore -storepass android
```

## Before promoting the app: move to a permanent key
Moving gets harder with every new user. Tonalli needs Android 14 or newer, which supports changing the key
without uninstalling ("key rotation").

Create the permanent key once, on your own computer, and choose a strong password:

```bash
keytool -genkeypair -v -keystore tonalli-release.jks -alias tonalli -keyalg RSA -keysize 4096 -validity 10000
```

Prove the change with the old key. `apksigner` is in the Android SDK's `build-tools` folder:

```bash
apksigner rotate --out tonalli.lineage --old-signer --ks debug.keystore --new-signer --ks tonalli-release.jks
```

Sign each release with both keys and that proof:

```bash
apksigner sign --ks debug.keystore --next-signer --ks tonalli-release.jks --lineage tonalli.lineage --rotation-min-sdk-version 34 Tonalli-Android-arm64.apk
```

Back up `tonalli-release.jks`, its password **and** `tonalli.lineage` like the old key.

> These rotation steps have not been tried with Tonalli yet. First install the current release on a
> test phone, add a note, and install the newly signed APK over it. The note must still open.

The build can also use a permanent key directly, without rotation, through `TONALLI_KEYSTORE`,
`TONALLI_KEYSTORE_PASSWORD`, `TONALLI_KEY_ALIAS` and `TONALLI_KEY_PASSWORD`. Existing installs refuse that build.

## The app's permanent name
The Android application ID is `org.tonalli.spike`. Like the key, it can never change for an installed app or a
store listing. Decide before the first store submission whether to keep it. Changing it makes a separate app;
people would move with a backup.
