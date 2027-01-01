# racing_lines.py LINES DRIVES OUT: line.cpp's recorded laps (on the road's height: line_fit.cpp) as a C++ table: a place every 3 units, x, height, z in hundredths, the speed the place can be taken at in km/h
# (400: any), tilt in thousandths. That speed is not the recorded rival's (they are far slower than a player): it is the highest one that played races (line_drive.cpp, NAME*.pos in DRIVES) went through there
# with and kept for the next second, or, in bends no race took well, what the tyres hold on a flat road (GRIP, from the same races)
import sys, math, glob
GRIP, TOP = 58.0, 336.0
out = ["// racing_lines.h: made by racing_lines.py: a lap of each course as it was driven in a race (line.cpp), on the height of the road there (line_fit.cpp): x, height, z in hundredths, the speed the place can be taken at (400: any), the road's tilt in thousandths", "#pragma once", "#include <cstdint>", "namespace daytona {"]
def places(r):
    at = [0.0]
    for a, b in zip(r, r[1:] + r[:1]): at.append(at[-1] + math.hypot(b[0] - a[0], b[2] - a[2]))
    m, k, e = round(at[-1] / 3), 0, []
    for i in range(m):
        d = at[-1] * i / m
        while at[k + 1] <= d: k += 1
        f = (d - at[k]) / (at[k + 1] - at[k]); e.append([a + (b - a) * f for a, b in zip(r[k], r[(k + 1) % len(r)])])
    return e
def limits(e, drives):
    N = len(e); seen = [0.0] * N
    for name in drives:
        d = [list(map(float, l.split())) for l in open(name)]; i = None; way = []
        for _, x, h, z, v in d:
            b = min(range(N) if i is None else [(i + j) % N for j in range(-8, 16)], key=lambda q: (e[q][0] - x) ** 2 + (e[q][1] - h) ** 2 + (e[q][2] - z) ** 2)
            i = b if math.dist(e[b][:3], (x, h, z)) < 40 else None; way.append((b, v, i is not None))
        for j, (b, v, near) in enumerate(way):
            if near and min(w[1] for w in way[j:j + 60]) > 0.9 * v: seen[b] = max(seen[b], v)
    bend = []
    for i in range(N):
        a, b, c = e[i - 6], e[i], e[(i + 6) % N]; x, z, p, q = b[0] - a[0], b[2] - a[2], c[0] - b[0], c[2] - b[2]; bend.append(math.atan2(x * q - z * p, x * p + z * q) / ((math.hypot(x, z) + math.hypot(p, q)) / 2))
    o = []
    for i in range(N):
        k = abs(sum(bend[(i + j) % N] for j in range(-6, 7)) / 13); v = min(400.0, 3.6 * math.sqrt(GRIP / max(k, 1e-5))); v = max(v, max(seen[(i + j) % N] for j in range(-4, 5))); o.append(400.0 if v >= TOP - 12 else v)
    return [sum(o[(i + j) % N] for j in range(-2, 3)) / 5 if o[i] < 400 else 400 for i in range(N)]
if __name__ == "__main__":
    for n in ("race_basic", "course_advanced", "course_expert"):
        r = places([list(map(float, l.split())) for l in open("%s/line_%s.txt" % (sys.argv[1], n))]); v = limits(r, sorted(glob.glob("%s/*drive_%s.pos" % (sys.argv[2], n))))
        out.append("inline const int32_t LAP_%s[][5] = {" % n + ",".join("{%d,%d,%d,%d,%d}" % (round(a[0] * 100), round(a[1] * 100), round(a[2] * 100), round(s), round(a[4] * 1000)) for a, s in zip(r, v)) + "};")
    out.append("}"); open(sys.argv[3], "w").write("\n".join(out) + "\n")
