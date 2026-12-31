#!/bin/sh
# tracks.sh PREFIX [N...]: a race by the test driver on each course (0 Three Seven Speedway, 1 Dinosaur Canyon, 2 Sea-Side Street Galaxy, 3 Desert City, 4 National Park Speedway, 5 Circuit Pixie, 6 Rin Rin Rink,
# 7 Mermaid Lake; CAR=1 Grasshopper, 2 Falcon, 3 Lightning, else the Hornet) on the MiSTer, and its pace. SECS=150. More VAR=VALUE in X="..."
cd "$(dirname "$0")"; p=$1; shift; [ "$1" ] || set -- 1 2 3 4 5 6 7
for t; do
    K=$(python3 -c "
t=$t; c=${CAR:-0}; b=[k for k in open('keys_race.txt').read().strip().split(',') if int(k.split(':')[0])<2700]; n=2830
if c: b+=['%d:A'%n]+['%d:R'%(n+150+100*i) for i in range(c)]+['%d:U'%(n+170+100*c),'%d:A'%(n+270+100*c)]; n+=400+100*c
n+=130
b+=['%d:D'%(n-200),'%d:A'%(n-130)]+['%d:R'%(n+100*i) for i in range(t)]; n+=100*t
b+=['%d:U'%(n+20),'%d:A'%(n+100),'%d:D'%(n+220)]+['%d:A'%(n+300+100*i) for i in range(8)]; print(','.join(b))")
    [ "$KEYS" ] && { echo "$K"; exit; }     # (pgo.sh)
    timeout 300 ./mister.sh $p$t PND_STATS=1000000 DAY_AI=$((3900+100*t+(${CAR:-0}?400+100*${CAR:-0}:0))) PND_EVLOG=shots/ev.bin $X -- $ARGS --seconds ${SECS:-150} --keys "$K" > /dev/null
    ../game/tools/m 'cat /media/fat/games/daytona/shots/ev.bin' > out/$p$t.ev
    echo "== course $t"; python3 pace.py $p$t $((4100+100*t+(${CAR:-0}?400+100*${CAR:-0}:0))) 999999 | cut -c1-240; grep day_ai out/$p$t.log | tail -1 | cut -c1-110; grep von_mips: out/$p$t.log | cut -c1-120
done
