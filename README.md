# ClueFinders 3rd Grade Adventures: Engine Rebuild

![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)

A from-scratch C11 rebuild of the engine behind **The ClueFinders 3rd Grade Adventures: Mystery of Mathra** (The Learning Company, 1997), so the original game runs on modern 64-bit Windows, with no compatibility mode, no 16-bit installer and no 8-bit display mode.

The engine is written fresh from a full Ghidra decompilation of the original `3rdadv32.exe`. It loads the game's own data files unchanged: resource archives, compiled scripts, animations, sounds, Smacker movies, fonts and the save file.

> **The game itself is not included.** This repository contains only the new engine, its tests and the reverse-engineering tools. You need your own copy of the original CD-ROM to play.

---

## Status

The whole game is playable from the opening movie to the ending:

- the sign-in screen, the level picker and the Hub
- all 22 worksheet puzzles, with treasures and the backpack toolkit
- the three mini-game "challenges", five levels each:
  - the Rings of Fire (MMA1)
  - the beetle wall (MMA2)
  - the word bridge (MMA3)
- the three key scenes (KY1–KY3)
- the LapTrap: map, progress report, ClueFinders Club, credits, settings, leveling and quit
- the practice map, the in-game dialogs, all movies, and the ending

Checks:

| Check | Result |
|---|---|
| Compiled scripts that start up cleanly (`tests/all_scripts.sh`) | **82 / 82** |
| Script classes the game creates that are implemented | **all** (`out/all_usage.txt` is empty) |
| Smacker movies matching the original decoder frame for frame (`tests/smk_all.sh`) | **41 / 41** |
| AddressSanitizer / UBSan sweep: every script's start-up, plus the practice, key, LapTrap and ending routes | **clean** |

Small known differences from the original are listed in [`docs/ENGINE_NOTES.md`](docs/ENGINE_NOTES.md), at the end of milestone 12.

---

## Getting the game files

Copy the game's CD-ROM to a folder. The engine needs these subfolders, matched case-insensitively:

| Folder | Used for |
|---|---|
| `Assets\` | `*.grp` resource archives: scripts, pictures, animations, sounds, puzzle data |
| `Movies\` | the `*.smk` Smacker movies |
| `95instal\Fonts\` | the TrueType fonts, and `Font.dll` (the bitmap fonts) |
| `95instal\3rdadv32.exe` | optional: the in-game dialogs are built from its own dialog resources |

Players are saved in `3rdadv.dat`, in the original's format, in the `--save` folder (default: the current folder).

---

## Building

The engine is plain C11 with no third-party libraries. The Windows build needs only system DLLs (gdi32, user32, winmm).

On Linux or WSL (Ubuntu):

```sh
sudo apt install build-essential gcc-mingw-w64-x86-64
cd engine
make all        # build/cf3-headless (test build) and build/cf3.exe (Windows)
```

| Target | Output | What it is |
|---|---|---|
| `make windows` | `build/cf3.exe` | a static 64-bit Windows program (Windows 7 to 11), in a resizable window with mouse, keyboard and sound |
| `make headless` | `build/cf3-headless` | a test build: virtual clock, scripted mouse input, frames written as PNG |

---

## Running

```powershell
engine\build\cf3.exe --data C:\Games\ClueFinders3 --save C:\Games\ClueFinders3\saves
```

Like the original, it starts with the opening movies and then the sign-in screen.

| Option | Meaning |
|---|---|
| `--data <folder>` | the game folder (the one with `Assets\`). By default it is searched for from the current folder upwards |
| `--save <folder>` | where `3rdadv.dat` lives |
| `--script <name.mps>` | start at another script, e.g. `Hub.mps`, `MMA2-3.mps`, `Map.mps` |
| `--player <name>` | sign a saved player in first (useful together with `--script`) |
| `--report` | on exit, list anything the scripts asked for that isn't implemented |

**In-game keys:**
- **Esc** interrupts the current animation queue.
- **Ctrl-Q** asks to quit.
- **Ctrl-R** on the sign-in list deletes a player (after asking).
- A click skips a movie.

### Developer options

| Option | Meaning |
|---|---|
| `--view --grp <file.grp> --aseq <id> [--seq n]` | show one animation |
| `--aseqinfo <file.grp> <id>...` | list an animation's sequences, cels and steps |
| `--disasm <script.mps>` | disassemble a compiled script |
| `--mpstest` | load every compiled script |
| `--smktest <movie.smk> <ref.txt>` | compare the movie decoder with reference checksums |

Headless build only:

| Option | Meaning |
|---|---|
| `--until <ms>` | stop at this virtual time |
| `--every <ms>` | write a PNG frame this often |
| `--out <dir>` | where the frames go |
| `--input <file>` | scripted input; lines like `5000 click 320 240`, `5100 down x y`, `5200 move x y`, `5300 up x y` |

Example: play the first Rings of Fire level for 60 seconds and save a frame every 5 seconds:

```sh
build/cf3-headless --data /path/to/ClueFinders3 --save saves --script MMA1-1.mps --player Sam \
                   --until 60000 --every 5000 --out frames
