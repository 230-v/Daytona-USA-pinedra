#!/bin/bash
# Daytona USA, the arcade version, for the MiSTer, from the Scripts menu. It plays your own ROM set: MAME's daytona.zip in games/daytona/arcade.
# Settings and records are in games/daytona/arcade/save. To remove it: delete this file and the folder games/daytona/arcade.
FAT=/media/fat; D=$FAT/games/daytona/arcade
stop() { echo; echo "$*"; sleep 12; exit 1; }
[ -f "$D/run.sh" ] && [ -f "$D/daytonaarc.mister" ] && [ -f "$D/Daytona USA (Arcade).mgl" ] || stop "The game's program is missing from games/daytona/arcade."
[ -f "$FAT/pinedra/vr2core/Pinedra SPEC VR2.rbf" ] || stop "The Pinedra GPU with its SPEC VR2 core is needed. Install it first, then start this again."
pidof daytonaarc.mister > /dev/null && stop "Daytona USA is already running."
Z=$D/daytona.zip; [ -f "$Z" ] || Z=$(ls "$D"/*.zip 2> /dev/null | head -n 1)
[ -f "$Z" ] || stop "Put MAME's daytona.zip into games/daytona/arcade on the SD card, then start this again."
"$D/daytonaarc.mister" --check "$Z" > /tmp/daytonaarc_check || { head -n 6 /tmp/daytonaarc_check; stop "This zip is not the set the game needs: Daytona USA (Japan, Revision A), daytona.zip in a current MAME."; }
echo "Starting Daytona USA (arcade). The screen stays black for about 15 seconds."
echo "Start: start (no coins needed). Stick: steer. R2 or A: go. L2 or B: brake. L1, R1: gears."
# a session of its own: loading the core ends the Scripts screen, and this script with it
setsid sh "$D/run.sh" > /tmp/daytonaarc.txt 2>&1 < /dev/null &
sleep 3
