#!/bin/sh
# package.sh VERSION: from the built program, daytona-usa-mister-VERSION.zip, as it goes onto the SD card, and daytonausa-mister-VERSION.tar.gz (the program alone, for Pinedra Collection). No game files, no Pinedra files
set -e
export LC_ALL=C TZ=UTC; umask 022
cd "$(dirname "$0")/.."; O=$PWD; N=${1:?a version}; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; V=$T/zip/games/daytona; C=$T/tar
A=dcday/build/native/dcday.mister; [ -f $A ] || { echo "not built yet: make.sh first"; exit 1; }
lic() { cp LICENSE "$1/LICENSE.txt"; cp LICENSE.LESSER "$1/LICENSE.LESSER.txt"; cp game/port/third_party/sa_numeric/NOTICE.md "$1/NOTICE-sa_numeric.md"; }
mkdir -p $T/zip/Scripts $V/disc $C/dc
cp $A $V/daytona.mister; cp dcday/mister/run.sh "dcday/mister/Daytona USA.mgl" dcday/osd.txt game/mister/osd_put.py $V/; cp dcday/mister/PLAY.md $V/README.md; lic $V; cp dcday/mister/daytona-usa.sh $T/zip/Scripts/
echo "Put your own disc image here: the .gdi file and all its tracks." > "$V/disc/PUT YOUR DISC IMAGE HERE.txt"
echo "$N" > $V/VERSION; cp $A $C/dc/daytona.mister; lic $C
find $T -type f -exec chmod 644 {} +; chmod 755 $T/zip/Scripts/* $V/run.sh $V/daytona.mister $C/dc/daytona.mister
find $T -exec touch -d '2026-12-31 00:00:00' {} +
rm -f "$O/daytona-usa-mister-$N.zip" "$O/daytonausa-mister-$N.tar.gz"
(cd $T/zip; find Scripts games | sort | zip -q -X -9 "$O/daytona-usa-mister-$N.zip" -@)
tar --sort=name --owner=0 --group=0 --numeric-owner -C $C -cf - . | gzip -9n > "$O/daytonausa-mister-$N.tar.gz"
sha256sum $A "daytona-usa-mister-$N.zip" "daytonausa-mister-$N.tar.gz"
