# NULL JSFX Android remotes

One shell, two apps (Christos, 2026-11-01; the DAW app is one app for every DAW, "Remote for DAWs"):

| App | applicationId | Tab code | Release asset |
|---|---|---|---|
| Remote for DAWs | `tech.nulljsfx.remote.daws` | `web/daws/` (REAPER; Ardour/Mixbus, Bitwig and Ableton Live on the shared desk `daws/core/`) | `NULL-JSFX-Remote-DAWs-Android.apk` |
| Remote for Mixers | `tech.nulljsfx.remote.mixers` | `web/mixers/` | `NULL-JSFX-Remote-Mixers-Android.apk` |

The application ids never change once released (Bible R3). Each app comes in two store
flavors: `github` (the APK on our releases, also what Obtainium installs; tells the user about
a new version) and `fdroid` (built and updated by F-Droid and Droidify; no update notice).
Variants are `<app><Store>`, e.g. `dawsGithubRelease`.

## How it works

- `app/` (Kotlin): one Activity with one WebView. The pages are the app's assets, served at
  `https://appassets.androidplatform.net/app/` (`WebViewAssetLoader`).
- `web/core/`: the start page, the tabs (`remote.js`), Settings, the look (dark, silver
  `#c4c4c4`, Noto Sans, the NULL JSFX header) and `shell.js`, which wraps the phone's side as
  `window.NullShell` (the API is listed at the top of the file).
- **REAPER.** A request a page makes to `/_/...` on its own origin is forwarded by the app to
  the REAPER web interface the user connected to (`MainActivity.reaper`, with HTTP Basic auth
  when a user name is set). So the tablet page `remote/reaper_www_root/null_jsfx.html` runs in
  the app unchanged: the build copies it into the assets as `daws/reaper/null_jsfx.html`, with the
  fonts from `native/common/fonts` (task `sharedAssets`); neither is committed twice.
  `Find REAPER` probes `/_/TRANSPORT` on the phone's /24 (`Shell.scan`).
- **Mixers.** `NullShell.udpOpen/udpSend/udpBroadcast/udpClose` with base64 packets; received
  packets arrive as `{type: "udp", id, host, port, data}` (`NullShell.on('udp', fn)`), through a
  WebMessagePort the app opens on every page load.
- **Version.** `versionName` is the suite version, read from `FOOTER` in `tests/lint.py`, and
  `versionCode` comes from it (3.1 → 30100), so a version step needs no change here.

## Build and test

```
cd android && ./gradlew testDawsGithubDebugUnitTest assembleDebug      # needs JDK 17 and the Android SDK (API 36)
node tests/remote/android_test.cjs                                       # the pages, in Chromium
node tests/remote/device_test.cjs <app-daws-github-debug.apk>            # Remote for DAWs in an emulator
node tests/mixers/device_test.cjs <app-mixers-github-debug.apk>          # Remote for Mixers in an emulator
```

CI: `.github/workflows/android.yml` (pages, unit tests, lint, every debug APK as an artifact,
each app in an emulator against stand-ins on the host; on a published release the signed APKs
of `RELEASED_APPS`).

## Signing

Release APKs are signed with the orOS keystore (Christos, 2026-11-01), given to the build only
through the environment: `NULL_REMOTE_KEYSTORE` (base64 of the `.jks`),
`NULL_REMOTE_KEYSTORE_PASSWORD`, `NULL_REMOTE_KEY_ALIAS`, `NULL_REMOTE_KEY_PASSWORD`, which the
workflow fills from the repository secrets `ANDROID_KEYSTORE`, `ANDROID_KEYSTORE_PASSWORD`,
`ANDROID_KEY_ALIAS` and `ANDROID_KEY_PASSWORD`. No key, password or keystore file is ever
committed (`.gitignore` blocks `*.jks` and `*.keystore`).

## F-Droid, Droid-ify and Obtainium

Since 2026-11-19 the site and docs point people only to **Koulaxizis Apps**
(`gr.koulaxizis.apps`, koulaxizis/oros `koulaxizis-apps/`), our app manager, which reads the
F-Droid repository below. Everything here keeps working for people who already use it.

**Our F-Droid repository** (Christos, 2026-11-02): `https://apps.koulaxizis.workers.dev/null-jsfx-fdroid/repo`
(since 2026-11-22 the address goes through our download counter, which serves the GitHub Pages files
unchanged; `https://koulaxizis.github.io/null-jsfx-fdroid/repo` keeps working for phones that added it before).
`.github/workflows/fdroid-repo.yml` runs on every published release: it builds the `fdroid`
flavor of each app in `tools/fdroid_repo.py` `APPS` from the release tag, signed with the same
key as the APKs on the release (so a phone can move between the two without reinstalling), and
publishes them with `fdroid update` to `koulaxizis/null-jsfx-fdroid` (GitHub Pages), keeping the
newest 3 versions of each app. The index is signed with a key of its own (`FDROID_KEYSTORE`):
F-Droid knows a repository by its index key, and the APK key also signs the Noxpress repository.
Store texts and each app's icon come from `app/src/<app>/fastlane/`; `fdroid/icon.png` is the
repository's own icon.

**Icons.** Each app has its own launcher icon in the NULL JSFX style (silver strokes on #2D2D2D):
Remote for DAWs a play triangle, Remote for Mixers three faders
(`app/src/<app>/res/drawable/ic_launcher_foreground.xml`, overriding the "N" in `main`). The store
icons are drawn in `fdroid/icon-<app>.svg` and rendered at 512 px to
`app/src/<app>/fastlane/metadata/android/en-US/images/icon.png` with headless Chromium (Playwright
screenshot of the SVG at 512 × 512, transparent background), the same way `fdroid/icon.png` was made
from `assets/img/favicon.svg`; render again after changing an SVG. Secrets: the
four `ANDROID_*` of Signing, `FDROID_KEYSTORE` and `FDROID_KEYSTORE_PASSWORD` (a PKCS12 keystore
with one key, base64), and `FDROID_DEPLOY_TOKEN`; without them a release run fails and publishes
nothing.
Droid-ify is an F-Droid client, so it uses the same repository.

**Obtainium** reads our GitHub releases directly. Each release carries both APKs, so each app
needs its own filter. Add `https://github.com/koulaxizis/null-jsfx` and set "Filter APKs by
regular expression" to:

| App | APK filter |
|---|---|
| Remote for DAWs | `Remote-DAWs` |
| Remote for Mixers | `Remote-Mixers` |

The tag (`3.1`) is the app's `versionName`, so Obtainium's version check matches. The asset
names `NULL-JSFX-Remote-<App>-Android.apk` never change. Obtainium can also add our F-Droid
repository as a source instead.

**Official F-Droid** (later, optional): `fdroid/tech.nulljsfx.remote.{daws,mixers}.yml` are
draft recipes for a merge request to fdroiddata. F-Droid builds the `fdroid` flavor from the
release tag and signs it with its own key unless the build is shown to be reproducible, so users
cannot switch between the official F-Droid APK and ours without reinstalling.
