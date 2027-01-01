#!/bin/sh
# build_arm.sh [gen]: the arcade program for the MiSTer, arcday/build/daytonaarc.mister, in the container vo-arcade (arcday/Containerfile). No game files: the three processors' programs are translated on the MiSTer from the player's
# own ROMs (model2/i960_jit.cpp, tgp_jit.cpp, snd68k.cpp). gen: daytonaarc_gen, which records the profile (arcday/daytona.profdata, text) that the normal build is made by
set -e
cd "$(dirname "$0")/.."
[ "$IN_BOX" ] || exec podman run --rm --network none --security-opt label=disable -e IN_BOX=1 -e ENGINE -e LC_ALL=C -v "$PWD:/w" -w /w "${BOX:-vo-arcade}" sh arcday/build_arm.sh "$@"
R=${ENGINE:-arcday/engine}; O=arcday/build/arcade${1:+_$1}; B=$O/patched; rm -rf $O; mkdir -p $B; export ENGINE=$R
# the engine's files that are changed for the MiSTer: copies in $B
python3 model2/sound_fast.py $B
cp model2/limiter.h $B/
python3 model2/geo_ring.py $R/src/runtime/geo.cpp $B/geo.cpp
python3 arcday/racing_line.py $B/geo.cpp
python3 model2/tgp_any.py $R/src/runtime/m2_tgp_board.cpp $B/m2_tgp_board.cpp
python3 model2/sound_step.py $R/src/runtime/game_loop.cpp $B/game_loop.cpp
case $1 in gen) P=-fprofile-generate ;; *) llvm-profdata-19 merge -o $O/prof arcday/daytona.proftext; P="-fprofile-use=$O/prof" ;; esac
C="$P -Wno-everything --target=arm-linux-gnueabihf -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -O2 -fno-fast-math -ffp-contract=off -I$B -I$B/ymfm -I$R -I$R/src -I$R/src/runtime -I$R/extern/softfloat/source/include -I$R/cmake/softfloat-portable -I$R/extern/softfloat/source/8086-SSE -Igame/port/arm/include -include arcday/romset.h -DM2_FAST_GEN=1 -DM2_FAST_BUS=1 -DM2_FAST_TGP=1 -DM2_FAST_CPU=1 -DM2_FAST_GEO=1 -DSOFTFLOAT_FAST_INT64"
{ for f in $(sed -n 's/.*{SOFTFLOAT_DIR}\/source\/\(.*\.c\).*/\1/p' $R/cmake/softfloat_sources.cmake); do echo "clang-19 $C -DSOFTFLOAT_ROUND_ODD -DINLINE_LEVEL=5 -DSOFTFLOAT_FAST_DIV32TO16 -DSOFTFLOAT_FAST_DIV64TO32 -c $R/extern/softfloat/source/$f -o $O/sf_$(basename $f .c).o"; done
  echo "clang-19 $C -c game/port/runtime/pnd_dev.c -o $O/live_dev.o"; echo "clang-19 $C -fsigned-char -c game/port/arm/sdl_shim.c -o $O/live_shim.o"
  for f in $(ls $R/src/runtime/*.cpp | grep -v '/raster.cpp\|/multipcm.cpp\|/sound_board.cpp\|/geo.cpp\|/game_loop.cpp\|/m2_tgp_board.cpp') $B/*.cpp $B/ymfm/*.cpp $R/src/i960/*.cpp $R/src/m68k/*.cpp $R/src/trace/*.cpp model2/*.cpp arcday/live.cpp; do echo "clang++-19 -std=c++20 $C -c $f -o $O/$(basename $(dirname $f))_$(basename $f .cpp).o"; done; } > $O/jobs
xargs -P "$(nproc)" -I{} sh -c '{} || exit 255' < $O/jobs
N=arcday/build/daytonaarc.mister; X=; [ "$1" = gen ] && N=arcday/build/daytonaarc_gen && X="-Wl,-u,__llvm_profile_runtime $(find /pgo -name 'libclang_rt.profile*.a')"
clang++-19 --target=arm-linux-gnueabihf -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -fuse-ld=lld $(ls $O/*.o) $X -o $N -static -static-libstdc++ -lpthread -lm -Wl,--build-id=none -s
ls -la $N; sha256sum $N