```

---

## Tests

```sh
cd engine
tests/all_scripts.sh /path/to/ClueFinders3   # runs every script's start-up headless; writes out/all_usage.txt and out/all_issues.txt
tests/smk_all.sh     /path/to/ClueFinders3   # movie decoder against reference checksums
tests/class_usage.sh /path/to/ClueFinders3   # which classes, properties and methods the scripts use
```

The game folder can also be set with `CF3_DATA`.

Memory-safety check (Linux, gcc):

```sh
gcc -std=c11 -D_DEFAULT_SOURCE -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
    -o /tmp/cf3-asan $(sed -n 's/^CORE = //p' Makefile) src/plat_headless.c -lm
ASAN_OPTIONS=detect_leaks=0 /tmp/cf3-asan --data /path/to/ClueFinders3 --script Map.mps --until 30000 --input route.txt
```

---

## How it works

The original is a Borland C++ 1996 program built on an in-house object library ("OM"). Most of the game is written in a small compiled scripting language: the `.mps` scripts, called "trinkets" in the original. The scripts create objects such as buttons, characters, animations, puzzles and scenes, set their properties, and react to their events. The mini-games, key scenes and the LapTrap are C++ scenes that the scripts only start.

The rebuild follows the same split:

```
engine/src/
├── main.c             entry point, command line, main loop
├── platform.h         the only system interface
│   ├── plat_win32.c       Windows: window, GDI blit, mouse/keys, waveOut audio
│   └── plat_headless.c    tests: virtual clock, scripted input, PNG frames
├── grp.c / aseq.c     RGrp archives; ASEQ animations and RRGB palettes
├── smk.c              Smacker video and audio decoder
├── snd.c              sound mixer (WAVE resources, movie audio)
├── ttf.c              TrueType rasteriser, and Mac NFNT bitmap fonts from Font.dll
├── png.c              minimal PNG writer (headless frames)
├── mps.c              the script loader, symbol table and interpreter
├── obj.c / action.c   script objects: classes, events, display list, input routing, action queues
├── world.c            the player database (3rdadv.dat) and world memory
├── dialog.c           in-game dialogs, built from the exe's own DIALOG/BITMAP resources
├── cls_ui.c           buttons, text, lists, keyboard input, alarms, sounds, player data
├── cls_action.c       the scene, movies, queues, delays, composite actions
├── cls_anim.c         animations, ambient animations, hot spots
├── cls_char.c         characters, lip-synced speech, fidgets
├── cls_puzzle.c       worksheet puzzles: answers, containers, drag and drop, scoring
├── cls_tool.c         treasures and the backpack toolkit
├── cls_laptrap.c      the LapTrap and its pages, the maps, the practice map
├── cls_scene.c        the level picker
├── mg.c / mg.h        building blocks for the C++-built scenes
├── cls_mma1..3.c      the three mini-games
├── cls_ky1..3.c       the three key scenes
└── cls_ending.c       the ending
```

The source has about 11,700 lines. Each file's header comment names the original classes and functions it was rebuilt from, so any behaviour can be traced back to the decompile.

---

## Reverse-engineering tools

`decompile/` holds the pipeline used to decompile the original binaries with [Ghidra](https://ghidra-sre.org/) (headless):

- `ghidra-scripts/full-pipeline.ps1` imports one binary, runs the recovery passes and exports C. It runs:
  - `Recover*.java`: function recovery
  - `Audit.java`, `Realign.java`, `FixFillers.java`: junk removal and alignment
  - `Coverage.java`: confirms every byte of the code section is accounted for
  - `ExportDecomp.java`: the export
- Naming passes: `NameClasses`, `NameFields`, `NameByUse`, `NameAuto`, `NameScriptHandlers`, `RecoverStructs`, `TypeFields` and others. They name classes from Borland RTTI, fields from their use, and script handlers from the script name tables.
- `grp-extract.ps1` / `grp-survey.ps1` unpack and survey the `.grp` archives.
- `tools/` contains:
  - `AseqExport.java` / `AseqDump.java` / `AseqConvert.java`: export animations as images
  - `NeRes.java`: NE (16-bit) resources
  - `MatchNames.java`: carries names across binaries by function matching
  - `SmackRef.ps1`: reference checksums from the original Smacker DLL

Setup: set `GHIDRA_HOME` to your Ghidra folder, and `JAVA_HOME` to a JDK. Put copies of the binaries in `decompile/bin`. The decompiled output is not included in this repository. Running the pipeline on your own copy of the game regenerates it.

More detail:
- [`docs/DECOMPILE_NOTES.md`](docs/DECOMPILE_NOTES.md): coverage per binary and the problems solved
- [`docs/ENGINE_NOTES.md`](docs/ENGINE_NOTES.md): the build log, milestone by milestone, with what was checked at each step

---

## License

The engine source, tests and tools in this repository are licensed under the **GNU General Public License v3.0** (see [`LICENSE`](LICENSE)). You may use, study, change and share them, as long as any distributed changes are also released under GPL-3.0 with their source.

The license covers only the code in this repository, not the original game or its files.

## Legal

This is an independent, non-commercial preservation project. It is not affiliated with or endorsed by The Learning Company or any current rights holder. "The ClueFinders" is a trademark of its respective owner.

No original game code, data, art, audio or video is distributed here. The engine is new code that reads the original files, which you must supply from a copy you own.
