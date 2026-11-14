# OpenTyrian 2046

OpenTyrian 2046 is a remaster of [OpenTyrian2000](https://github.com/andyvand/opentyrian2000), the open-source port of the DOS shooter Tyrian 2000, for Android TV. It follows one rule: see more, play the same.

- **Wider view.** A 16:9 camera shows about 40% more of each level: 28 original pixels more on the left, right and top. Enemies show up before they reach the classic screen and stay visible as they leave it. The HUD moves into columns beside the playfield. This is the only view: menus, the shop, datacubes and cutscenes keep their original 320×200 layout inside a frame.
- **2× detail.** Everything is drawn at twice the original resolution, in 256 colours with the original palettes, so the game's palette effects work as before. Optional HD art, upscaled from the original sprites, tiles and pictures, replaces the doubled pixels. Faces, lettering and other art that upscaling would distort keep their original pixels.
- **Same game.** The simulation is bit-identical to OpenTyrian2000: enemy patterns, weapons, collisions, spawns, random numbers, music and controls. One change is deliberate: pickups are collected as soon as the ship touches them. The ship stays inside the classic playfield. The five bundled demos replay tick for tick against the original.

Keyboard controls, network play and the other upstream notes are in [README](README).

## Platforms

| Platform | Status |
|---|---|
| Android 9 and newer (armeabi-v7a, arm64-v8a) | The product, including 32-bit Android TV boxes and projectors |

No other platform is supported. The upstream OpenTyrian2000 ports (DOS, ESP32, PSP, PS Vita, PS2, Nintendo DS, 3DS, GameCube, Wii, Switch, iOS, tvOS, visionOS, classic Mac OS, older Mac OS X, SDL1, Visual Studio, and the Linux, Windows and macOS app builds) and their build files are not part of this tree; they remain in the upstream project and in this repository's history.

## Game data

The game needs the Tyrian 2000 data files. They are freeware and are not included. Download [tyrian2000.zip](https://www.camanis.net/tyrian/tyrian2000.zip) and put its files in `data/` at the repository root. Don't modify these files: HD art matches each original file by checksum.

The game reads that data from one resource pack, `tyrian2046.pak`, built from `data/` with the project's development tools, which check every file against its pinned checksum. Like the HD files, the pack is generated on your machine and never committed or distributed. The game finds it with `--pack=FILE`, or as `tyrian2046.pak` in the `--data=DIR` directory.

## HD art

The pack holds every sprite, tile and picture with its HD art at 2×, mapped into the original palettes, built from the companion files the development tools generate: the 2046™ title logo, the redrawn USP Talon, Stalker, Silver Ship and Dragonwing, and redrawn coins, gems, crystals, fruit and treasures. Images without HD art draw their original pixels at 2×. Three files still sit beside the data:

| File | Contents | Without it |
|---|---|---|
| `hud2046.hd2` | the widescreen HUD | the game stops with an error at startup |
| `menu2046.hd2` | frames around menus and pictures in the wide view | empty margins |
| `mapedges.bin` | extra tile columns where the wide view reaches past a level's map | nothing past the map |

Tyrian 2000's data is freeware with no specific licence. So the HD files are generated on your machine from your own copy of the data, with the project's development tools, which aren't part of this repository. They are never committed or distributed.

The game looks for these files in the `--hd=DIR` directory first, then in `data/hd/`, then in `data/`. Each directory needs a `thd2.index` integrity file with each `.hd2` file's size and CRC-32; `android-project/thd2_index.py` writes one. If an `.hd2` file is missing from the index or fails its check, the game ignores it.

## Building

### Android

You need JDK 17, Android SDK platform 35 with build-tools 35.0.0, NDK 27.0.12077973, the resource pack (`.dev/assets/tyrian2046.pak`, or `-Ppack=FILE`) and an HD pack that contains `hud2046.hd2`. Release builds stop with an error without it. `android-project/build.sh` sources an optional toolchain script (`TOOLCHAIN_ENV`) and writes `local.properties` from `ANDROID_HOME`. [android-project/README.md](android-project/README.md) has the details.

```sh
android-project/build.sh -PhdAssets="$PWD/build/hd"
adb install -r android-project/app/build/outputs/apk/release/app-release.apk
```

The APK contains both ABIs and is signed with your local debug key. On first launch, and after every reinstall, the app copies the data and HD files to its own storage. Settings and saves survive `adb install -r`. The APK contains your data and HD files, so keep it on your own devices.

## New settings and controls

These settings are in Setup → Graphics, and Language is in Setup:

| Setting | Values | Default | Effect |
|---|---|---|---|
| Haze | On, Off | On | The playfield outside the classic area is drawn two brightness steps darker, so the original field of play stands out. The HUD columns, messages and menu frames stay bright. |
| Language | English, 中文 | English | Story briefings and datacubes. 中文 needs the local translation files in `data/i18n/`; any line without a translation shows in English. The change applies the next time a story screen opens. |


Choosing 1 Player Full Game, 1 Player Arcade or 2 Player Arcade with saved progress asks whether to resume it, with Resume selected, or start a new game. Saves are kept in `saves.cfg` on three Load Game pages, each with ten named rows and a latest row: the full game, two players, and arcade, which also holds Super Arcade and Super Tyrian games. A game saves to its own mode's page; the level-start backup, the savepoints and every named save update that page's latest row, which Resume and the retry after losing load. A `tyrian.sav` from OpenTyrian2000 or v1.0 is imported once and left as it is.

- **Display.** The 384×216 canvas always scales by whole multiples, with sharp pixels: 5× fills 1920×1080. Android always runs fullscreen. On the desktop bench the window opens at 768×432 and can grow but not shrink; Setup → Graphics → Display switches between the window and fullscreen, as does Alt+Enter.
- **Custom ship.** A ship from the original's ship editor (`newsh$.shp`) goes in the user directory; on Android, in `/sdcard/Android/data/org.libsdl.opentyrian/files/`, where a file manager or USB can put it. It draws its own pixels at 2×, or the HD art when it is the unchanged original file.
- **Pointer.** Mouse, touch and air-mouse steering keep the original gain. The pointer hides while you use keys, a remote or a gamepad, and comes back when the mouse moves.
- **Controllers.** Only devices with sticks count as joysticks; TV remotes and keypads act as keyboards, and a remote's OK confirms and Back goes back in every menu (Back on the title quits, as Escape does). The game detects joysticks again whenever one connects or disconnects. Gamepads use A to fire, B to change fire mode, LB and RB for the sidekicks, Back for the in-game menu and Start to pause; in menus, A and Start confirm and B and Back go back. A new 2-player arcade game gives player 1 Joystick 1 and player 2 Joystick 2; a player whose joystick isn't connected gets the keyboard, or the mouse when the other player has the keyboard.

## Pickups and capsules

A pickup is collected as soon as the ship's box touches the item's outline, shrunk by 10% so that touching its glow isn't enough. Enemy collisions are the original's, and the demos play back and record with the original pickup rule, so they replay as recorded.

Static pickups glow with a soft pulsing light, and the colour tells you the kind: red armour repair, gold cash, orange superbombs, blue front, rear and sidekick capsules (each in its own background colour), and a colour-cycling glow for special weapons. Animated pickups such as spinning coins and flashing datacubes have no glow. In two-player games a capsule only one player can collect shows "1P" or "2P" above it: front weapons and specials belong to player 1, rear weapons and sidekicks to player 2.

## Chinese

Setup → Language switches the story text to Simplified Chinese. The translation (story briefings and all datacubes) is a local catalog in `data/i18n/`, built from your own data with the development tools and not part of this repository. Story pages use Fusion Pixel 10px at double size in beige, datacube text Fusion Pixel 12px, and menu text such as the datacube senders Fusion Pixel 10px in the menu font's lighting, beside a hand-drawn 中文. The fonts are OFL 1.1.

## Credits and licences

- OpenTyrian is by The OpenTyrian Development Team. OpenTyrian2000 is by Kaito Sinclaire, Andy Vandijck and contributors. OpenTyrian 2046 is distributed under their licence, the GNU General Public License version 2 or (at your option) any later version. See [COPYING](COPYING).
- The original Tyrian artwork is by Daniel Cook, released on [Lost Garden](https://lostgarden.com/2007/04/05/free-game-graphics-tyrian-ships-and-tiles/) under [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). The HD art that the pipeline generates is derived from it. That licence doesn't cover the artwork added in Tyrian 2000.
- The Chinese text uses [Fusion Pixel Font](https://github.com/TakWolf/fusion-pixel-font) 12px and 10px, released under the SIL Open Font License 1.1, with its component notices in `assets/i18n/licenses/`.
- Jason Emery released the Tyrian 2000 data files as freeware. They are not covered by the GPL and are not part of this repository.
