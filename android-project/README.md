# OpenTyrian 2046 for Android

Sideload build for Android 9 (API 28) and newer, `armeabi-v7a` and `arm64-v8a`, including 32-bit Android TV and projector boxes.

## Build

Requires JDK 17, Android SDK platform 35, build-tools 35.0.0 and NDK 27.0.12077973. `build.sh` sources `~/.local/share/opentyrian-toolchain/env.sh` (override with `TOOLCHAIN_ENV`), which sets `JAVA_HOME`, `ANDROID_HOME` and `GRADLE_USER_HOME` for an isolated toolchain. Nothing system-wide, no sudo. Where `dl.google.com` is slow, the same SDK archives are on `mirrors.cloud.tencent.com/AndroidSDK/`, and a Gradle init script in `$GRADLE_USER_HOME/init.d/` can route Google Maven to `maven.aliyun.com`. Setting `android.builder.sdkDownload=false` in `$GRADLE_USER_HOME/gradle.properties` stops the Android Gradle plugin from fetching the remote SDK package list, which otherwise stalls the build there.

Bundled SDL is 3.4.20 (upstream revision `f00dc919ca35b9756316e86c4777392de442f9b2`). Headers and four native ABI libraries come from the official `SDL3-devel-3.4.20-android.zip` (SHA-256 `535320e58f3bd7235b3e15f940595cdeeb9b8c0aa6b3810ff127345e3567d4da`); the 12 `org/libsdl/app` Java sources come from the matching `SDL3-3.4.20.zip` (SHA-256 `9850235fa6c9e99631dbe6f30dd620e4fba2e9c879b551a8c479e505e9e3f617`). The native package targets API 21 and uses no STL. SDL3_net and libc++ are separate prebuilt dependencies. The unused riscv64 SDL binary is a legacy package excluded from the supported APK ABIs.

The game data comes from the resource pack `tyrian2046.pak`, which the development tools build from your unmodified Tyrian 2000 files in `../data/` (the repo's top-level `data/`, gitignored). The build stages `../.dev/assets/tyrian2046.pak`, or the file `-Ppack=FILE` names, under `assets/data/` and stops without it.

HD files are generated from your own data with the project's development tools, which aren't part of this repository. Pass the sealed pack with `-PhdAssets=DIR`, using an absolute path. The build packages its UI art (`hud2046.hd2`, `menu2046.hd2`, `pickups2046.hd2`) and `mapedges.bin`; every other image comes from the resource pack. `-PhudArt=FILE` and `-PmapEdges=FILE` supply those files when the pack lacks them. A release build fails without `hud2046.hd2`, because the APK ships the wide view. The game rejects any `.hd2` file without a matching `thd2.index` entry, so every pack needs one; the build writes a fresh index for the files it stages.

```sh
./build.sh -PhdAssets="$PWD/../build/hd"                  # assembleRelease
./build.sh assembleDebug -PhdAssets="$PWD/../build/hd"    # any other Gradle tasks
```

The release APK lands at `app/build/outputs/apk/release/app-release.apk`. It is signed with the local debug key (`~/.android/debug.keystore`), so reinstalls from the same machine keep the same signature. The APK contains your game data and HD files: install it on your own devices and never distribute it.

## Install

`adb install -r app/build/outputs/apk/release/app-release.apk`

An APK signed with a different key (for example an upstream release) has to be uninstalled first, which deletes its saves and settings.

## Controllers

- Only devices with sticks count as joysticks. TV remotes and keypads act as keyboards, so two gamepads are Joystick 1 and Joystick 2.
- Joysticks are re-detected when one connects or disconnects, including a pad that wakes from sleep.
- Gamepads: A fires, B changes fire mode, LB and RB fire the sidekicks, Back opens the in-game menu and Start pauses. In menus, A and Start confirm and B and Back go back. Assignments saved with the old default, which put pause on the Guide button that Android TV keeps, switch to this layout; custom ones stay.
- A new 2-player arcade game gives player 1 Joystick 1 and player 2 Joystick 2. A player whose joystick isn't connected gets the keyboard (the remote), or the mouse when the other player has the keyboard. Saved games that hold the old keyboard-and-mouse default switch to the joysticks.
