// line.cpp: a course's racing line for the trial of 2027-01-01: the leading rival's second way round with its speed, and the road's tilt from all cars' places: line IMAGES NVRAM SCRIPT OUT
// OUT: a line for each place: x height z, speed (as the game shows it, km/h), tilt (height for each unit to the right)
#define private public
#include "runtime/game_loop.h"
#undef private
#include "daytona.h"
#include "tools/common/input_script.h"
#include "tools/common/nvram.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
struct P { double x, h, z; };
int main(int, char **v) {
    auto g = std::make_unique<rt::GameLoop>(v[1]); tools::load_nvram(*g, v[2]); g->board().video().set_external_3d(true); tools::Script s; s.load(v[3]); uint32_t most = 0;
    auto at = [&](int k) { const uint32_t a = 0x50519c + 0x300 * uint32_t(k); auto f = [&](uint32_t b) { const uint32_t w = g->board().read_dword(b); float x; std::memcpy(&x, &w, 4); return double(x); }; return P{f(a), f(a + 4), f(a + 8)}; };
    auto far = [](const P &a, const P &b) { return std::hypot(a.x - b.x, a.z - b.z); };
    bool closed = false; std::vector<std::vector<P>> all; int lead = 0, n = 0; std::vector<P> first;
    for (int f = 0; f < 30000; f++) { auto p = g->run_frame_sound_packet(s.at(g->board().frame())); g->board().io().drive_commands.clear(); if (daytona::hold(g->board(), most) != daytona::RACE) continue; n++; std::vector<P> now; for (int k = 0; k < 41; k++) now.push_back(at(k)); if (n == 60) first = now;
        if (n == 400) for (int k = 1; k < 41; k++) { const double d = far(now[size_t(k)], first[size_t(k)]); if (!(d > 20 && d < 2000 && std::fabs(now[size_t(k)].x) < 3000)) break; lead = k; }
        all.push_back(now); if (n > 1500 && lead) { int laps = 0; static size_t done = 0; (void)done; if (n % 200 == 0) { const P a = all[1200][size_t(lead)]; bool out = false; for (size_t i = 1200; i < all.size(); i++) { const double d = far(all[i][size_t(lead)], a); if (d > 200) out = true; else if (out && d < 8) laps++, out = false; } if (laps && closed) break; closed = laps > 0; } } }
    if (!lead) { std::printf("no leader\n"); return 1; }
    const P a = all[1200][size_t(lead)]; size_t b = 1200; bool out = false; double best = 1e9; size_t end = 0; for (size_t i = b; i < all.size(); i++) { const double d = far(all[i][size_t(lead)], a); if (d > 200) out = true; if (out && d < 12) { if (d < best) best = d, end = i; } else if (out && best < 12) break; } if (end <= b || end + 4 > all.size()) { std::printf("no whole lap in %zu pictures, leader %d\n", all.size(), lead); std::printf("start %.0f %.0f, end %zu, best %.1f\n", a.x, a.z, end, best); for (size_t i = b; i < all.size(); i += 100) std::printf(" %zu:%.0f", i, far(all[i][size_t(lead)], a)); std::printf("\n"); return 1; } std::printf("leader %d, a lap of %zu pictures, ends %.1f apart\n", lead, end - b, best);
    struct R { P p; double v, tilt; }; std::vector<R> r; double len = 0; for (size_t i = b; i < end; i++) { const P q = all[i][size_t(lead)]; const double v1 = far(all[i + 3][size_t(lead)], all[i - 3][size_t(lead)]) / 6 / 0.0043; if (r.empty() || far(q, r.back().p) >= 2.5) { if (!r.empty()) len += far(q, r.back().p); r.push_back({q, v1, 0}); } }
    const int M = int(r.size()); auto w = [&](int i) { return size_t(((i % M) + M) % M); };
    // smoothed: a lap's places, heights and speeds over some neighbours
    { auto c = r; for (int i = 0; i < M; i++) { P m{}; double sp = 0; for (int k = -3; k <= 3; k++) { const auto &q = c[w(i + k)]; m.x += q.p.x / 7, m.h += q.p.h / 7, m.z += q.p.z / 7, sp += q.v / 7; } r[size_t(i)].p = m, r[size_t(i)].v = sp; } }
    double lo = 1e9, hi = 0; std::vector<double> t(static_cast<size_t>(M)); for (int i = 0; i < M; i++) { const P q = r[size_t(i)].p, e = r[w(i + 2)].p, d = r[w(i - 2)].p; const double L = far(e, d), tx = (e.x - d.x) / L, tz = (e.z - d.z) / L, up = (e.h - d.h) / L; double sxx = 0, sxy = 0; for (size_t k = 400; k < all.size(); k += 2) for (int j = 0; j <= lead; j++) { const P &o = all[k][size_t(j)]; const double dx = o.x - q.x, dz = o.z - q.z; if (std::fabs(dx) > 14 || std::fabs(dz) > 14) continue; const double ahead = dx * tx + dz * tz, side = dx * tz - dz * tx, h = o.h - q.h - up * ahead; if (std::fabs(ahead) > 3 || std::fabs(side) > 10 || std::fabs(h) > 8) continue; sxx += side * side, sxy += side * h; } t[size_t(i)] = sxx > 4 ? sxy / sxx : 0; lo = std::min(lo, r[size_t(i)].v), hi = std::max(hi, r[size_t(i)].v); }
    FILE *o = std::fopen(v[4], "w"); double tm = 0; for (int i = 0; i < M; i++) { double k = 0; for (int j = -4; j <= 4; j++) k += t[w(i + j)] / 9; tm = std::max(tm, std::fabs(k)); std::fprintf(o, "%.3f %.3f %.3f %.1f %.4f\n", r[size_t(i)].p.x, r[size_t(i)].p.h, r[size_t(i)].p.z, r[size_t(i)].v, k); } std::fclose(o); std::printf("%d places, %.0f long, speeds %.0f to %.0f, steepest tilt %.2f\n", M, len, lo, hi, tm);
}
