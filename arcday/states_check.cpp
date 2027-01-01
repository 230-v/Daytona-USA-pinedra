// states_check.cpp: vr2_states.h on saved pictures (shots/*.ta), tests only: the states before and after, the time, and whether every dot is still covered by the same polygon last
#include "../model2/vr2_states.h"
#include <chrono>
#include <cstdio>
#include <string>
#include <array>
static void paint(const std::vector<uint32_t> &t, std::vector<uint64_t> &d) { d.assign(320 * 240, 0); size_t i = 0; float x[3], y[3]; uint64_t id = 0; int n = 0;
    while (i + 8 <= t.size() && t[i] >> 29) { if (t[i] >> 29 == 4) { id = 1469598103934665603ull; size_t j = i; do { for (int k = 0; k < 8; k++) id = (id ^ t[j + k]) * 1099511628211ull; j += 8; } while (t[j] >> 29 == 7); n = 0; i += 8; continue; }
        x[n % 3] = reinterpret_cast<const float &>(t[i + 1]) / 2, y[n % 3] = reinterpret_cast<const float &>(t[i + 2]) / 2; n++; i += 8; if (n < 3) continue;
        const float A = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]); if (!(A != 0)) continue; const int a = int(std::max(0.f, std::min({x[0], x[1], x[2]}))), b = int(std::min(319.f, std::max({x[0], x[1], x[2]}))), c = int(std::max(0.f, std::min({y[0], y[1], y[2]}))), e = int(std::min(239.f, std::max({y[0], y[1], y[2]})));
        for (int v = c; v <= e; v++) for (int u = a; u <= b; u++) { const float p = u + .5f, q = v + .5f, r = ((p - x[0]) * (y[2] - y[0]) - (q - y[0]) * (x[2] - x[0])) / A, s = ((x[1] - x[0]) * (q - y[0]) - (y[1] - y[0]) * (p - x[0])) / A; if (r >= 0 && s >= 0 && r + s <= 1) d[size_t(v * 320 + u)] = id; } } }
static std::vector<uint32_t> all(const std::string &n) { std::vector<uint32_t> t; if (FILE *i = std::fopen(n.c_str(), "rb")) { std::fseek(i, 0, SEEK_END); t.resize(size_t(std::ftell(i)) / 4); std::rewind(i); if (std::fread(t.data(), 4, t.size(), i) != t.size()) t.clear(); std::fclose(i); } return t; }
int main(int c, char **v) {
    // -pair OLD NEW FIRST LAST: two folders of regroup_check's lists
    if (c == 6 && v[1][0] == '-') { int n = 0, w = 0, dots = 0; for (int f = std::atoi(v[4]); f <= std::atoi(v[5]); f++) { char q[32]; std::snprintf(q, sizeof q, "/%05d.ta", f); const auto o = all(std::string(v[2]) + q), t = all(std::string(v[3]) + q); std::vector<uint64_t> p, r; paint(o, p), paint(t, r); int d = 0; for (size_t j = 0; j < p.size(); j++) d += p[j] != r[j]; n++, w += d > 0, dots += d; } std::printf("%d pairs, %d painted otherwise, %d dots\n", n, w, dots); return 0; } rt::FewerStates f; int over = 0, left = 0, bad = 0, n = 0; uint32_t most = 0, most2 = 0, part = 0; double slow = 0;
    for (int k = 1; k < c; k++) { FILE *i = std::fopen(v[k], "rb"); if (!i) continue; std::fseek(i, 0, SEEK_END); std::vector<uint32_t> t(size_t(std::ftell(i)) / 4); std::rewind(i); if (std::fread(t.data(), 4, t.size(), i) != t.size()) t.clear(); std::fclose(i); auto o = t; const uint32_t was = rt::FewerStates::count(o); const auto a = std::chrono::steady_clock::now(); f.look(t, was); slow = std::max(slow, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
        n++; over += f.before > 2048; left += rt::FewerStates::count(t) > 2048; most = std::max(most, f.before), most2 = std::max(most2, rt::FewerStates::count(t)), part = std::max(part, f.read); if (t != o) { std::vector<uint64_t> p, q; paint(o, p), paint(t, q); int w = 0; for (size_t j = 0; j < p.size(); j++) w += p[j] != q[j]; bad += w > 0; } }
    std::printf("%d pictures, %d over the limit before (most %u), %d after (most %u), %d painted otherwise, %u polygons read at most, %.2f ms at most\n", n, over, most, left, most2, bad, part, slow); }
