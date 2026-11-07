# OpenTyrian2000 for Android

Sideload build for Android 9 (API 28) and newer, `armeabi-v7a` and `arm64-v8a`, including 32-bit Android TV and projector boxes.

## Build

Requires JDK 17, Android SDK platform 35, build-tools 35.0.0 and NDK 27.0.12077973. `build.sh` sources `~/.local/share/opentyrian-toolchain/env.sh` (override with `TOOLCHAIN_ENV`), which sets `JAVA_HOME`, `ANDROID_HOME` and `GRADLE_USER_HOME` for an isolated toolchain. Nothing system-wide, no sudo. Where `dl.google.com` is slow, the same SDK archives are on `mirrors.cloud.tencent.com/AndroidSDK/`, and a Gradle init script in `$GRADLE_USER_HOME/init.d/` can route Google Maven to `maven.aliyun.com`. Setting `android.builder.sdkDownload=false` in `$GRADLE_USER_HOME/gradle.properties` stops the Android Gradle plugin from fetching the remote SDK package list, which otherwise stalls the build there.

The Tyrian 2000 data files go in `../data/` (the repo's top-level `data/`, gitignored). They are freeware and also ship inside every released APK under `assets/data/`.

Then run `uv run --with pillow tools/logo2046/make_logo.py` once. It rewrites the title logo from "2000" to "2046" in `data/tyrian.shp` and `data/tyrianc.shp`, renders the new digits with Google Chrome, and keeps the originals in `build/logo2046/orig/`.

```sh
./build.sh                  # assembleRelease
./build.sh assembleDebug    # any other Gradle tasks
```

The release APK lands at `app/build/outputs/apk/release/app-release.apk`. It is signed with the local debug key (`~/.android/debug.keystore`), so reinstalls from the same machine keep the same signature.

## Install

`adb install -r app/build/outputs/apk/release/app-release.apk`

An APK signed with a different key (for example an upstream release) has to be uninstalled first, which deletes its saves and settings.

## Controllers

- Only devices with sticks count as joysticks. TV remotes and keypads act as keyboards, so two gamepads are Joystick 1 and Joystick 2.
- Joysticks are re-detected when one connects or disconnects, including a pad that wakes from sleep.
- Starting 2-player arcade with two joysticks connected gives each player one, unless a player already picked a joystick.
