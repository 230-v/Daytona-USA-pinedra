#!/bin/bash
# Daytona USA, the Dreamcast version, for the MiSTer, from the Scripts menu. It plays your own disc image: the .gdi and its tracks in
# games/daytona/disc. Its memory card is games/daytona/save/vmu.bin. To remove it: delete this file and the folder games/daytona.
FAT=/media/fat; D=$FAT/games/daytona
stop() { echo; echo "$*"; sleep 12; exit 1; }
[ -f "$D/run.sh" ] && [ -f "$D/daytona.mister" ] && [ -f "$D/Daytona USA.mgl" ] || stop "The game's program is missing from games/daytona."
[ -f "$FAT/pinedra/vr2core/Pinedra SPEC VR2.rbf" ] || stop "The Pinedra GPU with its SPEC VR2 core is needed. Install it first, then start this again."
pidof daytona.mister > /dev/null && stop "Daytona USA is already running."
ls "$D"/disc/*.gdi > /dev/null 2>&1 || stop "Put your disc image (the .gdi file and all its tracks) into games/daytona/disc on the SD card, then start this again."
echo "Starting Daytona USA (Dreamcast). The screen stays black for a few seconds."
# a session of its own: loading the core ends the Scripts screen, and this script with it
setsid sh "$D/run.sh" > /tmp/daytona-usa.txt 2>&1 < /dev/null &
sleep 2
