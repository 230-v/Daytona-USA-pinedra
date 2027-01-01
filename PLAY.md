# Playing Daytona USA on the MiSTer

Two versions are in one download: the Dreamcast game (US release), below, and the arcade game, [further down](#the-arcade-version). Either one works without the other. No game files are included.

# The Dreamcast version

**You need**

- a MiSTer with **Pinedra** and its **SPEC VR2** core 0.3.0 or later (`/media/fat/pinedra`). No Pinedra files are included here.
- your own disc image of the US release (1.004): the `.gdi` file and all its tracks. About 1.2 GB free.
- a pad with analogue triggers and a stick

**Install**

1. Unzip `daytona-usa-mister-VERSION.zip` onto the root of the SD card, so that its `Scripts` and `games` folders join the ones there.
2. Put the `.gdi` file and all its tracks into `games/daytona/disc`.
3. On the MiSTer open the **Scripts** menu and choose **daytona-usa**. The screen can stay black for up to 20 seconds first.

**Controls** (the game's own; its options can change them)

| Pad | Game |
|---|---|
| R / L (triggers) | accelerate / brake |
| stick | steer |
| d-pad | camera |
| X, A, Y, B | gears 1 to 4, with manual transmission; A chooses in menus, B goes back |
| Start | start, pause |

**The menu** (MiSTer's OSD, while the game runs; it needs Pinedra Collection's `pinedra` folder on the card)

| Line | What it does |
|---|---|
| Video | *FPS Counter*: the frame rate, on the screen |
| Cheats | *Unlock all cars* (your save is not changed), *Infinite time*, *Always first*: you lead the race wherever you are. All off to begin with. |
| Savestate Slot, Save state, Restore state | four save states. On a keyboard: Alt-F1 to F4 save, F1 to F4 restore. *Savestates to SDCard: Off* keeps them in memory only, until the MiSTer is switched off. |
| CPU Clock | the speed of the MiSTer's processor: 1000 MHz (the default), 800 or 1200. It changes at once, the game goes on. 1200 is not needed, and not every MiSTer is stable with it |
| Pause | the game stands still until you switch it off again |
| Reset | starts the game again |

Save states are kept in `savestates/Daytona USA` on the SD card, or in that same folder on a USB drive or network share if it exists there. The memory card is `games/daytona/save/vmu.bin`.

**To quit**, open the MiSTer's menu and load another core. The processor's clock goes back to normal by itself.

**Good to know**

- Races run at or near 60 frames a second; two players on a split screen at about 55, less at the start.

# The arcade version

Daytona USA for Sega's Model 2 board (1994, Revision A), with its three courses. It needs no disc, only MAME's ROM set.

**You need** Pinedra with its SPEC VR2 core as above, and `daytona.zip` from a current MAME set (15 MB, 37 files). Leave it zipped.

**Install**

1. The same `daytona-usa-mister-VERSION.zip`, unzipped onto the root of the SD card.
2. Put your `daytona.zip` into `games/daytona/arcade`.
3. In the **Scripts** menu choose **daytona-usa-arcade**. A wrong or incomplete zip is named at once. The screen stays black for about 15 seconds, while the game's files are read and checked.

**Controls**

| Pad | Game |
|---|---|
| R2 or A / L2 or B | accelerate / brake (the triggers by how far they are pressed) |
| stick or d-pad left, right | steer |
| R1 / L1 | a gear up / down |
| X, Y, d-pad up, down | the four view buttons |
| R3 (right stick pressed) | the racing line on or off |
| Start | start. No coins are needed |

**The menu**

| Line | What it does |
|---|---|
| Video | *FPS Counter*; *Gamma*: as in MAME, off, or in between; *Draw Distance*: how far the scenery is drawn; *Widescreen (trial)*: a wider view, unfinished; *Speed*: the original's 57.5 pictures a second, or 60Hz: smoother on a 60 Hz screen, the game runs 4% faster, music and sounds keep their speed; *Racing Line*: a band on the road, green where nothing has to be done, and by yellow and orange to red, the harder you have to brake for the bend ahead. It costs a little speed in the busiest places |
| Cheats | *Infinite Time* |
| Savestate Slot, Save state, Restore state | as in the Dreamcast version. Restoring takes about 10 seconds |
| Region | USA (miles, the default), Japan (kilometres), Export. A change starts the game again |
| CPU Clock, Pause, Reset | as in the Dreamcast version |

Save states are kept in `savestates/Arcade`, records and settings in `games/daytona/arcade/save`.

**Good to know**

- The arcade board makes 57.5 pictures a second, not 60, and so does this. On a 60 Hz screen a few pictures a second are shown twice: if you notice it, try *Speed: 60Hz* in the Video menu.
- The FPS Counter's yellow line is the time between the pictures: flat is smooth, a red dot is a late picture.
- The shadows under other cars flicker now and then. The original does that too.
- One cabinet only: linked play is not supported yet.
- If it does not start, look at `games/daytona/arcade/log.txt`.
