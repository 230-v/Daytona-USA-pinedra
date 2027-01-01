# racing_lines.py FOLDER OUT: line.cpp's recorded laps as a C++ table: a place every 3 units, x, height, z in hundredths, speed in km/h, tilt in thousandths
import sys, math
out = ["// racing_lines.h: made by racing_lines.py: a lap of each course as it was driven in a race (line.cpp): x, height, z in hundredths, speed, the road's tilt in thousandths", "#pragma once", "#include <cstdint>", "namespace daytona {"]
for n in ("race_basic", "course_advanced", "course_expert"):
    r = [list(map(float, l.split())) for l in open("%s/line_%s.txt" % (sys.argv[1], n))]
    at = [0.0]
    for a, b in zip(r, r[1:] + r[:1]): at.append(at[-1] + math.hypot(b[0] - a[0], b[2] - a[2]))
    m, k, e = round(at[-1] / 3), 0, []
    for i in range(m):
        d = at[-1] * i / m
        while at[k + 1] <= d: k += 1
        f = (d - at[k]) / (at[k + 1] - at[k]); e.append([a + (b - a) * f for a, b in zip(r[k], r[(k + 1) % len(r)])])
    r = e
    out.append("inline const int32_t LAP_%s[][5] = {" % n + ",".join("{%d,%d,%d,%d,%d}" % (round(a * 100), round(b * 100), round(c * 100), round(v), round(t * 1000)) for a, b, c, v, t in r) + "};")
out.append("}")
open(sys.argv[2], "w").write("\n".join(out) + "\n")
