# Changelog

This file lists the notable changes to OpenTyrian 2046. It follows the [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) format.

## Unreleased

These changes are relative to upstream [OpenTyrian2000](https://github.com/andyvand/opentyrian2000).

### Added

- Wide view: a 16:9 camera that shows 28 more original pixels on the left, right and top of the playfield. The HUD sits in side columns, and gameplay doesn't change. It is the only view.
- Rendering at twice the original resolution in 256 colours with the original palettes, on a 768×432 canvas that fills 1920×1080.
- HD companion files (`.hd2`), loaded from `--hd=DIR`, `data/hd/` or the data directory and checked against a CRC-32 index (`thd2.index`). Art that is missing, rejected or damaged falls back to the original pixels at 2×.
- Setup → Graphics → Art (HD or Classic, default HD).
- Asset pipeline (`tools/hdassets`) that generates HD art, including the Christmas sprites, from your own data with Real-ESRGAN and maps it into the original palettes.
- Widescreen HUD art (`hud2046.hd2`, from `tools/hud`) with layouts for one and two players, a message strip, a top band for boss bars and timers, and a low-armour flash. The game needs it and stops at startup with an error without it.
- The wide HUD's armour bar shows how much armour is left against the ship's maximum: red above half, brightest when full; amber from a quarter to half; and dark red flashing with black below a quarter, where the wide low-armour warning now starts.
- Map edge columns for the wide view, built from each level's own tiles (`mapedges.bin`, from `tools/levels`).
- Painted frames in the wide view around menus, the shop, datacubes, pictures and cutscenes, which keep their 320×200 layout (`menu2046.hd2`).
- Margin haze in the wide view, which draws the playfield outside the classic area two brightness steps darker, with Setup → Graphics → Haze (On or Off, default On).
- Shot tails in the wide view: shots removed outside the classic playfield carry on to the edge of the wider view instead of vanishing.
- Small enemies entering at the top of the wide view fade in over four ticks.
- Pickup glows: static pickups give off a soft pulsing light that only brightens what lies behind them. Weapon and sidekick capsules glow in their own background colour, so front and rear capsules differ; special-weapon capsules cycle through the capsule colours; armour repair has a round red halo, static treasure a gold glow, and superbombs and the HOT DOG an orange glow beneath them. The pickups' own art is unchanged, and pickups that already animate get none.
- Redrawn cash pickups (`pickups2046.hd2`, from `tools/pickups2046`): coins, small gems and fruit are drawn at twice their size, centred where they were, and the big crystals and treasures get new art at their own size. Collection is unchanged. Without the file, or with Art: Classic, pickups keep their original look.
- A redrawn USP Talon in the HD art: a sleeker delta wing with a raised centre ridge, in all five banking frames and in the Christmas colours. Its hitbox and shadow are unchanged.
- In two-player games, a weapon capsule only one player can collect shows a small "1P" or "2P" above it: front weapons and specials for player 1, rear weapons and sidekicks for player 2.
- The 2046™ title logo, drawn as part of the HD art.
- Android TV launcher entry.
- Android launcher icon (square, round and adaptive) and an Android TV banner with the OpenTyrian 2046 title.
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
- A new 2-player arcade game gives player 1 Joystick 1 and player 2 Joystick 2 instead of the keyboard and mouse. A player whose joystick isn't connected gets the keyboard, or the mouse when the other player has the keyboard. Saved games that hold the old keyboard-and-mouse default switch to the joysticks.

### Fixed

- macOS and Linux builds compile again: `mkdir` gets the POSIX mode argument.
- The Android app builds from the public sources, reads the data it copies to its storage, and keeps settings and saves in app storage, because scoped storage blocks writes to shared storage.
- On Android, TV remotes and keypads without sticks stay keyboard input instead of taking joystick slots.
- Joysticks are detected again when one connects or disconnects, so a pad that wakes from sleep works.
- The mouse pointer stays hidden while keys, remotes or gamepads are in use, until the mouse moves.
- If a fullscreen request fails, the game falls back to a window once. On Android it used to recurse without end.
- The game recovers from a render device reset by recreating its texture.
