# Daytona USA on the MiSTer (Pinedra SPEC VR2)

The Dreamcast version of *Daytona USA* (US release, 1.004) running on the MiSTer's own processor, with Pinedra's SPEC VR2 core drawing the graphics. Work in progress.

**State, 2026-12-31:** single races average 59 to 60 pictures a second on all eight tracks with the four starting cars, with the ARM at 1000 MHz, as the start script sets it (measured with an automatic driver; not yet played through by a person). Two players on a split screen work: 55 on average, about 45 at the start, 57 to 59 later. A championship runs into its second round at 59. Reversed and mirrored tracks: all eight tried on the PC, a mirrored Dinosaur Canyon on the MiSTer at 58. Not tested yet: a whole championship, a CRT.

## Install and play

1. Unzip `daytona-usa-mister-VERSION.zip` onto the SD card.
2. Put your own disc image of the US release (1.004), the `.gdi` file with its tracks, into `games/daytona/disc`.
3. Start **daytona-usa** from the MiSTer's Scripts menu.

Pinedra with its SPEC VR2 core (0.3.0 or later) has to be on the MiSTer. The controls and the menu (save states, cheats, clock, pause, reset): **[PLAY.md](PLAY.md)**.

## No game code

This repository and its downloads contain no game code or data. You supply your own disc; the program translates the game's code for the MiSTer's processor while it runs (`game/translator/rt/sh4_jit.c`, and `game/port/runtime/aica_jit.h` for the sound processor). Some of the busiest routines are written by hand (`game/translator/rt/day_kernel.c`). No game, BIOS or Pinedra files are included.

## Build it

On Linux with podman and zip; no game files are needed:

    ./make.sh

It makes the zip for the SD card and the package for Pinedra Collection. For a build on the PC, from your own disc: `dcday/make_inputs.py DISC.gdi` once, then `dcday/build.sh -t`.

## What is where

- `dcday/`: Daytona's own part: settings, build, tests (`check.sh` against the interpreter, `pace.py` for late pictures, `pgo.sh` for the recorded profile)
- `game/`: the runtime and the translator, shared with [the Virtual-On port](https://github.com/230-v/virtual-on-pinedra); Daytona's routines are `game/translator/rt/day_kernel.c`, its test driver `game/port/runtime/day_ai.c`
- `NOTES.md`: the findings of both ports; Daytona's are at the end, with a first look at online play for the arcade version

## Whose is what

- Our own work here is under the GNU General Public License, version 3 or later (`LICENSE`).
- Much of `game/` comes from an earlier port, partly changed, and is used with permission; the licence above does not cover it.
- `game/port/runtime/naomi_cipher.c` is from [Flycast](https://github.com/flyinghead/flycast) (GPL-2.0-or-later). The core and the device layer are [Pinedra's](https://github.com/pinedra-collection/pinedra-gpu-spec-vr2) (GPL-3.0, LGPL-3.0). `game/port/third_party` and the OpenGL headers carry their own notices.
- `game/translator/rt/von_kernel.c` and `day_kernel.c` were written by hand after the original games' routines.
- Daytona USA is Sega's. This project has nothing to do with Sega.
