# Changelog

This file lists the notable changes to OpenTyrian 2046. It follows the [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) format.

## Unreleased

## v1.3.2 — 2026-12-19

These changes are relative to v1.3.1.

### Added

- X on a gamepad, or Delete on a keyboard, deletes the selected save on the Load Game screen and on the Save and Load page between levels, after a confirmation that starts on Cancel. `[AUTOSAVE]` can't be deleted.

### Changed

- In 1 Player Arcade, 2 Player Arcade and Super Tyrian, a capsule of a gun's current weapon is worth four purple balls instead of a whole level, so later levels take more capsules: one capsule lifts a level 1 gun to level 3, and level 10 to 11 takes ten. A one-player rear gun keeps its own count. The capsule a death drops still gives the lost level back.
- The capsule a death drops flashes, so it stands out from ordinary weapon capsules.
- Saving to a row without a name offers the time of the save (month-day hour:minute) as its name, so saves made with a gamepad, which can't type, are told apart. The first key typed replaces it.
- The save screens show the row the game saves by itself as an underlined `[AUTOSAVE]` instead of LAST LEVEL. Save dims it and its cursor skips it, since only the game writes it.

### Fixed

- The name being typed when saving shows as it is typed; before, at most its first few letters showed.

## v1.3.1 — 2026-12-12

These changes are relative to v1.3.0.

### Changed

- In 2 Player Arcade, player 2's RB switches the sidekicks instead of the rear gun, so they switch without lifting the thumb off A. LB still switches the rear gun, and Y no longer does anything there.

### Fixed

- Episode 3 lists five datacubes before Savara Y, one more than the game holds; the fifth no longer writes past the datacube list into other game state.
- The joystick menu shows which action is selected while it waits for the input to assign.
- At the Slow game speed every frame takes the same 35.9 ms instead of alternating between 43.1 ms and 28.8 ms, so motion no longer judders. The speed is unchanged.
- The quit dialog's question sits where the original game draws it.

## v1.3.0 — 2026-12-11

These changes are relative to v1.2.0.

### Changed

- In 1 Player Arcade, 2 Player Arcade and Super Tyrian, lives are their own count instead of the main gun's power, so dying no longer weakens the gun for good. Each player starts with 3 lives instead of 1, keeps them from level to level and has at most 9. The front power capsule gives player 1 a life and the rear one player 2, whoever collects it; a player who is out comes back when their capsule is collected, or at the next level with 1 life. In one-player games the rear capsule still powers up the rear gun. At 9 lives a life capsule gives 1000 cash; in 1 and 2 Player Arcade, the levels' front power capsules turn into special weapons only once player 1 has 9 lives. A gun's level rises with purple balls and capsules of its current weapon. A death costs a life and one level of the main gun. When the ship respawns, the level drops from just above it as a capsule of the gun's weapon that only its owner can collect, and collecting it gives the level and the weapon back; a level that ends before the respawn returns it. The last life keeps its level, and so does a gun at level 1 or with a weapon that has no capsule (HotDog, Banana Blast, Atomic RailGun). Saves keep the lives; older saves start with 3. Network games and demos keep the original lives.
- In 2 Player Arcade the ships no longer dock whenever they overlap. Player 1 holds the left sidekick button (LT on a gamepad) to dock when the ships touch, and presses it again to undock; player 2 can't undock, and a docked ship that is shot down undocks at once. Docked, player 2's stick aims the gun without holding fire. Network games and demos keep the original docking.
- The HUD shows lives like superbombs, as the icon and a count such as x3, and greys the icon at x0; the count includes the current life and drops as soon as a ship is shot down. Superbombs now sit above lives in every layout. In two-player games player 1's special weapon moves up under the front gun, so both columns show the gun, that player's extras, superbombs and lives in the same order, and player 2's charge and sidekick level get a window each: the level lights one to three blue pips, and a full charge blinks briefly.
- 2 Player Arcade and network games start at the chosen difficulty instead of one step higher, which doubled the enemies' fire from the first level. Enemies there are 20% tougher instead, at every difficulty. Demos keep the original rule.

### Fixed

- About 150 HD pickup icons and capsules get back colours the upscaling lost: red and yellow details beside dark outlines, a flame's tail, a warhead's highlight, and the two missiles of Guided Bombs.
- In 2 Player Arcade, player 1 no longer gains 250 cash every tick while touching a rear weapon capsule, which only player 2 can collect. Demos keep the original.
- On Android TV, the remote and the device's built-in keypad and keyboard no longer become joysticks when a key is pressed while the game starts. They took the first joystick slots, so a two-player game put both players on them and left the gamepads as Joystick 4 and 5.

