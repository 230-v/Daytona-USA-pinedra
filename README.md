# Daytona USA on the MiSTer (Pinedra SPEC VR2)

*Daytona USA* in two versions, the arcade game (Model 2, 1994, Revision A) and the Dreamcast game (US release, 1.004), running on the MiSTer's own processor with Pinedra's SPEC VR2 core drawing the graphics.

- **Arcade**: all three courses at the board's own 57.5 pictures a second.
- **Dreamcast**: eight tracks, a championship and two players on a split screen, at or near 60 pictures a second (the split screen at about 55).

Both have save states, cheats, and the processor's clock in MiSTer's menu, and run best at 1000 MHz, as the start scripts set it.

## Install and play

1. Unzip `daytona-usa-mister-VERSION.zip` onto the SD card.
2. Arcade: put MAME's `daytona.zip`, as it is, into `games/daytona/arcade`.
   Dreamcast: put your own disc image of the US release (1.004), the `.gdi` file with its tracks, into `games/daytona/disc`.
3. Start **daytona-usa-arcade** or **daytona-usa** from the MiSTer's Scripts menu.

Pinedra with its SPEC VR2 core (0.3.0 or later) has to be on the MiSTer. The controls and the menu (save states, cheats, clock, pause, reset): **[PLAY.md](PLAY.md)**.

## No game code

This repository and its downloads contain no game code or data. You supply your own ROM set or disc; the programs translate the game's code for the MiSTer's processor while it runs (`game/translator/rt/sh4_jit.c`, and `game/port/runtime/aica_jit.h` for the sound processor; the arcade board's three processors: `model2/i960_jit.cpp`, `tgp_jit.cpp`, `snd68k.cpp`). Some of the busiest routines are written by hand (`game/translator/rt/day_kernel.c`). No game, BIOS or Pinedra files are included.

## Build it

On Linux with podman and zip; no game files are needed:

    ./make.sh

It makes both programs, the zip for the SD card and the package for Pinedra Collection. For a build on the PC, from your own disc: `dcday/make_inputs.py DISC.gdi` once, then `dcday/build.sh -t`.

## What is where

- `dcday/`: Daytona's own part: settings, build, tests (`check.sh` against the interpreter, `pace.py` for late pictures, `pgo.sh` for the recorded profile)
- `arcday/`: the arcade version's own part; `arcday/engine/`: the Model 2 board, from alphanu1's project (below); `arcday/racing_lines.h`: the racing line, places recorded while a race ran (`arcday/line.cpp`), on the height of the road there (`arcday/line_fit.cpp`), nothing from the game's files
- `model2/`: what is ours for the Model 2 board: the three translators, the graphics for SPEC VR2, save states, menu. It knows no game; `model2/NOTES.md` says what was learned
- `game/`: the runtime and the translator, shared with [the Virtual-On port](https://github.com/230-v/virtual-on-pinedra); Daytona's routines are `game/translator/rt/day_kernel.c`, its test driver `game/port/runtime/day_ai.c`
- `NOTES.md`: the findings of both ports; Daytona's are at the end, with a first look at online play for the arcade version

## Whose is what

- Our own work here is under the GNU General Public License, version 3 or later (`LICENSE`).
- Much of `game/` comes from an earlier port, partly changed, and is used with permission; the licence above does not cover it.
- `arcday/engine/` is the board's emulation from [daytona-arcade-recomp](https://github.com/alphanu1/daytona-arcade-recomp) by alphanu1 and contributors (BSD 3-Clause), without that project's translated game code; parts of it follow MAME. With it come Berkeley SoftFloat and ymfm under their own licences.
- `game/port/runtime/naomi_cipher.c` is from [Flycast](https://github.com/flyinghead/flycast) (GPL-2.0-or-later). The core and the device layer are [Pinedra's](https://github.com/pinedra-collection/pinedra-gpu-spec-vr2) (GPL-3.0, LGPL-3.0). `game/port/third_party` and the OpenGL headers carry their own notices.
- `game/translator/rt/von_kernel.c` and `day_kernel.c` were written by hand after the original games' routines.
- Daytona USA is Sega's. This project has nothing to do with Sega.
