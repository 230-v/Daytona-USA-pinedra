#!/bin/sh
# pgo.sh record|merge: the MiSTer build by a profile recorded on the MiSTer: PGO=gen ./build_arm.sh, copied to out/pgo/gen.mister; "record" plays the demonstrations and menus and a race by the
# planned driver (DAY_AI) with it; "merge" makes port/mister.profdata, which build_arm.sh goes by
cd "$(dirname "$0")"; M=../game/tools/m
case $1 in
  record) for w in ${W:-demo race c1 c2 c4 c6 vs}; do                   # cN: a race on course N (tracks.sh); vs: two players
      $M 'rm -f /tmp/p.profraw'; A=; K="9:B"; [ $w = race ] && { A=DAY_AI=3550; K="$(cat keys_race.txt)"; }; case $w in c?) A=DAY_AI=$((3900+100*${w#c})); K=$(KEYS=1 ./tracks.sh x ${w#c});;
      vs) A="DAY_AI=3700 DC_KEYS2=99999:4:1"; K="$(tr , '\n' < keys_race.txt | awk -F: '$1<2500' | paste -sd,),2650:D,2700:D,2750:D,2850:A,3050:D,3100:D,3150:D,3250:A,3450:A,3650:A";; esac
      BUILD=out/pgo/gen.mister ./mister.sh rec_$w $A PND_MLOCK=0 LLVM_PROFILE_FILE=/tmp/p.profraw -- --vmu /tmp/dayvmu --seconds ${SECS:-240} --keys "$K" | tail -1
      $M 'cat /tmp/p.profraw; rm -f /tmp/p.profraw' > out/pgo/$w.profraw; ls -la out/pgo/$w.profraw
    done ;;
  merge) podman run --rm --security-opt label=disable -v $PWD/..:/work -w /work/dcday vo-port-arm sh -c 'cd out/pgo; llvm-profdata-16 merge -sparse -o ../../port/mister.profdata *.profraw && llvm-profdata-16 show ../../port/mister.profdata | tail -4'; ls -la port/mister.profdata ;;
esac
