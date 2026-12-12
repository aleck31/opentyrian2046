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

The game reads that data from one resource pack, `tyrian2046.pak`, built from `data/` with the project's development tools, which check every file against its pinned checksum. Like the HD art, the pack is generated on your machine and never committed or distributed. The game finds it with `--pack=FILE`, or as `tyrian2046.pak` in the `--data=DIR` directory.

## HD art

The pack holds every sprite, tile and picture with its HD art at 2×, mapped into the original palettes: the 2046™ title logo, the redrawn USP Talon, Stalker, Silver Ship and Dragonwing, and redrawn coins, gems, crystals, fruit and treasures. Images without HD art draw their original pixels at 2×. It also holds the widescreen HUD, the frames around menus and pictures in the wide view, the extra tile columns where the wide view reaches past a level's map, the Chinese translation when you build one, and the Chinese font.

Tyrian 2000's data is freeware with no specific licence. So the HD art is generated on your machine from your own copy of the data, with the project's development tools, which aren't part of this repository. It is never committed or distributed.

## Building

### Android

You need JDK 17 or newer (21 is what the project builds with), Android SDK platform 35 with build-tools 35.0.0, NDK 27.0.12077973, and the resource pack (`.dev/assets/tyrian2046.pak`, or `-Ppack=FILE`); builds stop with an error without it. `android-project/build.sh` sources an optional toolchain script (`TOOLCHAIN_ENV`) and writes `local.properties` from `ANDROID_HOME`. [android-project/README.md](android-project/README.md) has the details.

```sh
android-project/build.sh
adb install -r android-project/app/build/outputs/apk/release/app-release.apk
```

The APK contains both ABIs and is signed with your local debug key. The game reads the pack inside the APK; an earlier version's extracted copy of the data is deleted at launch. Settings and saves survive `adb install -r`. The APK contains your game data and HD art, so keep it on your own devices.

## New settings and controls

These settings are in Setup → Graphics, and Language is in Setup:

| Setting | Values | Default | Effect |
|---|---|---|---|
| Haze | On, Off | On | The playfield outside the classic area is drawn two brightness steps darker, so the original field of play stands out. The HUD columns, messages and menu frames stay bright. |
| Language | English, 中文 | English | Story briefings and datacubes. 中文 needs a pack built with the local translation; any line without a translation shows in English. The change applies the next time a story screen opens. |


Choosing 1 Player Full Game, 1 Player Arcade or 2 Player Arcade with saved progress asks whether to resume it, with Resume selected, or start a new game. Saves are kept in `saves.cfg` on three Load Game pages, each with ten named rows and a latest row: the full game, two players, and arcade, which also holds Super Arcade and Super Tyrian games. A game saves to its own mode's page; the level-start backup, every won level, the savepoints and every named save update that page's latest row, which Resume and the retry after losing load. A `tyrian.sav` from OpenTyrian2000 or v1.0 is imported once and left as it is.

