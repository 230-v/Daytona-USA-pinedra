#!/bin/sh
# build.sh [-t] [-1]: Dreamcast Daytona for the PC: all interpreted (build/native/dcday) and translated (build/native/dcday.tr). -t: translate first; -1: only the translated one.
# Run in port/, so that the links to ../game work
cd "$(dirname "$0")/.." || exit 1
B="podman run --rm --security-opt label=disable -v $PWD:/work -w /work/dcday"
[ "$1" = "-t" ] && { $B vo-port python3 tools/10-port/von_tr.py || exit 1; shift; }
[ "$1" = "-1" ] || true; [ "$1" = "-1" ] || $B vo-port python3 tools/10-port/native_build.py
rm -f build/native/dcday.tr
$B -e PORT_TR=1 -e PORT_EXE=dcday.tr vo-port python3 tools/10-port/native_build.py
