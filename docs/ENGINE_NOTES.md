# CF3 engine: a portable rebuild of ClueFinders 3rd Grade

This is a new C11 engine that plays the original game data from the disc on modern systems:

- the compiled scripts in `Assets\Scripts.grp`
- the art, palettes, sounds and lip-sync data in the `Assets\*.grp` resource groups
- the Smacker movies in `Movies\`

It doesn't reuse any code from `3rdadv32.exe`. The engine's behaviour is reimplemented from the decompilation in `..\output` (`3rdadv32.exe.c`, with the names, classes and structures recovered there). The design follows the 4th Grade engine: all system access goes through one small platform layer, and a headless build checks behaviour against saved frames.

## Building (in WSL Ubuntu)

```
cd engine
make all          # build/cf3-headless and build/cf3.exe
```

- **Headless test build:** compiled with `gcc`.
- **Windows build:** compiled with `x86_64-w64-mingw32-gcc`, from the apt package `gcc-mingw-w64-x86-64`. `build\cf3.exe` is a static 64-bit Windows program that only needs system DLLs (gdi32, user32, winmm), so it runs on Windows 7 to 11 without installing anything.

## Running

```
build\cf3.exe --data C:\Games\ClueFinders3
build/cf3-headless --data /path/to/ClueFinders3 --save out/save --out out --input tests/x.txt --until 5000
```

- `--data` is the disc root, the folder that holds `Assets\` and `95instal\Fonts\`. Without it the engine searches upward from the current folder.
- `--save <folder>` is where the player file `3rdadv.dat` goes (default: the current folder). It uses the original's format, so saves move between the two.
- `--script <name>` starts at another script. The default is `WS401.mps`, as in the original: the opening movies, then the sign-in screen.
- `--player <name>` signs that player in from the save file before the script starts, so a worksheet (which reads the player's level) can be started directly.
- `--report` prints, on exit, everything the scripts asked for that isn't implemented yet.
- `--view [--grp Signin.grp] [--aseq 700] [--seq 0]` plays one animation (the milestone 1 viewer). `--mpstest` loads every script; `--disasm <name>` lists a script's instructions; `--smktest <movie.smk> <ref.txt>` checks the movie decoder against a reference file.
- The Windows window is resizable and keeps the 4:3 frame. Closing it quits.
- **Headless input files:** one event per line: `<ms> move|down|up|click x y`, `<ms> key <virtual-key code>` (13 = Enter, 8 = Backspace, 27 = Esc), `<ms> type <text>`, `<ms> shot <name>` or `<ms> quit`.
- **Headless options:** `--every <ms>` also saves frames at a regular interval.

## Layout

| File | What it does |
|---|---|
| `src/platform.h` | The only interface to the system: clock, input events, 8-bit frame + palette, audio callback |
| `src/plat_headless.c` | Test platform: virtual clock, scripted input, frames saved as PNG |
| `src/plat_win32.c` | Windows: scaled window (StretchDIBits of the 8-bit frame), mouse and keys, waveOut audio thread |
| `src/grp.c` | RGrp archives, including nested groups, and `CURSORS.RSC` (a 16-bit Windows DLL whose resources are named by its name table: 0xFF01 = ASEQ, 0xFF02 = RRGB). The most recently opened file is searched first. |
| `src/aseq.c` | ASEQ animations (sequences, steps, registration points, RLE cels) and RRGB palettes |
| `src/png.c` | 8-bit PNG writer for test frames |
| `src/mps.c` | Compiled-script loader, symbol table, value rules, expression evaluator and interpreter. It is a port of `mps_Interpret`, `sym_*` and `expr_*` in `3rdadv32.exe.c`. Scripts are found by name through the `ScIx` index in `Scripts.grp`. |
| `src/obj.c` | Object core: the 74 class names the game registers, reference counts, the event queue (handlers run after input, as `anim_FireScriptEvent` posts them), the display list (sorted by `zOrder`, then creation order), mouse capture and hit-testing, key names as `RKbdInp` reports them (`Backspace`, `Enter`, `PageUp`, `Ctrl-R`, ...), the cursor, and bare commands (`UseResourceGroupFile`, `LoadResourceGroup`, `ShutDown`, ...). A class with no implementation yet still creates an object and is counted for `--report`. |
| `src/cls_ui.c` | UI classes: RPButton, RText, RSelList (a field-for-field port of its methods), RKbdInp, RAlarm, SndPlyr, RBackgroundSound, RSound, PData, RWorldPort, RPreData, and DlgBox (shows a dialog; RESULT is the button pressed). |
| `src/dialog.c` | In-game dialogs (`OMTrinketDialog`): the DIALOG templates and message bitmaps are read from the disc's own `95instal\3rdadv32.exe`, laid out as Windows would (MS Sans Serif 8 dialog units), centred, and drawn as grey 3D boxes with Arial button captions (the system's `Fonts\arial.ttf`). While one is up the game stands still: sounds pause, the script waits, other objects get no input or ticks, events wait. A button's & letter presses it. Used by DlgBox, ShutDown / Ctrl-Q (quit?), the LapTrap's quit and sign-in questions, and skipping a movie. |
| `src/action.c` | The action protocol (start, finish, halt = skip to the end state, can-interrupt) and action queues, ported from `Action`, `ActionQueue` and `CompositeAction`: one action after another, Esc halts the whole queue, and an interrupt that skips a `StartNIBAction` stops there. |
| `src/cls_action.c` | RScene (picture, palette, cursor, its action queue, `queueFinished`, Esc and Ctrl-Q) and the actions: MovieAction, StartNIBAction, EndNIBAction, ActionQueue, CompositeAction, DelayAction, SoundAction and the resource-loading actions. A movie with `warnOnInterrupt` asks before it is skipped. Action classes not written yet finish at once, so queues keep moving. |
| `src/cls_scene.c` | Scenes the exe builds itself: LevelScene (the difficulty picker; also the LapTrap's level page). |
| `src/mg.h`, `src/mg.c` | Building blocks for the scenes the exe builds itself (the mini-games): sprites with click callbacks or custom drawing, an action that calls back into C, a no-interrupt wrapper, and helpers that make queues, composites, speeches, character animations and movies from the standard classes. Objects are passed to those classes as `#<id>`, which `obj_by_name` understands. |
| `src/cls_mma1.c` | MMA1Scene, the Rings of Fire (lava bridges, `MMA1-1.mps`..`MMA1-5.mps`): the Stone Guy's equation, the number table, berry throws, the bridge, saving per level. |
| `src/cls_mma2.c` | MMA2Scene, the Oomla's beetle wall (`MMA2-1.mps`..`MMA2-5.mps`): the wall (shape, M2DS path file, random fill, cascade), the beetles and their moves, flowers, stairs, saving per level. |
| `src/cls_mma3.c` | MMA3Scene, the Zep's word bridge (`MMA3-1.mps`..`MMA3-5.mps`): the M3DS word file, the bridge's slots and the matching rule, the tray, the Zep (eyes, spitting), dragging tiles and the scepter, the tool's charges, sealing, the crossing, saving per level. |
| `src/cls_ky1.c`, `src/cls_ky2.c`, `src/cls_ky3.c` | KY1Scene (the statue riddle: K1DS, seven parts tapped in order, the prize), KY2Scene (the five stones pushed in the K2DS order, the pool drained), KY3Scene (the two keys dropped on the door, MVKY3x, the joined key dragged to the lock, MV501a, on to WS501); the treasures, the reminders, the toolkit taking them, the movies and the saved state. |
| `src/cls_ending.c` | EndingScene (`Ending.mps`): "The End", the Quit Game and Play Again buttons, the closing tune. |
| `src/animplay.h`, `src/cls_anim.c` | The animation player every animated object shares. It steps through the sequence at its fps and handles loops, settle points, `-101` sound steps and `addFrameSound`. Classes: RAnimation, RAmbientAnim (loops, or replays every N seconds), RCHotSpot, AnimAction, PlayAnimAction, Show/HideAnimAction and Show/HideHotSpotAction. |
| `src/cls_char.c` | RCharacter: a pose made of set, body, head and arms layers. Animations replace the pose while they play (`setAnim`, `hideSettled`, `animateSettled`). Speech moves the head by the `LIPS` data and the arms by `LIP3`. Also CharacterAction (fidget or animation), SpeechAction, SettledPoseAction, SetHidePoseAction and FidgetManager. |
| `src/cls_tool.c` | Treasures and the backpack toolkit: the treasure pile (`dropTreasure`, TreasureAction) you drag onto the toolkit character, the character's light while you carry it, `toolTaken` and `treasuresShowing`, and the toolkit window from Toolkit.grp (background, four pouch tabs, the tools with their counts, the close spot and closing animation). Tool counts are the player record's (+0x3C), kept unless in practice mode. |
| `src/cls_laptrap.c` | The LapTrap and the maps: the menu (11 buttons; quit, music on/off, map, level picker, sign-in, return; a click off it also returns), the pages Progress Report, ClueFinders Club, Credits and Settings Information, the LapTrap map of all 37 places (which ones can be picked, the ring on the current one, the go-back button, the sounds for places not open yet), and PracticeMap (`Map.mps`: the level picker first, then the practice places). Picking a place fires `goToMapScene`; `mapScene` is its script. |
| `src/cls_puzzle.c` | Worksheets: RPuzzle (the puzzle set per level, a shuffled deck per scene, drop and solve rules, the right/wrong streaks that raise or lower the subject's level), RAnswer (a picture with text you drag), RContainer (a slot), RPuzzleText and RPuzzleGraphic, and the Hide*Action classes. |
| `src/smk.c` | Smacker movie decoder (SMK2/SMK4 video, palette, packed audio), ported from `..\..\smacker.js`. |
| `src/world.c` | The player file `3rdadv.dat` and world memory (`playerdb.cpp` / `worldmem.cpp`): record layout, new players starting at `Hub.mps`, deleted slots, saving the scene to resume. |
| `src/ttf.c` | TrueType fonts from `95instal\Fonts` (cmap, glyf with composites, hmtx). Drawn like the original's GDI text on an 8-bit screen: the em is `size` pixels, and glyphs are one solid colour without smoothing. |
| `src/snd.c` | Sound mixer: WAVE resources (RIFF, 8/16-bit, any rate), looping, 16 channels, 22050 Hz stereo out. |
| `tests/all_scripts.sh` | Runs every script for 400 ms headless. Writes `out/all_issues.txt` and `out/all_usage.txt` (what the scripts ask of objects, summed). |
| `tests/smk_all.sh` | Decodes every movie that has a reference from the game's own Smackw32.dll (`..\output\smkref`, made by `..\tools\SmackRef.ps1`) and compares every frame's pixels and palette. |
| `tests/class_usage.sh` | Disassembles all scripts into `out/disasm/` and counts, per class, every property and method the scripts use anywhere (`out/class_usage.txt`). `tests/assigned.sh` counts how often each class is created. |
| `src/main.c` | The game loop: input, then object timers and events, then the script, then drawing. It follows relays to the next script. |

## Status

**Milestone 1 (2026-12-12), working:**
- The engine opens the disc's resource groups and draws the sign-in screen (ASEQ 700, palette RRGB 700) exactly as the game shows it. In the headless build this is `out/signin_bg.png`.
- The Windows build opens a window showing it.

**Milestone 2 (2026-12-12), working:** the script interpreter.
- All 82 compiled scripts load and parse to their exact last byte (`--mpstest`). The index also lists `WS107P` and `WS219P`, which aren't on the disc.
- The interpreter covers every opcode the original handles:
  - `call`/`procedure` with arguments, and `for` loops (with the original's 16-bit counter)
  - `if`/`else`, `say` (to `debug.txt`), `assign`/object creation, `drop` and its keywords, and bare commands
  - `wait`, `idle`, `schedule`, `pause`, `suspend`/`resume`, `debug`, `set` (properties and event handlers), `get`, `yield`, `play` (including synchronous `}`), `relay` and `quit`
  - It also follows the original's value rules: unset variables read as their own name, `a.b.c` indexing, `a|b|c` substrings, and the expression templates with all operators (`+ - * / \ % ^ = # < > @ ~ $`).
- `SignIn.mps` runs from start to end and then waits for events, as in the original.
- `tests/all_scripts.sh`: 80 of 82 scripts run their start-up code cleanly. The other two (`WS517`, `WS517P`) loop only because the placeholder objects answer `0` for the player's level; with level 0 the original would loop as well.
- Not yet: `$` evaluates only a variable name, not a full expression (that needs the source compiler); `drop [`/`{`/`trinkets`.

**Milestone 3 (2026-12-12), working:** the sign-in screen is playable.
- The screen matches the original: background, the six lines of text in the Jackie font, the name list in Dado, the arrow buttons, Exit / New Player / Start Game / Practice Mode, and the game's own cursors (the hand over buttons).
- Buttons work as in the original: pressed and disabled looks, a "pressed" sound, and "hit" on release. Start Game and Practice Mode stay disabled until a name is chosen.
- The background music (WAVE 1908), the LapTrap voice lines and the scribble/erase sounds play.
- Typing a name (capitalised as the original does), Backspace, Up/Down/PageUp/PageDown, double-clicking a name and Enter all work.
- A new player is written to `3rdadv.dat` in the original's format and goes on to `level.mps`. A returning player goes on to the scene saved in their record.
- Exit Game quits.
- Checked headless (`out/signin1.png`, `out/signin2.png`). The Windows build runs it in a window.
- Not yet: the pre-assessment file's level format (`RPreData areaLevel`).

**Milestone 4 (2026-12-13), working:** movies, action queues and the level picker. A new player can go from the opening movie to the hub.
- **Movies:** the decoder matches Smackw32.dll exactly on all 41 movies that have a reference: every frame's pixels and palette (`tests/smk_all.sh`). Movies play with their sound; the picture follows the sound's position. Other sounds pause meanwhile. The cursor is the original's (1937).
- **Skipping:** a click on a movie stops it, and Esc interrupts the scene's queue, as in the original. With `restoreScene 0` the last frame stays on screen until the next scene starts.
- **Start-up:** `WS401.mps` plays the company logo, the intro (MV401A) and the title card (MV403A), then goes to the sign-in screen. This is now the default start.
- **LevelScene:** the difficulty picker, five areas with levels 1, 2, 3 and Challenge. It has the original's layout, Done button and voice line, a click sound, and a reminder after 30 idle seconds. The choices are saved to the player's `puzzleLevel` (or `practiceLevel` in practice mode) when the scene closes. A new player then sees the long intro movie (`ws405.mps`, MV405A) and arrives at `Hub.mps`.
- Checked headless: frames of each movie, the skip input, the level picker before and after clicks, and the saved levels (Math 1, Logic 2, Language Arts 3, Science 1, Geography Challenge). `tests/all_scripts.sh` is unchanged at 80 of 82. The Windows build starts, but the movies haven't been watched there by eye yet.
- Not yet: these action classes finish at once: SpeechAction, CharacterAction, AnimAction, ShowHotSpotAction and the rest.

**Milestone 5 (2026-12-13), working:** the Hub.
- **Characters:** Joni, Santiago and LapTrap are drawn in layers by z-order. They walk in from the scene the player came from, speak with lip sync (the head turns and the arms gesture by the `LIPS`/`LIP3` data), and walk out through the exits. Fidgets come from FidgetManager, and LapTrap's light animates while settled.
- **Scenery and clicks:** ambient animations (Goo Falls, Rings of Fire, the Lost City door) and the titles are drawn, with the original's z-order. Clicks work on characters, the radio and backpack hot spots, and the exits. As in the original, a click while the scene's queue runs interrupts the queue first, unless a no-interrupt block forbids it.
- **Help radio:** clicking the radio opens the help monitor. Leslie and Owen talk with lip sync, then it closes again.
- **Exits:** the Monkey Kingdom and Goo Lagoon exits play the walk-out, blacken the screen, play the area's first movie (RS101a / RS201a) and go on to `ws101.mps` / `ws201.mps`.
- Checked headless: the hub's first frame, lip-sync frames, the walk-in from `ws405.mps`, a click on Joni (she speaks), the help radio, and the Monkey Kingdom exit. `--report` on the hub now lists nothing. `tests/all_scripts.sh` is unchanged at 80 of 82. The Windows build runs the hub for 8 s without trouble; it hasn't been played by eye yet.
- Not yet: the backpack toolkit and the LapTrap (`toggleToolkit` only logs; `openLaptrap` closes again at once), `mapScene` and `dropTreasure` (all since written). Hit-testing uses each picture's bounding box, not its pixels.

**Milestone 6 (2026-12-13), working:** worksheet puzzles.
- **Puzzles:** each worksheet's level procedure (`setLevel1`..`setLevel4`) fills the puzzle set. `start` deals the next puzzle from a deck shuffled once per scene, as the original does, and fills in the answers' letters and text, the slot letters, puzzle texts and graphics. `scrambleAnswers` shuffles which stone gets which answer. Answer text is drawn in the worksheet's TrueType font, centred in its `textRect`.
- **Drag and drop:** an answer is picked up on mouse down (pickup sound, drawn on top) and dropped into the free slot it overlaps most (snap sound). With no slot under it, it goes home (go-home sound). `rejectInvalidAnswers` refuses slots no answer fits. With `solveOnAnswer` the puzzle is checked once every answer is placed; otherwise once every slot is full.
- **Right and wrong:** a wrong answer fires `puzzleWrong`, and a second later every answer goes home. A right answer locks the answers, hides what the worksheet says to hide, and fires `puzzleSolved`. The streak is kept in the player record (+0xb58/+0xb5a, the original's PlayerDB +0xb8c/+0xb8e): 6 right in a row raises the subject's level (up to 4), 8 wrong lowers it (down to 1), not in practice mode. The subject comes from the scene table at 0x54b4b4 (0 math, 1 logic, 3 science, 4 geography).
- Checked headless: `WS103.mps --player Sam`. The stones are dealt with their numbers; a wrong order snaps in, then goes home after 1 s while the monkey speaks; the right order (6 6 5 5) solves it, and the reward speeches and animations play. `WS513.mps` deals a science puzzle. `tests/all_scripts.sh`: 82 of 82 clean (it now signs Sam in for the WS scripts). The Windows build runs WS103 without trouble; it hasn't been played by eye yet.
- Not yet: picking up the reward treasure (`TreasureAction` finishes at once, since the toolkit isn't written), the answer cursors, `animateOnSolve`, and bitmap (NFNT) answer fonts, which fall back to a TrueType font.

**Milestone 7 (2026-12-13), working:** treasures and the toolkit.
- **Treasures:** a solved worksheet's TreasureAction (or `dropTreasure` when the scene starts with tools still lying there) puts the pile on the scene. Carried, it lights the toolkit character's backpack; dropped on her (or on the open toolkit) the tools go into the player's toolkit with the toolkit sound, the scene fires `toolTaken` and the script saves `treasuresShowing`. Dropped anywhere else, it goes back.
- **Toolkit:** clicking the backpack opens it (WAVE 10421): the backpack with the current pouch's tools, a count on any tool the player has more than one of, and the four pouch tabs. A tab switches pouches; the zipper pull at the bottom closes it with the pouch's closing animation. Counts come from the player record (all 6 in practice mode) and are written back to the save when it closes.
- Checked headless on `WS103.mps --player Sam`: solve the stones, drag the sneezeberries to Joni (her backpack glows while they're carried), open the backpack (the berries are in the first pouch), switch pouches, close it. `tests/all_scripts.sh`: 82 of 82 clean. The Windows build runs WS103 without trouble; it hasn't been played by eye yet.
- Not yet (taking tools out of the toolkit has been written since, for the mini-games): the count text's exact font (a disc TrueType font stands in for the system font) and the pile drawn as stacked copies.

**Milestone 8 (2026-12-13), working:** the LapTrap and the maps.
- **LapTrap:** clicking LapTrap in a scene opens its menu with the open sound (and, the first time a player opens it, the long introduction). The buttons press in and click. Return to Game, or a click off the LapTrap, closes it and the scene carries on (`laptrapClosed`); Sign-In goes back to the sign-in screen (`goToSignin`); Music On/Off turns the background music off and on for the whole game; Leveling shows the level picker (Done goes back to the menu, and the levels are saved); Quit Game asks, then fades out and quits. The LapTrap's palette is shown while it is open, and the scene's comes back when it closes.
- **Map:** the LapTrap's map shows every place. The current place is ringed. Places in the current area that the player has visited can be picked, and so can the hub from the first two areas. A place not visited yet, or in another area, only plays its voice line. The first map of a session plays its introduction. Picking a place fires `goToMapScene` and the scene's `mapScene` is that place's script; a mini-game goes to the level after the last one done (`MMA1-1.mps`..`MMA1-5.mps`).
- **Practice map (`Map.mps`):** the level picker first (it sets practice mode), then the practice places in colour. Picking one goes to its practice script (`ws103p.mps`). The LapTrap button opens a LapTrap without the map, and Sign-In goes back to the sign-in screen.
- `--aseqinfo <group> <id>...` lists an animation's sequences and steps.
- Checked headless on `WS103.mps --player Sam`: open the LapTrap, the map and back, Return to Game (the palette comes back), the level page (math set to 3 and saved), the music button, picking WS103 on the map (it relays to `ws103.mps`), and Sign-In (it relays to `signin.mps`). On `Map.mps`: the level picker, the practice map, picking WS103 (`ws103p.mps`), its LapTrap, and Sign-In. `tests/all_scripts.sh`: 82 of 82 clean. The Windows build runs `Map.mps` without trouble; it hasn't been played by eye yet.
- Not yet (the level menus have been written since): outside the LapTrap picture the screen is black: the original's look there isn't known (the scene would show in the LapTrap's palette).

**Milestone 9 (2026-12-13), working:** dialogs.
- **Dialogs:** built like the original's in-game dialogs, from the exe's own DIALOG and BITMAP resources: the box centred on screen, the message picture (LapTrap with the question), and Windows-style buttons that press in. The picture's colours are matched to the current palette, as GDI did on an 8-bit screen. The keyboard letters (Y, N, S, C, O) answer too.
- **Where they come up:** `DlgBox` in the scripts (delete a player with Ctrl-R on the sign-in list, "list full", and the others), with RESULT set to the button (1 = Yes / OK); ShutDown and Ctrl-Q ask "quit?" (0x92); the LapTrap's Quit Game (0x93; yes plays `Fadeout.smk`, then the game ends) and Sign-In (0x8d); and skipping a movie that has `warnOnInterrupt` (0x86: Skip ends the movie, Continue plays on from the same frame).
- While a dialog is up the game stands still, as in the original: sounds pause and resume afterwards (pauses now nest, so a dialog over a movie works), the script and its timers wait, and nothing else moves or takes input.
- Checked headless: LapTrap Sign-In, No then Yes (relays to `signin.mps`); LapTrap Quit, Yes (fade-out, then the end); Ctrl-Q answered with N, then Y (quits); the Hub's Monkey Kingdom movie (RS101a), Continue (the frame stays frozen under the dialog, then plays on), then Skip; Ctrl-R on the sign-in list, No (Sam stays) then Yes (Sam is deleted and the buttons update). `tests/all_scripts.sh`: 82 of 82 clean. The Windows build runs WS103 without trouble; the dialogs haven't been seen there by eye yet.
- Not yet: the original's ShutDown also stops the scene's queue first; after Skip the original passes the click on again (here the movie simply ends); the start-up dialogs that check for a sound card and colours (the port doesn't need them); the "background animations are slow" warning (0x90). If `3rdadv32.exe` isn't found, a DlgBox answers no and quitting quits without asking.

**Milestone 10 (2026-12-13), working:** the LapTrap's other pages.
- **Progress Report:** the player's name and, for each of the 22 puzzles, a bar and "n%" right with "right of tries", from the scores saved in the player's record; each mini-game's row shows its levels done (20% a level). A row with nothing to show stays empty, as in the original. The original draws the text in the bitmap fonts in `Fonts\Font.dll`; here it is Arial, so the text looks a little different.
- **The ClueFinders Club:** the clubhouse page and a page for each ClueFinder and LapTrap; the portraits press in and click.
- **Credits:** three pages with Back and Next.
- **Settings Information:** background animations ON / OFF, saved with the player (record 0x68). OFF stops the scenes' ambient animations on their current picture (characters still move, as in the original); ON starts them again.
- Each page's own palette is shown while it is open; its back button returns to the LapTrap menu.
- Checked headless on `WS103.mps --player Sam`: each of the four pages, Next on the credits, Joni's page in the club and back, OFF on the settings page (the trees and plants in WS103 then stay still while ON keeps them moving), and a report with scores from a scratch copy of the save. `tests/all_scripts.sh`: 82 of 82 clean. The Windows build runs WS103 without trouble; the pages haven't been seen there by eye yet.
- Not yet: the bitmap fonts from `Font.dll` (the worksheets that ask for one use a TrueType stand-in too).

**Milestone 11 (2026-12-13), in progress:** the mini-games.
- **Rings of Fire (MMA1, five levels):** the lava scene with its ambient animations and lava sound; the Stone Guy shows an equation ("37 ? 11 =") with the operation buttons in his mouth (+ and -, x from math level 3, ÷ from 4; picking one shows it). The table holds 100 numbers; the level's free tiles start turned over. Clicking a tile throws a berry (Joni or Santiago, at random) along a shrinking flight; the right answer turns the tile to show its letter, the Stone Guy shows the answer and moves on to the next equation; another operation's answer, a letter tile and a burnt tile each get their own reply. Out of berries, Santiago opens the toolkit: dragging the level's berries out of it gives 10 (other tools are refused with a line). When every equation is solved the table sinks, the bridge rises, and a click crosses it: the first time, the next interlude movie (MVInt01..08), then the next level. The bottom strip goes back the way they came; the radio gives a hint; the LapTrap opens. The equation set (M1DS, by math level and a variant picked once) and the progress are saved as the original does (record 0xC4 and 0xCC + level x 0x32: bridge up, done, berries, tiles), which the LapTrap's map and progress report already read.
- **Practice map:** a mini-game opens its level menu ("Choose a bridge!", MenuMMA1..3.grp): five level buttons and one back to the map. In practice the level starts fresh, with a random equation set and a map button.
- **Toolkit:** a tool can now be dragged out of the open toolkit and dropped on the scene, for scenes that take tools.
- Checked headless: `BERRIES.mps --player Sam` (the intro, the toolkit with berries, dragging them out, a right and a burnt throw), a save with one equation left (the last throw, the bridge, crossing, MVInt01, on to `MMA1-2.mps`, and the saved record), and `Map.mps` (the level picker, the Rings of Fire menu, level 3 in practice, the map button). `tests/all_scripts.sh`: 82 of 82 clean. The Windows build runs MMA1 without trouble; it hasn't been played by eye yet.
- **The beetle wall (MMA2, five levels):** the Oomla's face above a wall of tiles, each with a colour and a number of spots, shaped per level, cascading in a row at a time. The path tiles come from the level's M2DS file (by math level and the saved variant); the rest are random within the file's column rules. Dragging the level's beetle jar out of the toolkit spits out its beetles (2, 4 or 5, recoloured per beetle). A beetle picked up and put on a bottom-row tile that matches its colour or spots (at logic level 3: matches neither) climbs on; then each click on a neighbouring tile moves it there if the tile matches. Wrong tiles, going back, jumping and dead ends each have the Oomla's replies, and the beetle flies off. A beetle that reaches the top row walks along the ledge to that part's flower and eats it; when every flower is gone the stairs come down, the level's message shows ("PRESS THE OCTAGON"), and a click climbs up (the first time, the next interlude movie) to the next wall. Intros, the out-of-beetles toolkit, the radio's hints and the save at record 0x1D2 + level x 0x100 follow the original.
- **Drawing:** a sprite can be drawn through a 256-colour swap table (`mg_remap`, `cel_remap` in aseq.c), which the beetles, tiles, jar and flowers use; `mg_on_press` lets a sprite react to the mouse going down.
- **The word bridge (MMA3, five levels):** the Zep, a stone head across the chasm, spits out word tiles (lying or standing dominoes) from the level's M3DS file (by math level and the saved variant), drawn in Bodoni. Dragging one onto a free slot of the bridge's outline places it if every word beside it either matches it (one of the file's Matches lines names both) or faces nothing; a misfit falls into the chasm with the Zep's hint; the tray beside him holds three. Each tile picked up costs a charge of the level's tool (toolkit types 10..14, 14 charges, shown as the coil). The scepter, dropped on a word, has the Zep read it out. With every slot filled the bridge seals into the sparkling bridge and the team crosses (level 5: the MV600 movie and the ending). The Snagnets pace on the far side; intros, character clicks, the radio's hints and the save at record 0x6EC + level x 0x7A follow the original.
- **Dragging:** `mg_on_drag` follows the mouse after a press and `mg_on_hit` gives a sprite its own hit test (MMA3's tiles and scepter). `grp_prefer` picks a nested group when several hold the same id (MMA3's per-level groups all use 14950, 14963, ...).
- Checked headless for MMA3: `MMA3-1.mps --player Sam` with coils in the save (the intro, the tool, the spit and explanation, a misfit falling, a tile into the tray, the scepter reading a word, the Zep's hint, back to `WS519.mps`); from a save with the bridge solved but for one tile: the last tile, the seal, the crossing, forward to `MMA3-2.mps`, and coming back to the sealed bridge; levels 2 to 5 drawn.
- Checked headless for MMA2: `MMA2-1.mps --player Sam` with jars in the save (the intro, the jar dragged out, the spit and landings, the explanation, a beetle walked along the blue path to the top, the flower eaten, the stairs, the message, the climb, MVInt01, on to `MMA2-2.mps`, and the saved record); levels 2 to 5 drawn. `tests/all_scripts.sh`: 82 of 82 clean. The Windows build runs MMA2 and MMA3 without trouble; not played by eye yet.
- Not yet: the text colour and fonts are close guesses (MMA2's message uses Oldsss__ if present, else Caslon); clicks on Santiago, Joni, the Stone Guy and the Oomla say nothing; MMA1's radio hints are a simplified set; ambient 0x2403's timing; in MMA2, coming back to a finished wall skips the original's climb-down, and the 1- and 3-beetle spit positions are guesses (no level uses them). In MMA3 the pacing timing is a guess, the team's heads don't turn to follow a carried tile, and the Zep's mouth isn't hidden while he spits.
- **The keys (KY1..3):** KY1, the statue: the riddle on the wall (K1DS, by the saved variant) names the parts to tap in order; a wrong tap starts over, with a remark; solved, the statue gives up the key (on later rounds the other treasures, and MMA1's levels start over), and dragged to Joni it goes into the toolkit, MVKY1 plays and the game returns to the hub. KY2, the five stones: the K2DS riddle gives the order to push them in; a wrong one pops them all out; all five in drain the pool and show the key (MVKY2, the hub; MMA2's levels start over). KY3, the door: the two keys dragged out of the toolkit's fourth pouch sit in the door; with both, MVKY3x joins them, and the joined key dragged to the lock opens the door (MV501a, on to WS501). Intros, character clicks, the 10-second reminders and the saved state follow the original.
- **Help screen:** `mg_help_open` / `mg_help_close` build the RadioHelpScene's help monitor (Help.grp: the holder's animation, the opening, Leslie and Owen with fidgets speaking the scene's lines, the closing). The KY scenes use it; MMA1..3 still give voice-only radio hints.
- Checked headless for KY1..3: KY1 intro and riddle, the solve, the prize, the key dragged to Joni, MVKY1 and the hub; the help screen opening and closing; KY2 a wrong push then the right order, the pool drained, the key taken, MVKY2 and the hub; KY3 with both keys in the save: the toolkit's key pouch, each key onto the door, MVKY3x, the joined key into the lock, MV501a and `WS501.mps`. `tests/all_scripts.sh`: 82 of 82 clean. The Windows build runs KY1, KY2 and KY3 without trouble; not played by eye yet.
- Not yet (KY): the riddle text size (14 px) is a guess; the team's idle fidgets in the KY scenes are missing; the help monitor's fidgets play in a fixed order, not the original's random table.
- **The ending (`src/cls_ending.c`, EndingScene in `Ending.mps`):** "The End" with Quit Game and Play Again. The background sound stops and one of three tunes plays; a button animates with its sound, then Quit Game ends the program and Play Again goes forward (to `SignIn.mps`). Checked headless (both buttons) and the Windows build runs it; `tests/all_scripts.sh`: 82 of 82 clean, and `out/all_usage.txt` no longer lists any class that is not written. Not checked: the whole road from MMA3-5 through MV600 into the ending in one run.

**Milestone 12 (2026-12-13), working:** fidelity pass. This closes most of the "Not yet" notes above; the list at the end of this section is what remains.
- **Bitmap fonts:** `src/ttf.c` reads the Mac NFNT fonts (ids 300..304, resource type 0xFF01) inside `Fonts\Font.dll`. They are used where the original uses them: worksheets that ask for font type 1 (WS109, WS503 and their practice versions), the Progress Report (the name in 0x12e, the rows in 0x12d) and the toolkit's counts (0x12e). A TrueType font stands in only if `Font.dll` is missing.
- **Mini-game radios:** MMA1..3's radios open the help monitor (Help.grp) with the original's choice of speaker and line for every state (MMA1Scene / MMA2Scene / MMA3Scene `vf20`). The help monitor's fidgets play in one of the original's six orders, picked at random (table 0x509f28), each after its own delay.
- **Character clicks:** the Stone Guy (MMA1), and Santiago, Joni and the Oomla (MMA2) answer clicks with their level- and state-dependent lines.
- **MMA2:** coming back to a finished wall plays the climb-down of Santiago, LT and Joni (intro mode 4). The scene exits now set the save's "previous scene" (`*DAT_0057041c`) as the original does, which this and the other intros depend on. Previously the current scene was written there.
- **MMA3:** the Zep's mouth is hidden while he spits; Joni or Santiago (at random) turns their head to follow a carried tile (15-degree steps); the Snagnets pace every 1 to 9 seconds, each on its own alarm (MMA3PacerTrack).
- **MMA1:** the Rings of Fire ambient (0x2403) plays once a minute with its sound (WAVE 0x23b5).
- **Other:** `RPreData areaLevel` reads `CF3PLS.TXT` (lines of "area level"); `$` handles a name or a literal as the original does (no script uses a whole expression there); the KY riddle size (14) is confirmed from the exe.
- **Windows build:** on a PC with no working audio output, the game used to stop on the first movie's first frame: a movie follows its sound's position, and with no device that position never moved. Sounds now advance by the clock when the audio device can't be opened, so the game runs silently instead. Seen by eye on Windows: the opening movies play and the sign-in screen is drawn correctly.
- **Crash fixes (use after free, found with AddressSanitizer):** an object let go by a listener of its own event (the practice level picker's Done button, whose picker closes it) is now held until the event is dealt with (`obj_fire`); and the scene change (`obj_clear_all`) runs every object's fini before freeing any, since a queue's fini reads its actions. On Windows these could crash the game, for example on going to the practice map from a challenge. A sanitizer build ran every script's start-up and the practice, key, LapTrap and ending routes without errors.
- **Crash fix (stack overflow):** the symbol lookup (`find_or_create`) matched names of any kind; the original (`symtab_FindOrCreateKind`) matches the kind too. A practice worksheet's map button reads an indexed name whose index is unset, which resolves to its own text, and that found the indexed symbol itself and recursed until the stack ran out (17 of the 19 practice worksheets). All 19 now go back to the map, with the radio used first too, under the sanitizer.
- Checked: `tests/all_scripts.sh` 82 of 82 clean with an empty `out/all_usage.txt`; all 41 movies with a reference match frame for frame (`--smktest`), MV600 included; `Ending.mps` both buttons (Play Again goes to `SignIn.mps`, Quit Game quits); MMA3-5's forward exit relays to `Ending.mps`; headless frames of each change above.
- **Still different from the original (small):** outside the LapTrap's picture (23 px each side of the menu) the screen is black; hit-testing uses each picture's bounding box, not its pixels; the treasure pile is drawn as stacked copies; `drop [`, `drop {` and `drop trinkets` only log (no script uses them); a whole expression after `$` isn't evaluated (no script uses it); the dialog notes in milestone 9 (ShutDown doesn't stop the scene's queue first; after Skip the click isn't passed on; the start-up sound-card / colour checks and the "slow animations" warning aren't shown).
- **Not checked:** the whole game played start to finish by a person, with sound, on Windows. Each part has been run headless, and the Windows build has been seen through the opening and the sign-in screen.

**What the scripts need** (`out/all_usage.txt`, start-up code only; event handlers add more): 43 classes created, with 26 properties set, 16 read, 34 methods played and 45 kinds of event handlers. `SignIn.mps` alone needs RScene, RPButton, RText, RSelList, RKbdInp, RAlarm, RBackgroundSound, SndPlyr, PData and RWorldPort.

**Next, in order:**
1. ~~Scripts.~~ Done (milestone 2).
2. ~~Object model, sign-in classes, sound mixer.~~ Done (milestone 3).
3. ~~Movies, action queues, LevelScene.~~ Done (milestone 4).
4. ~~The Hub: characters, lip sync, animations, hot spots.~~ Done (milestone 5).
5. ~~Worksheets: RPuzzle, RAnswer, RContainer, RPuzzleText, RPuzzleGraphic.~~ Done (milestone 6).
6. ~~The toolkit and treasures.~~ Done (milestone 7).
7. ~~The LapTrap and the maps.~~ Done (milestone 8).
8. ~~Dialogs.~~ Done (milestone 9).
9. ~~The LapTrap's other pages.~~ Done (milestone 10).
10. **Done:** the mini-games (MMA1, MMA2, MMA3, KY1..3), the practice map's level menus and the ending. Every class the 82 scripts create is now written.
11. **Done:** the fidelity pass (milestone 12). What is left is a play-through by a person on Windows, with sound, and the small differences listed in milestone 12.