## v1.2.0 — 2026-11-20

These changes are relative to v1.1.0.

### Added

- In 1 Player Arcade, 2 Player Arcade and Super Tyrian, each gun remembers its last three weapons. On a gamepad, LB switches the front gun and RB the rear gun to the next remembered weapon, keeping its power; a front weapon brings its special weapon along. In two-player games each player's LB or RB switches that player's own gun. Saves keep the remembered weapons, and a new game starts without any.
- In the same modes, a capsule for the weapon a gun already fires raises its power by one; at the maximum it gives 1000 cash instead.
- In the same modes the sidekicks remember their last three kinds too, and Y switches to the next older ones as they were left, without refilling their ammo; each level starts them all full. These are player 1's sidekicks in 1 Player Arcade and Super Tyrian, and player 2's series with its level in 2 Player Arcade, where only player 2's Y switches. A capsule for remembered sidekicks brings them back in front, a series at its level. Saves keep them; network games keep the original sidekicks.
- Setup → Joystick has a Super Bomb row. Assigning an input to it or to another row takes that input off the other, so one press never fires an action and drops a bomb; a pad whose bomb was cleared drops no bombs until one is assigned.
- Network games check at connect that both players run the same game version and resource pack. On a mismatch the connect screen says so and the game doesn't start, instead of the two games drifting apart; a v1.1 player sees "Network version mismatch."

### Changed

- In the full game, 1 Player Arcade, 2 Player Arcade and Super Tyrian, the difficulty rises with progress through the episode instead of with the score: each episode starts at the chosen difficulty (one higher for two players) and goes up one step after 20%, 50% and 85% of its normal levels, three steps at most. Bonus levels and the mini-games don't count, and the end of an ENGAGE mini-game leaves the difficulty as it was. Super Arcade, timed battle and demos keep the score rule.
- Pickups are collected only once their pixels touch the ship's on screen, instead of when a box around the item touches the ship's box: a coin in an empty corner beside the ship's nose, or a spinning coin edge-on beside a wing, stays where it is. Sidekicks and glows don't count. Demos keep the original rule.
- On gamepads, LT and RT fire the sidekicks and X drops a super bomb, so firing a sidekick no longer spends a bomb; LB and RB switch the guns and Y the sidekicks. A gamepad without some of these inputs, such as triggers, leaves those actions unassigned for the joystick menu. Pads saved with the v1.1 defaults (LB and RB on the sidekicks) move to the new ones once; custom assignments stay, and so do LB and RB put back on the sidekicks afterwards. The keyboard and mouse, network games and demos keep the original rule: either sidekick button drops a bomb.
- Only gamepads SDL recognises count as joysticks, which covers Xbox, PlayStation, Switch Pro, 8BitDo and most current pads. Other joysticks are ignored and take no player or menu slot, so the buttons 1–6 default for them is gone.

### Fixed

- Winning a level saves the game, so quitting at the menu before the next level, or the app being closed there, resumes at that menu instead of replaying the level.
- Settings could be ignored at startup when the configuration happened to sit at certain memory addresses: the configuration parser now always reports a successful read.
- Two-player games give their players the connected gamepads first, then the keyboard, then the mouse, when the game starts, when a save is resumed or loaded, and whenever a joystick connects or disconnects. A save made with the keyboard and mouse no longer keeps the players off the pads, and a player can no longer end up on a joystick that isn't there ("Joystick 5" with two pads): only gamepads that open count.

## v1.1.0 — 2026-11-15

These changes are relative to v1.0.0.

### Added

- The wide HUD shows weapons as icons: FRONT and REAR show each gun's capsule (its shop icon when it never drops as one), sidekick plates show the sidekick's in-game sprite instead of its name, and empty slots show dim placeholders. Player 2's rear-gun mode is two small lamps beside REAR; in one-player games the POWER well is shorter, with lives and bombs under it.

### Changed

