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

## Install on your 3DS

Download `SDSW-Save-Editor.cia` from the [latest release](https://github.com/dizcat-O/Steel-Diver-Sub-Wars-Save-Editor-3DS/releases/latest),
or install it straight from the console with a QR code. In **FBI** open **Remote Install**, choose **Scan QR Code**
and scan this code:

<p align="center"><img src="docs/qr-fbi.png" alt="QR code: https://is.gd/sdsw_editor" width="300"></p>

The code holds the short link `https://is.gd/sdsw_editor`, which redirects to
`https://github.com/dizcat-O/Steel-Diver-Sub-Wars-Save-Editor-3DS/releases/latest/download/SDSW-Save-Editor.cia`
(always the newest release). The link is short on purpose: the code is only 25x25 squares, so the low-resolution 3DS
camera reads it easily. Any app that can download a URL from a QR code (not only FBI) can use the same link.

Tips: show the code on a large bright screen, fill the camera view with it and hold the 3DS steady.
If scanning does not work, download the `.cia` on a computer, copy it to the SD card and install it from FBI → SD.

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
python gen/gen_banner.py --exefs <folder with the game's banner.bin and icon.bin>
```

`gen_banner.py` rebuilds the Home menu icon and the 3D banner from the game's own ones, recolored purple and lettered
"Dizcat's SDSW Save Editor" (it decodes / re-encodes the PICA200 ETC1 textures, see `gen/pica_tex.py`). Without it the
build uses the original drawn icon and a flat banner.

`gen/gen_gamedata.py` regenerates `source/gamedata.c` (submarine / crew names, rank table) from decoded game XML; the
generated file is committed so this step is optional.

## Tests (no console needed)

* `tests/build_tests.bat` then `python tests/test_core.py` - the C save container (`source/save.c`) against an independent
  Python implementation of the format (byte-exact round trips, edits, corruption, big saves). Needs MSVC.
* `tests/build_sim.bat` - headless simulation of the whole UI logic (`ui.c`, `views.c`) with stubbed hardware: it presses
  buttons, taps the keypad and checks the resulting save data.

## Save format

`docs/SAVE_FORMAT.md`: file `/save` = `u32 crc32 | u32 version (27) | u32 nInts | u32 nArrays | ints (name\0 + i32) |
arrays (name\0 + u32 count + i32[])`. It was reverse engineered from the game's `sysSaveDataSave / Load` natives.

## License

GPL-3.0-or-later, see `LICENSE`. `app.rsf` is derived from the [Checkpoint](https://github.com/FlagBrew/Checkpoint)
build files (GPL-3.0). `makerom` and `bannertool` are downloaded from their own projects and are not redistributed here.

## Updates

At startup the editor looks at `update/app.json` on the main branch and offers to install a newer CIA (Tools > Check for updates does it
on demand). The download is checked against the size and SHA-256 of the manifest. To release: raise `VERSION_*` in the `Makefile`,
build, run `python scripts/publish_update.py "notes"` and push `update/`.

## Online stats

The game keeps the player's online stats twice (`save.multi.<stat>` and `save.multi.card000.<stat>`) and, at every start, forces
`games = wins + losses + ties + quits` and copies the own card back over the totals. When you save, the editor keeps both in step
(whichever side you edited wins) and raises `games` if needed, so edited stats such as quits stay.
