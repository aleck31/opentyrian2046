# OpenTyrian 2046

OpenTyrian 2046 is a remaster of [OpenTyrian2000](https://github.com/andyvand/opentyrian2000), the open-source port of the DOS shooter Tyrian 2000, for Android TV. It follows one rule: see more, play the same.

![The title screen with the 2046 logo](doc/screenshots/title.png)

- **Wider view.** A 16:9 camera shows about 40% more of each level: 28 original pixels more on the left, right and top, so enemies show up before they reach the classic screen. The HUD moves into columns beside the playfield. Menus, the shop, datacubes and cutscenes keep their 320×200 layout inside a frame.
- **2× detail.** Everything is drawn at twice the original resolution in the original 256-colour palettes, so palette effects work as before. HD art upscaled from the original sprites, tiles and pictures replaces the doubled pixels; faces and lettering that upscaling would distort keep their original pixels.
- **Same game.** The simulation is bit-identical to OpenTyrian2000: enemy patterns, weapons, collisions, random numbers and music. The five bundled demos replay tick for tick against the original. The changes below are deliberate; demos play by the original rules, and network games keep the original lives, weapons and docking.

![1 Player Arcade in the wide view, with the HUD columns beside the playfield](doc/screenshots/arcade.png)

It runs on Android 9 and newer (armeabi-v7a, arm64-v8a), including 32-bit Android TV boxes and projectors. The other upstream ports are not part of this tree; they remain in the upstream project and in this repository's history.

## Changes to play

- **Pickups** are collected as soon as their pixels touch the ship. Static pickups glow in the colour of their kind: red armour, gold cash, orange superbombs, blue capsules and a colour-cycling glow for specials. In two-player games a capsule only one player can collect shows "1P" or "2P".
- **Lives.** In 1 Player Arcade, 2 Player Arcade and Super Tyrian, each player starts with 3 lives and keeps up to 9. The front power capsule gives player 1 a life and the rear one player 2, and brings that player back when they are out. A death costs a life and one level of the main gun, which drops as a flashing capsule to collect again; the last life keeps its level.
- **Weapon memory.** In the same modes each gun remembers its last three weapons and the sidekicks their last three sets, switched with the gamepad buttons below; a capsule of the current weapon counts as four purple balls toward its next level.
- **Difficulty** in the full game and the arcade modes rises with progress through each episode instead of with the score: one step after 20%, 50% and 85% of its normal levels. 2 Player Arcade starts at the chosen difficulty with enemies 20% tougher.
- **Docking.** In 2 Player Arcade the ships dock only when player 1 holds LT as they touch.

## Controls

| Gamepad | Story | 1 Player Arcade, Super Tyrian | 2 Player Arcade |
|---|---|---|---|
| Stick, D-pad | Move | Move | Move; docked, player 2 aims the gun |
| A | Fire | Fire | Fire |
| B | Rear fire mode | Rear fire mode | Player 2: rear fire mode |
| LT, RT | Left, right sidekick | Left, right sidekick | Player 1: LT docks and undocks; player 2: sidekicks |
| X | Super bomb | Super bomb | Super bomb |
| LB | — | Next front gun | Next weapon of the player's own gun |
| RB | — | Next rear gun | Player 1: next front gun; player 2: next sidekicks |
| Y | — | Next sidekicks | — |
| Back, Start | Menu, pause | Menu, pause | Menu, pause |

| Keyboard | |
|---|---|
| Arrow keys | Move |
| Space | Fire |
| Enter | Rear fire mode |
| Left Ctrl, Left Alt | Left, right sidekick; either drops a super bomb |
| Escape, P | Menu, pause |

In menus, A, Start or Enter confirm and B, Back or Escape go back; on the save pages X or Delete deletes the selected save; a TV remote's OK and Back work in every menu, and Back on the title quits. Setup reassigns keys and gamepad buttons. Only gamepads SDL recognises count as joysticks; remotes and keypads act as keyboards. A 2-player arcade game gives its players the connected gamepads first, then the keyboard, then the mouse, and does so again whenever a gamepad connects or disconnects. Mouse, touch and air-mouse steering keep the original gain.

## Settings and saves

| Setting | Default | Effect |
|---|---|---|
| Setup → Graphics → Haze | On | The playfield outside the classic area is drawn two brightness steps darker. |
| Setup → Language | English | 中文 switches story briefings and datacubes to Simplified Chinese when the pack holds a translation. |

The 384×216 canvas scales by whole multiples with sharp pixels; 5× fills 1920×1080. Choosing a mode with saved progress offers to resume it. `saves.cfg` keeps three Load Game pages (full game, two players, arcade) with ten named rows and an `[AUTOSAVE]` row each, which the game keeps up to date by itself; a save is named after the time it is made unless you type a name; a `tyrian.sav` from OpenTyrian2000 is imported once. A ship from the original's ship editor (`newsh$.shp`) goes in `/sdcard/Android/data/org.libsdl.opentyrian/files/`.

## Building

The game needs the Tyrian 2000 data files, which are freeware and not included: put the files of [tyrian2000.zip](https://www.camanis.net/tyrian/tyrian2000.zip) in `data/`, unmodified. The game reads everything from one resource pack, `tyrian2046.pak`: the data, the HD art, the widescreen HUD and frames, and the Chinese font and translation. The project's development tools build it on your machine from `data/`; they are not part of this repository, and the pack is never committed or distributed.

The Android build needs JDK 17 or newer, Android SDK platform 35 with build-tools 35.0.0, NDK 27.0.12077973 and the pack in `data/` (or `-Ppack=FILE`). [android-project/README.md](android-project/README.md) has the details.

```sh
android-project/build.sh
adb install -r android-project/app/build/outputs/apk/release/app-release.apk
```

The APK holds both ABIs, is signed with your local debug key and contains your game data and HD art, so keep it on your own devices.

## Credits and licences

- OpenTyrian is by The OpenTyrian Development Team ([opentyrian/opentyrian](https://github.com/opentyrian/opentyrian)). OpenTyrian2000 is by Kaito Sinclaire, Andy Vandijck and contributors. OpenTyrian 2046 is distributed under their licence, the GNU General Public License version 2 or (at your option) any later version. See [COPYING](COPYING).
- The original Tyrian artwork is by Daniel Cook, released on [Lost Garden](https://lostgarden.com/2007/04/05/free-game-graphics-tyrian-ships-and-tiles/) under [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). The HD art and the screenshots here are derived from it. That licence doesn't cover the artwork added in Tyrian 2000.
- The Chinese text uses [Fusion Pixel Font](https://github.com/TakWolf/fusion-pixel-font), released under the SIL Open Font License 1.1, with its component notices in `assets/i18n/licenses/`.
- Jason Emery released the Tyrian 2000 data files as freeware. They are not covered by the GPL and are not part of this repository.