- Setup → Graphics has no Scaler, which only picked a window size; a saved scaler is ignored. The desktop window opens at 768×432 and can't be made smaller.
- On Android, Setup → Graphics has no Display item, since the game always runs fullscreen there.
- Chinese text takes the game's own font styles. Story pages are larger and beige: Fusion Pixel 10px at double size, 30 characters to a line, and they glow the way English ones do. Datacube text is one step darker, like the English small font. Menu text, such as the datacube senders, is Fusion Pixel 10px, 10 rows high with the menu font's lighting, beside the hand-drawn 中文 of Setup → Language.
- Menus read confirm, back and the directions from keys, remotes and gamepads directly, instead of turning gamepad presses into fake key presses. A TV remote's OK and Back now work in every menu; Back on the title quits, as Escape and B do. Keypad Enter confirms too.
- SuperCarrot, Gencore Phoenix and Maelstrom, Storm, Gencore II, the Nort Ship, U-Ship, Red Dragon and PeteZoomer are redrawn in HD in the USP Talon's style, in every banking frame; collision and the ground shadow keep the original shapes.
- Setup → Graphics has no Art item: the game always shows HD art, and images without HD art draw their original pixels at 2×. A saved Art setting is ignored.
- On Android, the game reads its data inside the APK instead of copying it to internal storage on first launch and after every update, and deletes the copy an earlier version made. Saves and settings stay.
- On Android, a custom ship (`newsh$.shp`) is read from `/sdcard/Android/data/org.libsdl.opentyrian/files/`, where a file manager or USB can put it.
- Saves are kept in a text file, `saves.cfg`, which a save replaces only once the new file is complete. A `tyrian.sav` from OpenTyrian2000 or v1.0 is imported once and never written again; its saves keep their pages and rows. An unreadable `saves.cfg` is kept as `saves.cfg.bad`, and neither file can stop the game at startup any more.
- Super Arcade and Super Tyrian games save on the 1 Player Arcade page and resume from 1 Player Arcade.

### Fixed

- A lost 1 Player Arcade or Super Tyrian game retries as the same game instead of going on as a full game. Demo recordings keep the original retry.
- A two-player game's savepoint before a mini-game and Super Arcade games no longer overwrite the full game's latest save, the one 1 Player Full Game resumes.
- Starting a level no longer crashes the game now and then: music changes no longer race the audio thread on SDL3.

## v1.0.0 — 2026-11-14

