# Build BimmerBridge

## Option A – GitHub Actions (no local setup) ✅ recommended

1. Open **Actions** → workflow **Build**.
2. Click **Run workflow** → branch `main` → **Run workflow**.
3. Wait ~10–15 min (first run downloads NDK 27.2 + CMake).
4. Open the finished run → **Artifacts** → download **BimmerBridge-debug** (a zip with `app-boxw-debug.apk`).

Every push to `main` also triggers a build.

## Direct-download experimental releases

Push a version tag matching `appVersionName`, for example `v0.3.10`.
The **Build** workflow verifies the version, runs JVM tests, builds the debug APK
and publishes a GitHub prerelease with an APK and SHA-256 checksum. Download the
APK directly from the release's **Assets**; no artifact ZIP extraction is needed.

This path uses a CI-generated debug signing key. It does **not** promise in-place
updates over earlier builds, and the in-app stable-release updater does not select
prereleases. Preserve settings before uninstalling an APK with a different key.
The existing `release.yml` production signing checks are unchanged.

## Option B – Local build

Requirements: JDK 17, Android SDK (compileSdk 36), NDK `27.2.12479018`, CMake `3.22.1`, `git`.

```bash
sdkmanager "ndk;27.2.12479018" "cmake;3.22.1"
./gradlew assembleBoxwDebug
# APK: app/build/outputs/apk/boxw/debug/app-boxw-debug.apk
adb install -r app/build/outputs/apk/boxw/debug/app-boxw-debug.apk
```

The native CarPlay engine (`app/src/main/oss32`) is compiled from source during the Gradle build
(64-bit only). FDK-AAC is fetched as source by CMake.

## Signed releases (optional, later)

`.github/workflows/release.yml` comes from upstream and only runs in `hatak30/cp-bridge`, so it is
inactive here. To publish your own signed releases (needed for the in-app updater):

1. Create a keystore: `keytool -genkeypair -keystore bimmer-release.jks -alias bimmer -keyalg RSA -keysize 4096 -validity 10000`
2. Add repo secrets: `SIGNING_KEYSTORE_BASE64`, `SIGNING_STORE_PASSWORD`, `SIGNING_KEY_ALIAS`, `SIGNING_KEY_PASSWORD`.
3. In `release.yml`: change the `if:` line to `github.repository == 'Aminost/bimmer-bridge'` and
   set `EXPECTED_CERT_SHA256` to your certificate's SHA-256
   (`keytool -list -v -keystore bimmer-release.jks | grep SHA256`, without colons, lowercase).
4. Bump `appVersionName` in `app/build.gradle.kts` → push → a release `vX.Y.Z` is published.

Never commit the keystore or passwords.
