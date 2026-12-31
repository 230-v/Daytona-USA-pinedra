#!/bin/sh
# type_keys.sh COURSE TYPE CARS: --keys for a single race: course 0 to 7; type 0 normal, 1 reverse, 2 mirror, 3 mirror reverse; CARS: presses to the right from 20 (1: 30 cars, 2: 40). The race's DAY_AI: 4900
cd "$(dirname "$0")"; python3 - "$@" <<'P'
import sys
c,t,e=(int(x) for x in sys.argv[1:4]); K=[k for k in open('keys_race.txt').read().strip().split(',') if int(k.split(':')[0])<2500]+['2700:A','3000:D','3100:A']; n=3300
def p(b,m=1):
    global n
    for _ in range(m): K.append('%d:%s'%(n,b)); n+=80
p('R',c); p('D',2); p('R',e); p('D'); p('R',t); p('D'); p('A'); n+=200; p('D'); n+=60; p('A'); n+=150; p('A'); n+=150; p('A'); print(','.join(K))
P