These changes are relative to upstream [OpenTyrian2000](https://github.com/andyvand/opentyrian2000).

### Added

- Wide view: a 16:9 camera that shows 28 more original pixels on the left, right and top of the playfield. The HUD sits in side columns, and gameplay doesn't change. It is the only view.
- Rendering at twice the original resolution in 256 colours with the original palettes, on a 768×432 canvas that fills 1920×1080.
- HD companion files (`.hd2`), loaded from `--hd=DIR`, `data/hd/` or the data directory and checked against a CRC-32 index (`thd2.index`). Art that is missing, rejected or damaged falls back to the original pixels at 2×.
- Setup → Graphics → Art (HD or Classic, default HD).
- Widescreen HUD art (`hud2046.hd2`) with layouts for one and two players, a message strip, a top band for boss bars and timers, and a low-armour flash. The game needs it and stops at startup with an error without it.
- The wide HUD's armour bar shows how much armour is left against the ship's maximum: red above half, brightest when full; amber from a quarter to half; and dark red flashing with black below a quarter, where the wide low-armour warning now starts.
- Map edge columns for the wide view, built from each level's own tiles (`mapedges.bin`).
- Painted frames in the wide view around menus, the shop, datacubes, pictures and cutscenes, which keep their 320×200 layout (`menu2046.hd2`).
- Margin haze in the wide view, which draws the playfield outside the classic area two brightness steps darker, with Setup → Graphics → Haze (On or Off, default On).
- Shot tails in the wide view: shots removed outside the classic playfield carry on to the edge of the wider view instead of vanishing.
- Small enemies entering at the top of the wide view fade in over four ticks.
- Pickup glows: static pickups give off a soft pulsing light that only brightens what lies behind them. Weapon and sidekick capsules glow in their own background colour, so front and rear capsules differ; special-weapon capsules cycle through the capsule colours; armour repair has a round red halo, static treasure a gold glow, and superbombs and the HOT DOG an orange glow beneath them. The pickups' own art is unchanged, and pickups that already animate get none.
- Redrawn cash pickups (`pickups2046.hd2`): coins, small gems and fruit are drawn at 1.5 times their size, centred where they were, and the big crystals and treasures get new art at their own size. Without the file, or with Art: Classic, pickups keep their original look.
- A redrawn USP Talon in the HD art: a sleeker delta wing with a raised centre ridge, in all five banking frames and in the Christmas colours, which keep the original's blue shoulder panels and red and white bands. Its hitbox and shadow are unchanged.
- The arcade ships redrawn in the same style: the Stalker (also the MicroCorp Stalker, Stalker-B, Prototype Stalker-C and The Stalker 21.126), the Silver Ship and the Dragonwing. Their hitboxes and shadows are unchanged.
- In two-player games, a weapon capsule only one player can collect shows a small "1P" or "2P" above it: front weapons and specials for player 1, rear weapons and sidekicks for player 2.
- The 2046™ title logo, drawn as part of the HD art.
- Android TV launcher entry.
- Android launcher icon (square, round and adaptive) and an Android TV banner with the OpenTyrian 2046 title.
- Resume: choosing 1 Player Full Game, 1 Player Arcade or 2 Player Arcade with saved progress offers to resume it (selected) or start a new game. Each mode keeps its latest save in its own slot, 11, 22 or 33, so playing one mode no longer replaces another's progress; 1 Player Arcade gets its own Load Game page, and its saves load as arcade games.
- Story text can be shown in Simplified Chinese: Setup → Language (English or 中文), with the briefings and all datacubes translated. The translation is a local, optional catalog; any line without a translation falls back to English. Chinese text is drawn with a bundled open-source pixel font (Fusion Pixel 12px, OFL 1.1) and wraps and scrolls correctly in the datacube viewer.

### Changed

- ARM CPUs select NEON sprite, tile, blend and filter kernels automatically, with scalar fallbacks.
- Masked sprite and tile copies use 16-byte NEON loads and stores, including density-two expansion.
- Lava and water filters process paired subpixels while preserving their original pixel recurrences.
- NEON darkening preserves the original ordered recurrence while processing paired subpixels and contiguous row spans.
- Android uses GPU palette lookup for sharp scaling when supported; smoothed scaling and other renderers retain RGB conversion.
- The game is named OpenTyrian 2046.
- Gameplay runs on a fixed timestep at the original tick rates (34.8 ticks/s at Normal). After a late frame, up to four ticks run before the next frame, so the game keeps its speed instead of slowing down.
- The fastest step of the Backspace+1 speed cycle runs at a fixed 72.8 ticks/s. It used to run as fast as the machine allowed.
- Scaler only sets the window size. The picture is drawn at 2× directly, so Scale2x and hqNx no longer filter it.
- Setup → Graphics → Scaling Mode is gone: the picture always scales by whole multiples with sharp pixels. A saved scaling mode is ignored.
- The Android app needs Android 9 or newer and ships armeabi-v7a and arm64-v8a only. The APK bundles your HD files along with the data.
- Android always runs fullscreen.
- Only Android is supported. The macOS SDL3 build is a development and regression bench. The upstream console, handheld, ESP32, DOS, Apple-platform, Linux and Windows ports and their build files are removed from this tree.
- Gamepads default to A to fire, B to change fire mode, LB and RB for the sidekicks, Back for the in-game menu and Start to pause. The old default, buttons 1–6, put pause on the Guide button, which Android TV keeps for itself. Assignments saved with the old default switch to the new one; custom assignments stay.
- In menus, a gamepad's A and Start confirm, and B and Back go back.
- Pickups are collected as soon as the ship touches them: the ship's box has to touch the item's drawn outline shrunk by 10%, not reach its centre. Enemy collisions are unchanged, and demos play back and record with the original rule, so the bundled demos play as recorded.
- A new 2-player arcade game gives player 1 Joystick 1 and player 2 Joystick 2 instead of the keyboard and mouse. A player whose joystick isn't connected gets the keyboard, or the mouse when the other player has the keyboard. Saved games that hold the old keyboard-and-mouse default switch to the joysticks.

### Fixed

- macOS and Linux builds compile again: `mkdir` gets the POSIX mode argument.
- The Android app builds from the public sources, reads the data it copies to its storage, and keeps settings and saves in app storage, because scoped storage blocks writes to shared storage.
- On Android, TV remotes and keypads without sticks stay keyboard input instead of taking joystick slots.
- Joysticks are detected again when one connects or disconnects, so a pad that wakes from sleep works.
- The mouse pointer stays hidden while keys, remotes or gamepads are in use, until the mouse moves.
- If a fullscreen request fails, the game falls back to a window once. On Android it used to recurse without end.
- The game recovers from a render device reset by recreating its texture.
- A gamepad's A button no longer gets lost in menus: the Return key it stands for could carry a stray Alt modifier and toggle fullscreen instead.
- Setup → Language draws 中文 in the menu font's style, and it highlights like the other options.
