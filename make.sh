#!/bin/sh
# make.sh [VERSION]: the program from this source, and the two files of a release: daytona-usa-mister-VERSION.zip (for the SD card) and daytonausa-mister-VERSION.tar.gz (for Pinedra Collection)
# No game files are needed: the program holds nothing of the game. Linux with podman and zip; the first time it makes the build containers (Debian's packages are fetched).
set -e
cd "$(dirname "$0")"
podman image exists vo-port || podman build -t vo-port game/port
podman image exists vo-port-arm || podman build -t vo-port-arm game/port/arm
dcday/build_arm.sh -t
dcday/package.sh "${1:-test}"
