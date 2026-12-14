# ClueFinders 3rd Grade decompile

Work copies of the game's code files (and the 3rd Grade pre-assessment's `PreAssess.exe` and `cf3rd.pls`) are in `bin`. The original game folders were not changed.

## Results

| File | What it is | Functions decompiled | Code section accounted for |
|---|---|---|---|
| `3rdadv32.exe` | the game (32-bit, Borland C++ 1996) | 6,060, 0 failed, 0 warnings | 100%: 92.39% functions, 6.65% data, 0.96% padding |
| `Smackw32.dll` | RAD Smacker video player library | 727, 0 failed, 0 warnings | 100% of `.text` and `_UNSTEXT` |
| `Font.dll` | 16-bit Borland C++ 1995 helper DLL | 67 + 12 import stubs, 0 failed | 100%: 99.8% functions, 12 bytes padding |
| `LAUNCH32.DLL` | 32-bit launcher (from `INSTALL`) | 145, 0 failed, 0 warnings | 100%: 80.4% functions, 71 bytes data, the rest zero padding |
| `LAUNCH16.DLL` | 16-bit launcher | 114, 0 failed, 0 warnings | 100%: 98.7% / 99.9% functions (2 segments), 2 bytes data, padding |
| `Wlbrw32.dll` | 32-bit web-link helper (opens the publisher's site) | 217, 0 failed, 0 warnings | 100%: 88.2% functions, 388 bytes switch tables, padding |
| `WLBRW16.DLL` | 16-bit web-link helper | 95, 0 failed, 0 warnings | 100%: 95.5% functions; the rest is a `printf` switch table, registry/browser strings, padding |
| `Smackw16.dll` | 16-bit Smacker player | 82, 0 failed, 0 warnings | 100%: 97.3% functions, 26 bytes data, padding |
| `Smacke16.dll` | 16-bit Smacker thunk layer (16→32-bit, DPMI) | 1,284, 0 failed, 0 warnings | 100%: 96.8% functions; the rest is an entry-offset table, the `INT 21h` dispatch tables, padding |
| `PreAssess.exe` | 3rd Grade pre-assessment program (`INSTALL\Pls\Preasses`, Borland C++ 1996, same "OM" class library as the game). Reads `PLSDescriptor.txt` and the two `.rsc` files | 4,624, 0 failed, 0 warnings | 100%: 92.92% functions; the rest is Borland records, switch tables, type records, padding |
| `cf3rd.pls` | 3rd Grade pre-assessment plugin (`INSTALL\Pls\Plugin`, MSVC). Exports `PLSPlug`; reads and writes the player file `3rdadv.dat` (`c:\tlcdev\plugs\cf3\playerdb.cpp`) | 659, 0 failed, 0 warnings | 100%: 107,368 bytes functions; 1,684 bytes switch tables; 70 bytes alignment fillers; 64 KB stale linker leftover (see below); `CC`/`00` padding |

The installers, WinG, AOL, Acrobat, DirectX and registration programs on the disc are not part of the game and were not decompiled.

**MSVC notes (`cf3rd.pls`).**
- `scripts\FixFillers.java` (now in the pipeline) fixes the C runtime's `memcpy`/`memmove`. They pad before each aligned jump table with `LEA ECX,[ECX]` / `MOV EDI,EDI`, and Ghidra had made 23 fake functions from those fillers, which stole the real functions' case blocks and caused 4 "bad instruction" decompiles. The script:
  - removes a function that starts with such a filler, if nothing references it and nothing falls into it;
  - labels the filler bytes `align_*`;
  - regrows the real function bodies.
- `10025501`–`100354ff` (64 KB) is labelled `stale_link_leftover_10025501`. It looks like code, but none of the DLL's 2,838 relocations fall in it, nothing references it, and its calls and absolute addresses point outside the DLL. `scripts\RefsInto.java <start> <end>` and `scripts\Disasm.java <start> <end>` were used to check this.

**`PreAssess.exe` notes.**
- 9 "functions" with bad instructions were Borland type records: each is followed by its type name, such as `"OMListElement<OMWindow>"` or `"Bad_typeid"`. They were removed with `DropToData.java` and labelled as data.
- Names were copied from the game by the same function matching as the 4th Grade names (`tools\MatchNames.java`).
  - Files: `output\match\preassess.tsv`, `cf3-named.tsv`, `preassess-matches.tsv`, `preassess-apply.tsv`.
  - 1,549 functions matched: 791 exact, 230 loose, 528 by calls.
  - 1,400 names were applied. Of the matched names that belong to a class, 94% (748 of 796) name a class whose type name is in `PreAssess.exe` itself. Where it isn't, only a comment was added (48).
  - Unnamed `FUN_` functions went from 4,338 to 2,938. Each renamed function has a plate comment "Name from the game 3rdadv32.exe (… match); was …". `ApplyNames.java` takes that source text as its 2nd argument, with `_` for spaces.

"Accounted for" means every byte of the code section is inside a function, is identified data, or is padding. No byte is left unknown (the `*.gaps.txt` files are empty).

The "data" inside the game's code section is Borland C++ class-type records, exception tables and switch tables. These are labelled `bcc_rtti_*`, `bcc_ehtab_*`, `switchTable_*` and `const_*`.

## Output (`output\`)

- `3rdadv32.exe.c`: the whole game as C. Each DLL has the same set of files in its own subfolder.
- `*.functions.txt`: every function and its address.
- `*.strings.txt`: the text found in the file. Search it for an asset name (`.grp`, `.smk`, `.mps`) to find the code that uses it.
- `*.audit.tsv`: how each function recovered after Ghidra's first pass was checked.
- `pass1\`: the first, plain Ghidra pass, kept for comparison.

## Names added to the game's code

These are hints worked out from the program itself; the original names are not in the file.

| Prefix | Count | Where it comes from |
|---|---|---|
| `Class::vfN` | 1,521 | virtual method N of a class. Borland left 594 class records, and 321 vtables point back to theirs. `_sharedN` means N classes use the same function |
| `Class::ctor_or_dtor` | 115 | stores exactly one class's vtable into an object. Functions that build several classes get a "Builds objects of:" comment instead |
| `script_<Name>` | 386 | a script engine handler, named from its registration call. See `output\script_handlers.txt` |
| `wrap_<Api>` | 82 | a small function around one Windows API call |
| `uses_<text>` | 267 at first | uses that text string, so treat the name as a hint. Many have since been replaced by 4th Grade names |
| names from 4th Grade | 1,454 renamed, 90 noted | the matching function in the 4th Grade build, which uses the same engine and compiler and has every function named. See below |

### Names copied from 4th Grade

`scripts\Fingerprint.java` hashes every function in both builds (`output\match\cf3.tsv`, `cf4.tsv`). The hashes normalise the instructions: addresses are masked, jumps become offsets inside the function, and the loose hash also masks numbers. `tools\MatchNames.java` then pairs functions in four ways:

- **exact:** the exact hash is unique in both builds (796 pairs).
- **loose:** the loose hash is unique in both, for functions of 8+ instructions (250).
- **calls, identical code:** the n-th call of identical twins is paired (458).
- **calls, aligned:** call lists of non-identical twins are aligned on already matched callees, and a lone unmatched call between the same anchors is paired (55).

A callee is only paired if every vote agrees. As a check, classes were worked out independently in each build. Of the 189 pairs where both sides have a class, 183 agree. The other 6 are base-class constructors and functions shared by several classes, so I found no outright mismatches.

`scripts\ApplyNames.java` gives `FUN_`/`uses_` functions the 4th Grade name. A `Class::vfN` or `ctor_or_dtor` function gets it when the class agrees. Everything else (`script_`, `wrap_`) keeps its name and gets a "4th Grade name:" comment. Each changed function's comment says where its name came from and what it was before.

The matches are in `output\match\matches.tsv` and what was applied is in `apply.tsv` and `apply2.tsv`. The project from before this step is in `project-before-cf4names`. Result: 3,529 of 5,768 functions (61%) now have a real name, up from about 45%.

### Every function named (`scripts\NameAuto.java`)

After the steps above, 5,643 functions in six files still had only an address name (`FUN_…`). `NameAuto.java` gave each of them a name built from evidence in the code. Before that, `NameClasses.java` also ran on `PreAssess.exe`: 314 classes, 698 virtual methods, 68 constructors/destructors. Now **no `FUN_` name is left in any of the 11 files (14,904 functions).**

**These are not the developers' names.** They describe what each function does or touches. Each renamed function has a plate comment `Auto name (<tier>): <evidence>`, and `output\<file>\auto_names.tsv` lists every rename. For the game it is `output\3rdadv32.exe.auto_names.tsv`, next to its other output files (old name, new name, tier, evidence). A function takes the first tier that fits:

| Tier | Names | Evidence |
|---|---|---|
| shape | `do_nothing`, `return_0`, `get_field_0x14`, `set_field_0x8`, `jmp_<f>` | the whole body is that one operation |
| api | `wrap_<Api>`, `api_<A>_<B>` | small function around one import, or it only calls imports |
| string | `str_<text>` | the longest text string it uses |
| global | `uses_<global>` | a named global it uses (e.g. a `vtable_*`) |
| call | `call_<f>`, `uses_<f>`, `part_of_<f>`, `helper_<a>_<b>`, `callback_of_<f>`, `entry_of_<table>` | repeated passes over the call graph until nothing changes: its only call; its most specific named callee; its only caller; the two most specific of several callers; the function that takes its address; the table holding it. A callee with more than 40 callers (`operator_delete`, Borland's exception-frame setup) is used only when nothing else fits, and the comment says so |
| rest | `leaf_copy_loop`, `leaf_read_globals_write_fields`, `calls_unnamed_…`, `unreferenced_…` | nothing above fits, so the name describes the body: block copy/fill, float math, loops, globals and pointer fields read or written. `unreferenced_` means no reference to it exists in the program, so it is reached through a computed address or is dead code |

| File | Named here | shape+api+string+global | call | rest (of which unreferenced) |
|---|---|---|---|---|
| `3rdadv32.exe` | 2,239 | 228 | 1,785 | 226 (219) |
| `PreAssess.exe` | 2,172 | 210 | 1,741 | 221 (210) |
| `Smackw32.dll` | 617 | 28 | 97 | 492 (233, 227 in `_UNSTEXT`) |
| `cf3rd.pls` | 418 | 138 | 235 | 45 (25) |
| `Wlbrw32.dll` | 115 | 26 | 74 | 15 |
| `LAUNCH32.DLL` | 82 | 29 | 42 | 11 |

- `Smackw32.dll` has the most `rest` names. Its blitters and decoder pieces are mostly called from each other and through computed addresses, so the call graph gives little to go on.
- The project before this step is in `project-before-autonames`. `scripts\RefsTo.java <regex>` lists what references matching functions; it was used to check the `rest` cases.

### Rebuild for modern systems (`engine\`)

A new portable C11 engine runs the original disc data with a native Windows build (`engine\build\cf3.exe`) and a headless test build. It follows the 4th Grade engine's design. So far a new player can go from the opening movies through sign-in and the level picker to the hub. See `engine\README.md` for building, status and the roadmap.

### Calling conventions and class structures (game and `PreAssess.exe`)

**Calling conventions (`scripts\FixConv.java`).**
- Ghidra's Borland setup defaults to `__fastcall` (EAX, EDX, ECX, then stack), but Borland C++ normally passes everything on the stack. In the decompiled C this showed up as three phantom parameters, `this` appearing as `param_4`, and thousands of `extraout_ECX`/`in_EDX` artefacts.
- The decompiler can't settle this, because a `__fastcall` callee makes registers look "passed through". So the script walks each function's machine code and checks whether EAX/EDX/ECX are read before being written. A call counts as clobbering them; `PUSH reg` and `XOR reg,reg` don't count as reads.
- Functions that never read them become `__cdecl`, or `__stdcall` if they pop their arguments:

| | `__fastcall` before | Switched | Kept |
|---|---|---|---|
| Game | 2,388 | 2,211 | 177 |
| `PreAssess.exe` | 1,489 | 1,442 | 47 |

- The functions that keep `__fastcall` (with `trim`) keep only the registers they read. For example, `__InitExceptBlock(0x500680)` now takes one argument instead of four. `scripts\CallConv.java` reports the conventions in use.

**Class structures (`scripts\RecoverStructs.java`).**
- Each Borland class record gives the class size and, through the word at +0x10, its base classes: (base record, offset) pairs. 326 of the game's 594 classes have a base.
- Every method of each class is decompiled, and Ghidra's `FillOutStructureHelper` collects how `this` is used. Accesses that fall inside a base class move down into that base.
- Each class becomes a structure in the `/classes` category: its bases embedded as `super_<Base>`, then its own fields `field_0x<offset>`, typed by majority as int/short/byte/float/pointer. Root classes that own a vtable get a `vtable` field pointing to a `<Class>_vtbl` structure, with one typed slot per virtual function.
- Every method's first parameter becomes `<Class> *this`.
- `output\structs.txt` and `output\PreAssess.exe\structs.txt` list every layout.

| | Methods with a typed `this` | Fields | Classes with fields | Vtable structures (slots) |
|---|---|---|---|---|
| Game | 1,916 of 2,208 | 1,875 | 265 | 18 (139) |
| `PreAssess.exe` | 1,272 of 1,514 | 1,164 | 121 | 17 (130) |

**Pointer field types (`scripts\TypeFields.java`).** A pointer field becomes `X *` when its value is passed as `this` to methods of class X at least twice, and every voted class is X or derives from X. This is deliberately strict, which gives 12 fields in the game and 14 in `PreAssess.exe`, for example `MovieAction.field_0x10` → `RSmackerMovie *`. The votes are in `fieldtypes.txt`.

**Effect on the game's C** (`3rdadv32.exe.c`, before → after these three steps):

| Measure | Before | After |
|---|---|---|
| `extraout_*` register artefacts | 9,370 | 841 |
| `param_N` names | 65,480 | 34,889 |
| `undefined*` types | 38,320 | 22,186 |
| raw `*(type *)(p + 0x..)` accesses | 15,218 | 8,992 |
| `this->field` accesses | 0 | 12,134 |
| lines | 209,465 | 192,239 |

**Field names (`scripts\NameFields.java`).** A field is named only where the code gives evidence. The strongest rule wins, ties go to the majority, and each field's comment records its evidence. `fieldnames.txt` lists every named field.

| Rule | Evidence | Example |
|---|---|---|
| accessor | a real-named `Get/Is/Set<X>` method touches only that field | `OMTrinket::IsStamped` → `stamped` |
| apiArg | the value is passed to a Windows API parameter | `DestroyCursor(hCursor)` → `hCursor` |
| apiRet | the field is assigned an API result | `LoadResource()` → `hglobal` |
| apiArgRef | its address is passed to an API pointer parameter | `PtInRect(lprc, …)` → `rect` |
| type | it points to a recovered class | `RSmackerMovie *` → `smackerMovie` |
| embedded | its address is `this` for a helper | `rect_Set(&…)` → `rect`, `OMList_Clear(&…)` → `list` |

Results: the game has 76 named fields (accessor 4, apiArg 31, apiArgRef 2, apiRet 3, type 12, embedded 24), and `PreAssess.exe` has 74. In the game's C, about 1,000 of the roughly 8,500 accesses to a class's own fields now use a name; the other 7,471 are still `field_0x…`. Script commands pass arguments by position, so the `.mps` scripts give no field names.

**Still to do:**
- Most field names are still offsets (`field_0x24`).
- Most pointer fields are `void *`, so virtual calls through them still show as `(**(code **)(*p + 0x13c))()`.
- Functions outside class namespaces still use raw offsets.

The project from before these steps is in `project-before-structs`.

There are also `typeinfo_*`, `vtable_*` and `registerScriptName_*` labels, plus "Source file:" comments for 16 embedded source names such as `animact.cpp` (see `output\source_files.txt`). `output\classes.txt` lists every class with its size, type record and vtable.

## Game assets (`..\_extracted`, `..\_images`)

- `scripts\grp-extract.ps1` unpacks every `.grp` file (12,416 resources, including nested groups) into `_extracted\<grp>\<TYPE>\<id>.<ext>`. `index.csv` lists them all.
  - `WAVE`: 3,829 sounds, all valid `.wav` files (22 kHz, 8-bit, mono).
  - `ASEQ`: 4,910 animations. `RRGB`: 77 palettes. `LIPS`/`LIP3`: lip-sync data. `MPS`: compiled scripts (the source text is in `95instal\Scripts`). `M?DS`, `K?DS` and `ScIx` are text.
- `tools\AseqExport.java` turns every animation into PNG cels with transparency: 4,910 animations, 24,475 cels, 0 failures. Output goes to `_images\<group>\<id>\celNNN.png`, where a nested group is written `WS513.14550`. Each animation also gets a `sequence.txt` (palette, header, every step). `report.csv` lists one row per animation, and `index.js` holds the data the animation viewer needs.
  - The format is the same "trinkets" engine ASEQ as in 4th Grade (see `cf4\decomp\notes\ASEQ_FORMAT.md`): sequences with registration points, steps (x, y, cel, extra), and commands -1 end, -2 loop, -4 pause, -101 sound. Every 3rd Grade animation has exactly one sequence and no sound cues.
  - The palette is the one in the same group or a nested group, then the paired `...P` group, then `CD\RRGB\20802`. Only 54 shared `Toolkit`/`Help`/`CD` animations use that default.
  - Rerun: `java -Djava.awt.headless=true tools\AseqExport.java <_extracted> <_images> <_extracted\CD\RRGB\20802.rrgb> _extracted/` with a JDK.
  - `tools\AseqConvert.java` is the earlier converter (`frame_NN.png` layout). The viewer doesn't use it.
- Three more files hold the same resource types inside 16-bit NE resource DLLs. `tools\NeRes.java <file> [outDir]` lists or extracts them; the NAMETABLE resource maps each numeric type to its name. They are extracted to `_extracted\<name>\<TYPE>\` and listed in `_extracted\rsc-index.csv`:
  - `CURSORS` from `Assets\CURSORS.RSC`: the game's 18 cursors (ASEQ + RRGB).
  - `PLS_THREE` from `INSTALL\Pls\Preasses\Prsc\THREE.RSC`: the 3rd Grade pre-assessment art. That is 187 animations (backgrounds, LapTrap, the planes, the race car), 187 palettes and 2 sounds.
  - `PLS_ATHREE` from `athree.rsc`: its 65 sounds and 47 spoken lines (TEXT, trimmed of padding).
  - `INSTALL\Pls\Preasses\PLSDescriptor.txt` says which ids are used for what. Its `WaveDLL AThree.rsc` line is why `PLS_THREE` sound cues are looked up in `PLS_ATHREE` (49 cues, all found).
  - With these, `AseqExport` gives 5,115 animations and 24,842 cels, with 0 failures.

## Animation viewer (`..\animation-viewer.html`)

One viewer for both games. Use the 3rd Grade / 4th Grade switch, or press `G`. It is based on the 4th Grade `aseq-viewer.html` and reads each game's `index.js`, so it covers 3rd Grade (5,115 animations, including the cursors and the pre-assessment, whose sound cues play) and 4th Grade (3,198 animations, with sound cues). Features: search by group or id, play/pause, stepping, fps, zoom (including fit), background choice, a steps table, a cel strip, "Save frame", and links like `#cf3/ws101/2820/0` or `#cf4/AUTORUN/31001/0`. Keys: Space play/pause, ←/→ step, ↑/↓ previous/next animation.

Start it with `..\Start-AnimationViewer.ps1`. That serves the Desktop folder on `http://127.0.0.1:8770` (only reachable from this PC) and opens the viewer. Opening the HTML file directly also works in browsers that allow `file://` scripts.

## Movies (`..\movie-viewer.html`, `..\smacker.js`)

The 41 cutscenes in `Movies\` are Smacker 2 files: 12,061 frames in all, 640×480 at 8 fps, each with one compressed 22,050 Hz 8-bit mono sound track. They are not converted. The movie player decodes the original `.smk` files in the browser and plays them with sound, timed by the sound.
- Features: a list grouped by chapter, play/pause, a seek bar, frame stepping, fit/1×/2× size, "Save frame" (PNG) and "Save sound (WAV)". Links look like `movie-viewer.html#MV105A`. Keys: Space play/pause, ←/→ frame, ↑/↓ previous/next movie.
- It needs the local server, so open it from the link in the animation viewer. Opened as a file, use "Open .smk…" to load a movie from disk.
- `smacker.js` was written for this project.
  - Video: Huffman trees with the 3-entry cache, then mono/full/skip/fill 4×4 blocks, plus palette deltas.
  - Sound: per-chunk Huffman trees with DPCM.
  - Seeking backward resumes from a snapshot kept every 48 frames. The worst seek measured was 113 ms.
- **Checked against the game's own decoder.** `tools\SmackRef.ps1` runs in 32-bit PowerShell (`C:\Windows\SysWOW64\WindowsPowerShell\v1.0\powershell.exe`). It calls `bin\Smackw32.dll` (`_SmackOpen@12`, `_SmackToBuffer@28`, `_SmackDoFrame@4`, `_SmackNextFrame@4`) and writes a CRC-32 of every frame's pixels and palette to `output\smkref\<movie>.ref.txt`. The palette is at offset 108 of the Smack struct.
  - Result: all 12,061 frames match, and so did 1,230 random-order seeks.
  - Each sound track decodes to exactly the movie's length, and no audio chunk is read past its end.
- The installer's `INSTALL\Data\about.smk` (the "A.D.A.P.T. Learning Technology" explainer) is in the list under "Installer".
  - It has 871 frames, all matching the DLL, and 16-bit sound, which tests the decoder's 16-bit audio path.
  - `INSTALL\Data\adapt.smk` is byte-identical to `Movies\ADAPT.SMK`.
- Not covered: `INSTALL\Demos\RR` (a Reader Rabbit demo), and `INSTALL\Demos\CF` (a promotional demo made with Macromedia Director 6.5; its content is compressed Director data).

## Notes

- The original names aren't in the files, so names are generated (`FUN_00401000`, `DAT_...`).
- Most of the game's logic is in the plain-text `.MPS` scripts in `95instal\Scripts`. The exe is the engine that runs them.
- Browse the project: run `_tools\ghidra_12.2_PUBLIC\ghidraRun.bat` and open `project\CF3.gpr`.
- 16-bit code needs its own rules, which the scripts apply when the program uses 16-bit pointers:
  - Borland far prologues (`8C D0 90 45 55 8B EC`, `1E 58 90 45 …`, `45 55 8B EC`).
  - `jmp cs:[bx+T]` and `mov bx,cs:[bx+T] / jmp bx` jump tables, written as decompiler overrides.
  - Increasing near-offset tables are treated as entry points.
  - A table read is not taken as a code pointer.
  - "Conflicting data" and "flow into non-existing memory" (unrelocated far calls) aren't treated as junk.
  - `CLI`/`STI` are allowed.

  `scripts\MakeData.java addr@len@byte|word@label` defines a table by hand; it was used for Smacke16's two `INT 21h` maps.
- Rerun everything: `scripts\full-pipeline.ps1 <file in bin>`. The game exe was done step by step: `Recover2`, then `Recover3`, `Recover4`, `Audit remove`, `Recover3`, `Realign`, `DropToData`, `Finish`.
- `scripts\ghidra-headless.ps1` keeps Ghidra's settings in `_tools`, because AppData is sandboxed in the Claude app.
