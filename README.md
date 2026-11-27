# Dizcat's SDSW Save Editor

A full save editor for **Steel Diver: Sub Wars** (Nintendo 3DS), shipped as a `.cia` / `.3dsx` homebrew.
Touch UI with animated transitions, keypad modal, kinetic scrolling and a purple theme.

It opens the game's own save directly (no Checkpoint round trip), edits it, and writes it back with a fresh
checksum. A backup of the stored save is made before **every** write, and the written file is read back and compared.

> Unofficial fan project, not affiliated with Nintendo or Vitei. Steel Diver is a trademark of its owners.
> Back up your save before using any save editor. Editing online-facing values (rank, stats) may be detectable.

## Screenshots

Captured on a real New 3DS (build with the game's artwork):

<table>
<tr>
<td><img src="docs/screenshots/device-home.png" alt="Home on a 3DS" width="380"></td>
<td><img src="docs/screenshots/device-subs.png" alt="Submarines on a 3DS" width="380"></td>
</tr>
</table>

More screens, rendered from the UI code with the placeholder art:

<table>
<tr>
<td><img src="docs/screenshots/home.png" alt="Home" width="380"></td>
<td><img src="docs/screenshots/subs.png" alt="Submarines" width="380"></td>
</tr>
<tr>
<td align="center">Home: save summary, fleet banner, category tiles</td>
<td align="center">Submarines: unlocked / owned state per type</td>
</tr>
<tr>
<td><img src="docs/screenshots/crew.png" alt="Crew" width="380"></td>
<td><img src="docs/screenshots/numpad.png" alt="Keypad" width="380"></td>
</tr>
<tr>
<td align="center">Crew roster with toggles</td>
<td align="center">Touch keypad for exact values</td>
</tr>
<tr>
<td><img src="docs/screenshots/sub.png" alt="Submarine detail" width="380"></td>
<td><img src="docs/screenshots/raw.png" alt="Raw editor" width="380"></td>
</tr>
<tr>
<td align="center">Submarine detail: status, record, crew slots</td>
<td align="center">Raw editor: every key, with filter</td>
</tr>
</table>

The rendered images above are made from the app's real UI code (`tests/shot.c` records the draw calls of `ui.c` / `views.c`,
`tests/render_shots.py` paints them) with the placeholder art and a stand-in font, on made-up save data. On a console the
text uses the 3DS system font and, in a build made with the game's textures, the game's own pictures.

## Install on your 3DS

