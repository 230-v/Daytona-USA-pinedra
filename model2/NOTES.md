# Model 2 on the MiSTer: what is the board's, what is Daytona's, what we learned
Kept short, up to date as we go. Details and dates: ../NOTES.md ("Arcade Daytona"). Rule: board code in `model2/`, a game's own in its folder (`arcday/daytona.h`); a game's choices are constants or tables, never questions asked while a picture is made.

## Reusable (board)
- **Graphics** `model2/raster_vr2.cpp`, `vr2_scene.h`: the board's polygons and textures as the MiSTer core's lists; 2D layers (`vr2_layer`). Knows no game. (raster_vr2.cpp also holds the engine's own drawing, with a widescreen trick for Daytona's panel: off, not used by us.)
  Rules found: colour 15 is a hole; chequered = half there; all textures repeat; the board draws by its own order, so each polygon's depth is scaled to follow it.
- **Checking** `arcday/out/check3d.sh`, `check3d.py`, `model.py`: our picture against the board's own drawing. The method fits any game, the scripts still name Daytona's courses.
- **Engine** (alphanu1's project, `ref/daytona-arcade-recomp/src/runtime`): main processor, geometry (geo), 2D (video), interrupts and timers (m2_board). Board code with some Daytona in it, below.
- **Timing**: 57.52 pictures a second (17.4 ms each), 496 x 384.

## Daytona only
- Ours: `arcday/daytona.h` (addresses of mode and race clock, infinite time, which 2D layers are used); the colour tables `arcday/out/*.vr2` (one for each course); input scripts.
- In the engine: the translated game program and geometry program (made from the game's ROMs); hooks (`enhance`, `seeds/`); ROM names (`rom_import`); steering, pedals and gears; the force feedback board (`drive_board`); the link between cabinets (`comm_board`: the board's, but tried with Daytona alone); the hand-made sound sequencer.

## Dead or Alive: what changes (from memory of MAME's driver; check first)
- Two versions: 2A (MAME `doaa`) and 2B (`doa`). **2A looks the better start**: its geometry chip is Daytona's (the TGP), with another program. 2B has a SHARC there: a translator we do not have.
- **Sound: none of Daytona's can be used.** Daytona has the older sound board (68000, YM3438, 2 MultiPCM); 2A and 2B have the SCSP (the Saturn's chip) with a 68000. The 68000 translator stays useful.
- Inputs: stick and buttons, no analog, no drive board. Own colour tables, own 2D layers.
- To look at first: its polygons a picture, how many colours (Daytona fits 64 sets with a table per course), use of smaller windows (Daytona's races have none, so ours is untested there).

## Speed on the MiSTer (measured)
- **Graphics core: 7.9-9.3 ms** a race picture of 17.4 (9 scenes, among them the heaviest of 39; 740-1,770 polygons). The number of polygons matters little; how often the screen is painted over (3.5-5 times) matters more. Texture size: next to nothing.
- **Processors, one core, 800 MHz**: 19.5-20.5 ms: game with TGP 7.4, geometry 4.8, 2D 0.6, sound 7.5-8. So two cores are needed: game and geometry (12-13 ms) on one, sound (8) on the other. NOT in it: making the core's lists. At 1000 MHz (our default) not measured.
- 2D layers: copy only changed 8 x 8 tiles: 0.2 KB a picture (median), 84 KB at most.
- Colours: choosing sets for each picture is far too slow; a table made beforehand looks the same.
- Textures: 1.1 MB for all seen, so they can stay in video memory.
- **Making the lists, ARM, 800 MHz** (2026-12-30, `vr2_scene` rewritten: static buffers, lists written straight, caches for colours and textures, depth order only in the 8 x 8 cells that see-through polygons touch, one division a triangle): 8.0-12.4 ms before; now 5.9 at race_basic 3600 (386 polygons), 9.4 at 4200 (1,621 polygons), the depth order 3.7 and 6.3 of it. All work of a picture together 16.4 and 20.8 ms (17.4 is one picture), so shared over two cores there is room, more so at 1000 MHz (not timed yet).
- **Next to gain**: the depth order, two thirds of the lists' time.
- **Live, two cores, 1000 MHz** (2026-12-30): `vr2_out.h` (reusable: core setup, 2D layers by the engine's tile numbers 0.2-0.7 ms, textures in two halves, show, shot). Comparing whole 2D layers instead cost 9 ms. Split: game + geometry + 2D | lists of the picture before + sound; one picture of delay. Short by about 2 ms on the game's core in Daytona's races.

## 2026-12-30, evening
- **Sound** (`sound_fast.py`, general): 8 -> 4.5 ms a picture beside the game. The sample chips (MultiPCM) were brought up to date for all voices at every write, some 180 times a picture; now a write touches only its own voice, and each voice's samples are made in one run. Silent FM channels are not clocked. Both streams' check sums are the same as the engine's own (arcday/build/sndc.sh, two courses).
- **Work shared**: the sound's packets are done by whichever processor has time (live.cpp `one`). Heaviest stretch 48.5 -> 53.3 pictures a second before the faster sound.
- **Game on core 1, lists on core 0** (`swapped`): the game's time falls from 15-17 to 11-12 ms there, the sound's rises on the other; only good together with the shared sound.
- **Save states** (`state.h`, general): all the engine allocates lies in one block at a fixed address, the ROM images in another. A state is the pages that differ from a fresh start's: 9 MB, 16 ms on the PC. Restoring starts the program anew and lays them over. Checked: pictures, textures and sound after it the same, three places, two courses (arcday/build/stc.sh). A state fits only the build that made it.
- **Menu** (`menu.h`, general): the OSD's lines, F1-F4, pause, slots, messages.
- Daytona only: 501460 is the course (0 beginner, 1 expert, 2 advanced; daytona.h); each has its own colour table, changed when that byte does.
- TRAP: a waiting script with `pgrep -f NAME` finds itself when NAME stands in its own command line: two queues waited for each other.

## 2026-12-30, 20:25: two mistakes put right (Daytona only)
- **The "advanced" and "expert" recordings (scripts/inputs) drove the BEGINNER course**: the wheel was back in the middle when the choice was made. All results before this hour named after them are beginner results (speeds, colours, pictures, sound). Real ones: `arcday/inputs` (from the reference project's Dreamcast recipes: the wheel is held through the choice); look at a race picture before trusting a recording. Colour tables made again from them; mean difference about 2 of 255.
- **The course is the word 0x501460** (0 beginner, 1 expert, 2 advanced; laps 8, 2, 4 at 0x5010ec), not 0x503694, a counter that runs 0, 1, 3: seen at every 60th picture only it had looked fixed. The live program changed its colour table with it (300 times in 600 pictures; colour cache emptied each time): 26 to 46 a second. Lesson for the next game: search at EVERY picture (`arcday/find_course.cpp`, bit by bit).
- Profiles: one function's count is nonsense in every recording (`pgo_clean.py` takes it out). Not what made the build slow.
- Save states on the real Expert course: same as an unbroken run (stc.sh).
- **Small texture sizes** (20:35, vr2_texture; general): the board stops at 2 texels in the smaller direction; below that we read what lies next. And see-through textures' own small sizes have closed holes. The core gets to them sooner than the board: far fences were white walls. Now made by ourselves with the same share of holes. The core's "D adjust" at 2 (half) instead of 4: over 27 pictures the mean error fell from 8.8 to 7.2 of 255, pixels far off from 1.3 to 0.7 %. (1: 6.7, not taken: may shimmer.) Time on the MiSTer with it: see r5_*.
- **Speed with the right course number** (MiSTer, 1000 MHz, r4_*): Beginner 56.7 to 57.3, the real Advanced 56.8 to 57.5 a second of 57.5.

## 2026-12-30, 23:00: a driver, whole races
- **The course recordings only held the accelerator**: the car stood at a wall and the races ended by the clock (40th). All earlier speeds "of a race" are of a car that mostly stands still among few others. Speeds of whole races: see whole_* (arcday/out).
- **`arcday/drive.cpp`, `build/drive.sh COURSE FRAMES`** (PC; the method is general, the addresses Daytona's: speed 0x505198, mode, clock): every 10 frames the running game is forked into 90 copies, each tries a plan (two steering values, or a brake) for 66 frames, the one that keeps the most speed is driven. Writes `arcday/inputs/drive_COURSE.txt`. Beginner: all 8 laps, clock on, 9,760 frames, about 9 minutes on 16 threads. fork() is the simplest save state there is for such a search.
- Mode 24 after the race: finished; 26: out of time.
- `IN=file ./arcday/mister.sh NAME COURSE FRAMES`: other inputs on the MiSTer.
- Save, restore, reset by the menu's shortcuts tested on the MiSTer (Alt-F1 8.6 MB, F1 527 ms). The menu's cursor stays where it was: tests should use the shortcuts. A picture taken (SHOTS) costs about 140 ms.
- **The cars in memory (Daytona, Revision A; found by arcday/find_way.cpp and rivals.cpp)**: blocks of 0x300 bytes, the player's place at 0x50519C (floats x, height, z), the others' at 0x50549C, 0x50579C ... 0x50A89C (34 or so; the last one starts at the front). Speed 0x505198 (just before the place): one unit is about 0.0043 of a map unit a picture. 0x540058 is only a clock. No "way along the course" found. For a ghost car (2.0): record a block's place and direction each picture; the direction is not found yet.
- `drive.cpp`, second version: the front rival's way in a first run (clock held) is the course's line (expert: 7,646 long); each plan is scored by how far along it the car gets, with braking plans. Expert at up to 330 where the first version (speed only) crawled at 80.
- **Whole races on the MiSTer** (2026-12-31; arcday/out/round11.sh, inputs/drive_*.txt played back): expert, clock on: over the goal line at picture 16823 as on the PC, 5th of 30, 3'40"75, results screen right; 55.3-57.7 a second. After the results MODE goes 24 -> 26: that is the game's end there, not "out of time".
- drive.cpp finds the leading car itself (the last block in a row that moves between pictures 60 and 400 of the race: expert 30 cars, advanced 20); DRV_GAS, DRV_ROOM, DRV_SECOND, DRV_CORES for tries (build/drive_try.sh, out/tries.sh).
- Beginner race on the MiSTer: 1st of 40, the "Congratulations!" ending (whole2_race_basic), 55.8-57.7 a second.
- Advanced on the PC: DRV_GAS=224 DRV_ROOM=14 DRV_SECOND=90 finishes (picture 15112; full throttle or a shorter look ahead run out of time at lap 4.7). inputs/drive_course_advanced.txt is that one; MiSTer: arcday/out/round23.sh.
- Advanced race on the MiSTer: 4th of 20, 3'14"59, 55.0-57.6 a second (whole2_course_advanced; its pictures from 15742 on are of an older run). All three courses finished there now.

## 2026-12-31, night: gamma, wide view, stops, region, pit stop
- **Wide view** (WIDE=1, -1: changes every 500 pictures; general: the raster's clip, Daytona's: which boxes move outward, daytona.h `outward`): no loss of speed (57.4-57.7). 4:3 stays the default. Gamma "MAME" is the accurate one, others are options. Draw Distance "Furthest": 55.3-57.7.
- **Stops when a scene changes** (general, raster_vr2.cpp): up to 233 ms for one picture's lists: 54 new textures 213 ms, 40 new colours 8. Three steps: all mip levels decoded once and twiddled by a table, two rows at a time (77 ms); get_texel's rule two dots at a time; colours: the best set searched in single precision with early leaving (0.2 -> 0.1 ms a colour). Now 56 ms at the first scene, 29 at 769, the rest under 25. `arcday/out/textest.cpp`: 648 textures the same bit for bit, 4000 colours the same set.
- **Region** (Daytona): the cabinet's COUNTRY, byte 0x1b of the settings (128 bytes, CRC-16/XMODEM of 0x0a.. at 0x08), kept twice at the start of the battery RAM. 0 USA (miles), 1 Japan, 2 export (km). OSD "Region"; another choice starts the game again. REGION=0..2 (the menu's order) for tests.
- **Pit stop** on the MiSTer (inputs/pit_race_basic.txt, beginner, end of lap 1): crew, "PIT WORK!", out again; 56.7-57.6 a second. The pit road: turn off to the left at the cones after the last bend, brake first, then a slight left; the game parks the car itself.
- **Menu order of arcade Daytona**: its folder on the MiSTer needs its own osd_put.py (arcday/mister, Video first); the installed one is the older common one: another order, and key tests go to the wrong page (2026-12-31).

## 2026-12-31, evening: the sound program's searches
- **`sound_loops.py`** (general): 58 % of the sound 68000's instructions in a race were two loops that look through a list of voices for those in use (0x1540, 0x15c0: 947 entries a picture each). Unused entries are now passed at once, up to the schedule's next event; the instruction count, registers and flags come out the same. Both streams' check sums and the mixed sound are identical over four recordings of 16,000 pictures (arcday/build/sndh/f.sh). The call is kept out of line so that the recorded profile still fits.
- **What it brings, measured fairly** (Beginner race, 1000 MHz, pictures 4200-9600, one run each, same settings): the build before 56.7-57.6 a second, mean 57.33, 1032 late, sound 6.56 ms (loops_old); with it 57.0-57.6, mean 57.44, 957 late, sound 6.17 ms (loops_1000). A small gain. The 52-56 of the afternoon (late_race) was the test's own doing: LATES=1 writes a line for every late picture and makes them later. **No speeds from runs with LATES=1.** Expert (loops_expert): 56.3-57.7. At 800 MHz: 52.3-56.3.
- Counting instructions: arcday/build/sndh/h.sh. Next there: the sample chips' busy wait and register writes at 0x77a (132 writes a picture, 11 % of all before the change).
- Installed 21:50 on the MiSTer: daytonaarc 3021a40d (the version before in before_2200/), with the shared osd_put.py (Video first). A state saved in a race by the build before (b697e5e9) loads in it and the drive goes on. States hold.
