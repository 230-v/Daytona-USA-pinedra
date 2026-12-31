# Playing Daytona USA on the MiSTer

The Dreamcast game, US release. No game files are included.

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
