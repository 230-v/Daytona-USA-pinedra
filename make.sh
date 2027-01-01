#!/bin/sh
# make.sh [VERSION]: both programs (Dreamcast and arcade) from this source, and the two files of a release: daytona-usa-mister-VERSION.zip (for the SD card) and daytonausa-mister-VERSION.tar.gz (for Pinedra Collection)
# No game files are needed: the programs hold nothing of the games. Linux with podman and zip; the first time it makes the build containers (Debian's packages are fetched).
set -e
cd "$(dirname "$0")"
podman image exists vo-port || podman build -t vo-port game/port
podman image exists vo-port-arm || podman build -t vo-port-arm game/port/arm
podman image exists vo-arcade || podman build -t vo-arcade arcday
dcday/build_arm.sh -t
arcday/build_arm.sh
dcday/package.sh "${1:-test}"
