# racing_path.py CARS OUT: a racing line from where the cars of a race drove (line_cars.cpp): along one lap of the player's car, how far to each side cars were (the road that is known to be good), and in that room
# the path that bends least. Out: x height z speed tilt, as line.cpp writes it (speed 0: racing_lines.py finds it); line_fit.cpp then lays it on the road itself
import sys, math
S = 3.0
d = [(int(a), float(b), float(c), float(e)) for a, b, c, e in (l.split() for l in open(sys.argv[1]))]
# one lap to start from: the one of any car with the least length and the least turning (no wall, no detour); from a place to the next time it comes by there
best = None
for car in range(40):
    me = [r[1:] for r in d if r[0] == car]
    for s in range(len(me) // 8, len(me) - 200, 60):
        far = False
        for i in range(s, len(me)):
            q = math.dist(me[i], me[s])
            if i > s and math.dist(me[i], me[i - 1]) > 25: break      # (put elsewhere by the game)
            if q > 150: far = True
            if far and q < 12 and i + 2 < len(me) and (me[i + 2][0] - me[i][0]) * (me[s + 2][0] - me[s][0]) + (me[i + 2][2] - me[i][2]) * (me[s + 2][2] - me[s][2]) > 0.8 * math.dist(me[i + 2], me[i]) * math.dist(me[s + 2], me[s]):      # (the same way: Expert crosses itself)
                w = sum(math.dist(a, b) for a, b in zip(me[s:i], me[s + 1:i])); turn = 0
                for a, b, c in zip(me[s:i:2], me[s + 2:i:2], me[s + 4:i:2]): turn += abs(math.atan2((b[0] - a[0]) * (c[2] - b[2]) - (b[2] - a[2]) * (c[0] - b[0]), (b[0] - a[0]) * (c[0] - b[0]) + (b[2] - a[2]) * (c[2] - b[2])))
                if w > 1000 and (best is None or w + 40 * turn < best[0]): best = (w + 40 * turn, me[s:i], car)
                break
lap = best[1]
def even(p, step):
    at = [0.0]
    for a, b in zip(p, p[1:] + p[:1]): at.append(at[-1] + math.hypot(b[0] - a[0], b[2] - a[2]))
    m, k, o = round(at[-1] / step), 0, []
    for i in range(m):
        t = at[-1] * i / m
        while at[k + 1] <= t: k += 1
        f = (t - at[k]) / max(1e-9, at[k + 1] - at[k]); o.append(tuple(x + (y - x) * f for x, y in zip(p[k], p[(k + 1) % len(p)])))
    return o
def smooth(p, n):
    N = len(p); return [tuple(sum(p[(i + j) % N][c] for j in range(-n, n + 1)) / (2 * n + 1) for c in range(3)) for i in range(N)]
ref = even(smooth(even(lap, S), 4), S)
# the cars beside each place; then the lap moves to the middle of them (the player's own has walls and corrections in it), three times
for turn in range(4):
    N = len(ref); nor = []
    for i in range(N):
        a, b = ref[i - 2], ref[(i + 2) % N]; L = math.hypot(b[0] - a[0], b[2] - a[2]); nor.append(((b[2] - a[2]) / L, -(b[0] - a[0]) / L))      # to the side: as the tilt's sign in racing_line.h
    grid = {}
    for i, p in enumerate(ref): grid.setdefault((int(p[0] // 30), int(p[2] // 30)), []).append(i)
    side = [[] for _ in ref]
    for k, x, h, z in d:
        c = None; q = 20.0
        for gx in (-1, 0, 1):
            for gz in (-1, 0, 1):
                for i in grid.get((int(x // 30) + gx, int(z // 30) + gz), ()):
                    e = math.hypot(ref[i][0] - x, ref[i][2] - z)
                    if e < q and abs(ref[i][1] - h) < 6: q, c = e, i
        if c is not None: side[c].append(((x - ref[c][0]) * nor[c][0] + (z - ref[c][2]) * nor[c][1], h))
    if turn == 3: break
    mid = []
    for i in range(N):
        u = sorted(a for j in range(-4, 5) for a in side[(i + j) % N] if abs(a[0]) < 14); mid.append(u[len(u) // 2] if u else (0, ref[i][1]))
    mid = [tuple(sum(mid[(i + j) % N][c] for j in range(-6, 7)) / 13 for c in (0, 1)) for i in range(N)]
    ref = even(smooth([(ref[i][0] + nor[i][0] * mid[i][0], mid[i][1], ref[i][2] + nor[i][1] * mid[i][0]) for i in range(N)], 2), S)
lo, hi, hh, tt = [], [], [], []
for i in range(N):
    u = sorted(a for j in range(-3, 4) for a in side[(i + j) % N]); o = [a[0] for a in u]
    # the band around the player's path without a hole wider than 3: cars beside the road do not count
    m = min(range(len(o)), key=lambda j: abs(o[j])) if o else 0; a = b = m
    while o and a > 0 and o[a] - o[a - 1] < 3: a -= 1
    while o and b + 1 < len(o) and o[b + 1] - o[b] < 3: b += 1
    u = u[a:b + 1]; n = len(u); l, r = (u[n // 33][0], u[n - 1 - n // 33][0]) if n else (0, 0); l, r = max(l, -11.0), min(r, 11.0)
    m = (l + r) / 2; lo.append(min(l + 0.7, m - 0.8)); hi.append(max(r - 0.7, m + 0.8))
    u = [a for a in u if abs(a[0]) < 9] or [(0, ref[i][1])]; mx = sum(a[0] for a in u) / len(u); mh = sum(a[1] for a in u) / len(u); v = sum((a[0] - mx) ** 2 for a in u); t = sum((a[0] - mx) * (a[1] - mh) for a in u) / v if v > 10 else 0; tt.append(t); hh.append(mh - t * mx)
def mean(a, n): return [sum(a[(i + j) % N] for j in range(-n, n + 1)) / (2 * n + 1) for i in range(N)]
lo = mean([max(lo[(i + j) % N] for j in range(-3, 4)) for i in range(N)], 3); hi = mean([min(hi[(i + j) % N] for j in range(-3, 4)) for i in range(N)], 3)
for i in range(N):
    if lo[i] > hi[i]: lo[i] = hi[i] = (lo[i] + hi[i]) / 2
hh, tt = mean(hh, 2), mean(tt, 4)
# the least bending: each place goes to where the curve through its neighbours at some distance is smoothest; far neighbours first, then near ones
u = [(a + b) / 2 for a, b in zip(lo, hi)]
def at(i, v): return ref[i][0] + nor[i][0] * v, ref[i][2] + nor[i][1] * v
for h, n in ((32, 300), (16, 400), (8, 600), (4, 800), (2, 400), (1, 200)):
    for _ in range(n):
        p = [at(i, u[i]) for i in range(N)]; w = list(u)
        for i in range(N):
            a, b, c, e = p[i - 2 * h], p[i - h], p[(i + h) % N], p[(i + 2 * h) % N]
            x = (4 * (b[0] + c[0]) - a[0] - e[0]) / 6 - p[i][0]; z = (4 * (b[1] + c[1]) - a[1] - e[1]) / 6 - p[i][1]; w[i] = min(hi[i], max(lo[i], u[i] + 0.6 * (x * nor[i][0] + z * nor[i][1])))
        u = w
with open(sys.argv[2], "w") as f:
    o = []
    for i in range(N): x, z = at(i, u[i]); o.append((x, hh[i] + tt[i] * u[i], z, tt[i]))
    for x, h, z, t in o: f.write("%.3f %.3f %.3f 0 %.4f\n" % (x, h, z, t))
bend = []
for i in range(N):
    a, b, c = o[i - 6], o[i], o[(i + 6) % N]; bend.append(abs(math.atan2((b[0] - a[0]) * (c[2] - b[2]) - (b[2] - a[2]) * (c[0] - b[0]), (b[0] - a[0]) * (c[0] - b[0]) + (b[2] - a[2]) * (c[2] - b[2]))) / 18)
print("%s: %d places, room %.1f to %.1f wide (half of it %.1f), tightest bend %.0f" % (sys.argv[1], N, min(b - a for a, b in zip(lo, hi)), max(b - a for a, b in zip(lo, hi)), sorted(b - a for a, b in zip(lo, hi))[N // 2], 1 / max(bend)))
