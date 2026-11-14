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
| macOS (SDL3) | A development and regression bench only, built with `tools/desktop/build.sh` |

No other platform is supported. The upstream OpenTyrian2000 ports (DOS, ESP32, PSP, PS Vita, PS2, Nintendo DS, 3DS, GameCube, Wii, Switch, iOS, tvOS, visionOS, classic Mac OS, older Mac OS X, SDL1, Visual Studio, and the Linux, Windows and macOS app builds) and their build files are not part of this tree; they remain in the upstream project and in this repository's history.

## Game data

The game needs the Tyrian 2000 data files. They are freeware and are not included. Download [tyrian2000.zip](https://www.camanis.net/tyrian/tyrian2000.zip) and put its files in `data/` at the repository root. Don't modify these files: HD art matches each original file by checksum.

## HD art

HD art lives in companion files next to the original data:

| File | Contents | Without it |
|---|---|---|
| `<original>.hd2` | sprites, tiles and pictures at 2×, mapped into the original palettes; the 2046™ title logo; redrawn USP Talon, Stalker, Silver Ship and Dragonwing | the original pixels at 2× and the original "2000" logo |
| `hud2046.hd2` | the widescreen HUD | the game stops with an error at startup |
| `menu2046.hd2` | frames around menus and pictures in the wide view | empty margins |
| `pickups2046.hd2` | redrawn SVG art for coins, gems, crystals, fruit and treasures | the original cash art |
| `mapedges.bin` | extra tile columns where the wide view reaches past a level's map | nothing past the map |

Tyrian 2000's data is freeware with no specific licence. So the HD files are generated on your machine from your own copy of the data. They are never committed or distributed.

The game looks for companions in the `--hd=DIR` directory first, then in `data/hd/`, then in `data/`. Each directory needs a `thd2.index` integrity file, written by `tools/hdassets/integrity.py`. If a companion is missing from the index or fails its check, the game ignores that file and draws the original art.

### Building the HD files

The asset tools run on macOS and need:

- Python 3.12 or newer and [uv](https://docs.astral.sh/uv/)
- [Real-ESRGAN ncnn Vulkan](https://github.com/xinntao/Real-ESRGAN-ncnn-vulkan) with the `realesrgan-x4plus` and `realesrgan-x4plus-anime` models, by default at `~/.local/share/opentyrian-toolchain/realesrgan/realesrgan-ncnn-vulkan` with `models/` next to it (override with `--upscaler PATH` and `--models DIR`)
- Google Chrome, which renders the logo headless (`--chrome PATH`)
- Homebrew SDL3 and the Xcode command-line tools, which the HUD captures use to build the engine

Run these from the repository root:

```sh
# HD art and the 2046 logo, into build/hdassets/ai/
uv run tools/hdassets/build.py

# widescreen HUD and menu frames, into build/hud/
uv run --with numpy tools/hud/capture.py --hd build/hdassets/ai
uv run --with numpy tools/hud/capture.py --screens --hd build/hdassets/ai
uv run --with pillow --with numpy tools/hud/build.py --hd build/hdassets/ai

# map edges, into build/levels/
uv run --with pillow --with numpy tools/levels/build.py
python3 tools/levels/pack_edges.py build/levels/edges.json build/levels/mapedges.bin

# cash pickups, into build/pickups2046/
uv run --with numpy==2.5.4 --with pillow==13.0.0 python tools/pickups2046/render.py
uv run --with numpy==2.5.4 --with pillow==13.0.0 python tools/pickups2046/pack.py build/pickups2046/planes build/pickups2046

# redrawn ships, as content overrides for the main shape files
uv run --with numpy==2.5.4 --with pillow==13.0.0 python tools/talon2046/render.py
uv run --with numpy==2.5.4 --with pillow==13.0.0 python tools/talon2046/make_overrides.py
uv run --with numpy==2.5.4 --with pillow==13.0.0 python tools/ships2046/build.py

# assemble, patch in the ships and seal the pack
mkdir -p build/hd
cp build/hdassets/ai/*.hd2 build/hud/hud2046.hd2 build/hud/menu2046.hd2 build/pickups2046/pickups2046.hd2 build/levels/mapedges.bin build/hd/
uv run --with numpy==2.5.4 --with pillow==13.0.0 python tools/hdassets/patch_overrides.py build/hd build/talon2046/overrides/manifest.json
uv run --with numpy==2.5.4 --with pillow==13.0.0 python tools/hdassets/patch_overrides.py build/hd build/ships2046/overrides/manifest.json
python3 tools/hdassets/integrity.py build/hd
```

The first run takes a few minutes. Later runs reuse the cached upscaler output. Each tool writes review sheets next to its output; see [tools/hdassets/README.md](tools/hdassets/README.md), [tools/hud/README.md](tools/hud/README.md) and [tools/levels/README.md](tools/levels/README.md).

### The 2046 logo

The title logo is part of the HD art. [tools/logo2046/glyphs.svg](tools/logo2046/glyphs.svg) draws the new 4 and 6. `tools/hdassets/build.py` renders them into the title sprite and keeps the original 2, 0 and ™. To render only the logo images for review, run `uv run tools/hdassets/make_logo.py`.

## Building

### Desktop (macOS, development only)

The desktop build runs the regression gates and development tools; it isn't a product. You need the Xcode command-line tools and Homebrew SDL3 (`brew install sdl3`).

```sh
tools/desktop/build.sh
build/desktop/opentyrian2000 --data=data --hd=build/hd
```

The pack given with `--hd` must contain `hud2046.hd2`.

To include network play, run `OPENTYRIAN_NETWORK=1 tools/desktop/build.sh`; the binary goes to `build/desktop-network/`. The build includes the replay harness that the regression gates use. It does nothing unless its `OPENTYRIAN_*` environment variables are set. [tools/desktop/README.md](tools/desktop/README.md) describes the gates.

### Android

You need JDK 17, Android SDK platform 35 with build-tools 35.0.0, NDK 27.0.12077973, the game data in `data/` and an HD pack that contains `hud2046.hd2`. Release builds stop with an error without it. `android-project/build.sh` sources an optional toolchain script (`TOOLCHAIN_ENV`) and writes `local.properties` from `ANDROID_HOME`. [android-project/README.md](android-project/README.md) has the details.

```sh
android-project/build.sh -PhdAssets="$PWD/build/hd"
adb install -r android-project/app/build/outputs/apk/release/app-release.apk
```

The APK contains both ABIs and is signed with your local debug key. On first launch, and after every reinstall, the app copies the data and HD files to its own storage. Settings and saves survive `adb install -r`. The APK contains your data and HD files, so keep it on your own devices.

[tools/perf/README.md](tools/perf/README.md) describes the kit that measures frame times on an Android device.

## New settings and controls

These settings are in Setup → Graphics, and Language is in Setup:

| Setting | Values | Default | Effect |
|---|---|---|---|
| Art | HD, Classic | HD | Classic shows the original pixels at 2×. The 2046 logo, HUD and menu frames look the same in both. The change applies immediately. |
| Haze | On, Off | On | The playfield outside the classic area is drawn two brightness steps darker, so the original field of play stands out. The HUD columns, messages and menu frames stay bright. |
| Language | English, 中文 | English | Story briefings and datacubes. 中文 needs the local translation files in `data/i18n/`; any line without a translation shows in English. The change applies the next time a story screen opens. |


Choosing 1 Player Full Game, 1 Player Arcade or 2 Player Arcade with saved progress asks whether to resume it, with Resume selected, or start a new game. Each of these modes keeps its latest save in the last slot of its own Load Game page: 11 for the full game, 22 for two players and 33 for 1 Player Arcade, whose page is stored after the original data in `tyrian.sav`. The level-start backup and every manual save update that slot.

- **Display.** The 384×216 canvas always scales by whole multiples, with sharp pixels: 5× fills 1920×1080. Android always runs fullscreen. On the desktop bench, windows smaller than 768×432 fit the canvas and smooth it, and Scaler only sets the window size.
- **Pointer.** Mouse, touch and air-mouse steering keep the original gain. The pointer hides while you use keys, a remote or a gamepad, and comes back when the mouse moves.
- **Controllers.** Only devices with sticks count as joysticks; TV remotes and keypads act as keyboards. The game detects joysticks again whenever one connects or disconnects. Gamepads use A to fire, B to change fire mode, LB and RB for the sidekicks, Back for the in-game menu and Start to pause; in menus, A and Start confirm and B and Back go back. A new 2-player arcade game gives player 1 Joystick 1 and player 2 Joystick 2; a player whose joystick isn't connected gets the keyboard, or the mouse when the other player has the keyboard.

## Pickups and capsules

A pickup is collected as soon as the ship's box touches the item's outline, shrunk by 10% so that touching its glow isn't enough. Enemy collisions are the original's, and the demos play back and record with the original pickup rule, so they replay as recorded.

Static pickups glow with a soft pulsing light, and the colour tells you the kind: red armour repair, gold cash, orange superbombs, blue front, rear and sidekick capsules (each in its own background colour), and a colour-cycling glow for special weapons. Animated pickups such as spinning coins and flashing datacubes have no glow. In two-player games a capsule only one player can collect shows "1P" or "2P" above it: front weapons and specials belong to player 1, rear weapons and sidekicks to player 2.

## Chinese

Setup → Language switches the story text to Simplified Chinese. The translation (story briefings and all datacubes) is built on your machine into `data/i18n/`; the font is Fusion Pixel 12px, OFL 1.1. See [tools/i18n/README.md](tools/i18n/README.md).

## Credits and licences

- OpenTyrian is by The OpenTyrian Development Team. OpenTyrian2000 is by Kaito Sinclaire, Andy Vandijck and contributors. OpenTyrian 2046 is distributed under their licence, the GNU General Public License version 2 or (at your option) any later version. See [COPYING](COPYING).
- The original Tyrian artwork is by Daniel Cook, released on [Lost Garden](https://lostgarden.com/2007/04/05/free-game-graphics-tyrian-ships-and-tiles/) under [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). The HD art that the pipeline generates is derived from it. That licence doesn't cover the artwork added in Tyrian 2000.
- The Chinese text uses [Fusion Pixel Font](https://github.com/TakWolf/fusion-pixel-font) 12px, released under the SIL Open Font License 1.1, with its component notices in `assets/i18n/licenses/`. The Orbitron font in `tools/icons/fonts/` is also under the OFL.
- Jason Emery released the Tyrian 2000 data files as freeware. They are not covered by the GPL and are not part of this repository.