- **Display.** The 384×216 canvas always scales by whole multiples, with sharp pixels: 5× fills 1920×1080. Android always runs fullscreen. On the desktop bench the window opens at 768×432 and can grow but not shrink; Setup → Graphics → Display switches between the window and fullscreen, as does Alt+Enter.
- **Custom ship.** A ship from the original's ship editor (`newsh$.shp`) goes in the user directory; on Android, in `/sdcard/Android/data/org.libsdl.opentyrian/files/`, where a file manager or USB can put it. It draws its own pixels at 2×, or the HD art when it is the unchanged original file.
- **Pointer.** Mouse, touch and air-mouse steering keep the original gain. The pointer hides while you use keys, a remote or a gamepad, and comes back when the mouse moves.
- **Controllers.** Only gamepads SDL recognises count as joysticks, which covers Xbox, PlayStation, Switch Pro, 8BitDo and most current pads; other joysticks are ignored, and TV remotes and keypads act as keyboards, and a remote's OK confirms and Back goes back in every menu (Back on the title quits, as Escape does). The game detects joysticks again whenever one connects or disconnects. Gamepads use A to fire, B to change fire mode, LT and RT for the sidekicks, X for a super bomb, Back for the in-game menu and Start to pause; in 1 Player Arcade and Super Tyrian, LB and RB switch the front and rear guns to their next remembered weapons and Y the sidekicks; in 2 Player Arcade, LB switches the player's own gun, as player 1's RB does, and player 2's RB switches player 2's sidekicks; Y does nothing there. In 2 Player Arcade, player 1 holds LT to dock with player 2 when the ships touch, then flies both while player 2's stick aims the gun; another press of LT undocks. A gamepad without some of these inputs, such as triggers, leaves those actions unassigned for the joystick menu. In menus, A and Start confirm and B and Back go back. On the keyboard and mouse, which have no bomb key, either sidekick button also drops a super bomb, as in the original. A 2-player arcade game gives its players the connected gamepads first, then the keyboard, then the mouse: two pads are Joystick 1 and 2, one pad goes to player 1 and the keyboard to player 2, and with none player 1 has the keyboard and player 2 the mouse. It does so when the game starts or is loaded and whenever a joystick connects or disconnects; a choice made in the shop's 2-player menu holds until then.

## Pickups and capsules

A pickup is collected once its pixels touch the ship's on screen: a spinning coin in the phase it shows, and neither the glow nor the sidekicks count. Enemy collisions are the original's, and the demos play back and record with the original pickup rule, so they replay as recorded.

Static pickups glow with a soft pulsing light, and the colour tells you the kind: red armour repair, gold cash, orange superbombs, blue front, rear and sidekick capsules (each in its own background colour), and a colour-cycling glow for special weapons. Animated pickups such as spinning coins and flashing datacubes have no glow. In two-player games a capsule only one player can collect shows "1P" or "2P" above it: front weapons and specials belong to player 1, rear weapons and sidekicks to player 2.

In 1 Player Arcade, 2 Player Arcade and Super Tyrian, lives are their own count: each player starts with 3, keeps them from level to level and has at most 9. The HUD shows them as the ship icon and a count. The front power capsule gives player 1 a life and the rear one player 2, whoever collects it, and brings that player back when they are out; in one-player games the rear capsule still powers up the rear gun. A gun's level rises with purple balls and capsules of its current weapon. A death costs a life and one level of the main gun; when the ship respawns, the level drops from just above it as a capsule of the gun's weapon, and collecting it gives the level and the weapon back. The last life keeps its level.

## Chinese

Setup → Language switches the story text to Simplified Chinese. The translation (story briefings and all datacubes) is a local catalog, built from your own data with the development tools into the pack and not part of this repository. Story pages use Fusion Pixel 10px at double size in beige, datacube text Fusion Pixel 12px, and menu text such as the datacube senders Fusion Pixel 10px in the menu font's lighting, beside a hand-drawn 中文. The fonts are OFL 1.1.

## Credits and licences

- OpenTyrian is by The OpenTyrian Development Team. OpenTyrian2000 is by Kaito Sinclaire, Andy Vandijck and contributors. OpenTyrian 2046 is distributed under their licence, the GNU General Public License version 2 or (at your option) any later version. See [COPYING](COPYING).
- The original Tyrian artwork is by Daniel Cook, released on [Lost Garden](https://lostgarden.com/2007/04/05/free-game-graphics-tyrian-ships-and-tiles/) under [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). The HD art that the pipeline generates is derived from it. That licence doesn't cover the artwork added in Tyrian 2000.
- The Chinese text uses [Fusion Pixel Font](https://github.com/TakWolf/fusion-pixel-font) 12px and 10px, released under the SIL Open Font License 1.1, with its component notices in `assets/i18n/licenses/`.
- Jason Emery released the Tyrian 2000 data files as freeware. They are not covered by the GPL and are not part of this repository.