Download `SDSW-Save-Editor.cia` from the [latest release](https://github.com/dizcat-O/Steel-Diver-Sub-Wars-Save-Editor-3DS/releases/latest)
and install it with FBI, or install it straight from the console: in **FBI** open **Remote Install**, choose
**Scan QR Code** and scan this code (it points at the latest release):

<p align="center"><img src="docs/qr-fbi.png" alt="QR code for FBI: latest SDSW-Save-Editor.cia" width="220"></p>

`https://github.com/dizcat-O/Steel-Diver-Sub-Wars-Save-Editor-3DS/releases/latest/download/SDSW-Save-Editor.cia`

The released build uses generated placeholder artwork (see "Art" below); the game's own pictures are not redistributed.
If the Home menu keeps showing an old icon after an update, delete the old title in FBI (Titles) first and install again.

## What can be edited

| Screen | Content |
|---|---|
| Profile | online points / rank, gyro, invert Y, extra stick, Morse chat, play counters, shop / sale counters |
| Submarines | 39 types: unlocked / owned, games, wins, unlock day, expanded, paint pattern, crew slots |
| Crew | 40 crew members (rescued flags), rescue all / reset |
| Paint | pattern unlock flags, new markers, the three colors of each pattern |
| Single player | per stage / level: best medal, best time, play count, first try, medal counters; max medals; add a level entry |
| Multiplayer | totals (games, wins, kills, hits, distance, streak ...), per-stage game counts, battle record counters |
| Friend cards | every field of each card, max a card |
| Raw editor | **every** key of the save: filter, edit ints, open / resize / delete arrays, add keys |
| Tools | save, reload, backup / restore, "unlock everything" |

Controls: D-pad or touch to move, **A** edit, **B** back, **X** min / delete key, **Y** max, **L / R** multiply the step
(x10, x100), **START** save. The numeric keypad has MIN / MAX / DEL / +- keys.

## How it finds the save

The editor looks for the installed game (product code `CTR-N-JNU?`, plus the EU title id `00040000000D7E00`) on the SD
card and opens its save archive through `fs:USER`. This works because of the file-system permissions declared in
`app.rsf` (the same mechanism Checkpoint uses). The game must not be running. Backups go to
`sdmc:/3ds/SteelDiverSaveEditor/backups/`.

Only the **SD card install** (eShop / CIA) of the game is supported; cartridge saves are not.

## Building

Requirements (Windows):

1. [devkitPro](https://github.com/devkitPro/installer/releases) with the **Nintendo 3DS** components (devkitARM, libctru, citro2d / citro3d, tex3ds). Default folder `C:\devkitPro`.
2. Python 3 with Pillow (`pip install pillow`) for the art / sprite generators.
3. `powershell -ExecutionPolicy Bypass -File scripts/fetch_tools.ps1` downloads `makerom` and `bannertool` into `tools/`.

Then:

```powershell
python gen/gen_assets.py            # icon.png, banner.png, audio.wav   (original artwork)
python gen/gen_sprites.py --placeholder   # sprite sheets in data/        (neutral placeholder art)
powershell -ExecutionPolicy Bypass -File build.ps1        # -> SDSW-Save-Editor.cia
powershell -ExecutionPolicy Bypass -File build.ps1 all    # -> SDSW-Save-Editor.3dsx only
```

Install the `.cia` with FBI, or run the `.3dsx` from the Homebrew Launcher.

### Art

The released build uses pictures from the game (logo, submarine icons, crew portraits, ...) recolored to purple.
Those belong to their owners, so **they are not part of this repository** (`data/` and `assets/*.png` are git-ignored).
A clone builds with generated placeholder art. If you own the game you can extract its textures yourself and run:

```powershell
python gen/gen_sprites.py --ui <path to extracted UI textures>      # expects common_sub_icons/, common_crew_icons/, ...
python gen/gen_assets.py --logo <path>/mode_title_u/logo.png
```

`gen/gen_gamedata.py` regenerates `source/gamedata.c` (submarine / crew names, rank table) from decoded game XML; the
generated file is committed so this step is optional.

## Tests (no console needed)

* `tests/build_tests.bat` then `python tests/test_core.py` - the C save container (`source/save.c`) against an independent
  Python implementation of the format (byte-exact round trips, edits, corruption, big saves). Needs MSVC.
* `tests/build_shots.bat` + `python tests/render_shots.py` - regenerates `docs/screenshots/`.
* `tests/build_sim.bat` - headless simulation of the whole UI logic (`ui.c`, `views.c`) with stubbed hardware: it presses
  buttons, taps the keypad and checks the resulting save data.

## Save format

`docs/SAVE_FORMAT.md`: file `/save` = `u32 crc32 | u32 version (27) | u32 nInts | u32 nArrays | ints (name\0 + i32) |
arrays (name\0 + u32 count + i32[])`. It was reverse engineered from the game's `sysSaveDataSave / Load` natives.

## Known limits

* The meaning of a few keys is inferred from the game scripts (play time unit, the three pattern colors, medal numbering).
  Use the **Raw editor** for anything not covered, and keep the automatic backups.
* Submarine types 37-39 (COM drone, minnow, mini-boss) have no icon in the game.

## License

GPL-3.0-or-later, see `LICENSE`. `app.rsf` is derived from the [Checkpoint](https://github.com/FlagBrew/Checkpoint)
build files (GPL-3.0). `makerom` and `bannertool` are downloaded from their own projects and are not redistributed here.
