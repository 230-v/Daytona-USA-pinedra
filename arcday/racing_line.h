// racing_line.h: the best way round painted on the road (the menu's "Racing Line"): arrows along a recorded lap, green: full speed, yellow: lift, red: brake, for the speed the car has now.
// The laps: racing_lines.h; or line_COURSE.txt in a folder (LINES_DIR), written by line.cpp: x height z, speed, the road's tilt to the side
#pragma once
#include "daytona.h"
#include "racing_lines.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
namespace rt { struct GeoCamera { float m[12], fx, fy; }; extern GeoCamera geo_cameras[512]; extern int geo_cameras_n; }      // all matrices of a picture, with the lens at that time (racing_line.py)
namespace daytona {
struct LineQuad { float x[4], y[4], w[4]; uint32_t c; };     // on the 640 x 480 screen, w: 1/distance; the corners in the order of a strip
class RacingLine {
    struct P { float x, h, z, v, tilt, tx, tz, go; }; std::vector<P> p; int course = -2; size_t at = 0; std::string dir;
    const P &q(size_t i) const { return p[i % p.size()]; }
public:
    explicit RacingLine(std::string d) : dir(std::move(d)) {}
    bool open(int k) {
        if (k == course) return !p.empty(); course = k; p.clear(); at = 0; const char *n = table(k); if (!n) return false; if (dir.empty()) { auto take = [&](const auto &l) { for (const auto &a : l) p.push_back({a[0] / 100.0f, a[1] / 100.0f, a[2] / 100.0f, float(a[3]), a[4] / 1000.0f, 0, 0, 0}); }; k == 0 ? take(LAP_race_basic) : k == 1 ? take(LAP_course_expert) : take(LAP_course_advanced); }
        else { FILE *f = std::fopen((dir + "/line_" + n + ".txt").c_str(), "r"); if (!f) return false;
        P a{}; while (std::fscanf(f, "%f %f %f %f %f", &a.x, &a.h, &a.z, &a.v, &a.tilt) == 5) p.push_back(a); std::fclose(f); }
        const size_t N = p.size(); if (N < 20) { p.clear(); return false; }
        for (size_t i = 0; i < N; i++) { const P &b = q(i + N - 1), &c = q(i + 1); const float L = std::hypot(c.x - b.x, c.z - b.z) + 1e-6f; p[i].tx = (c.x - b.x) / L, p[i].tz = (c.z - b.z) / L; }
        // the highest speed at each place from which the places after it can still be reached at theirs: backwards, twice round
        for (auto &e : p) e.go = e.v * 1.08f; for (size_t i = 2 * N; i-- > 0;) { P &e = p[i % N]; const P &c = q(i + 1); const float d = std::hypot(c.x - e.x, c.z - e.z); e.go = std::min(e.go, std::sqrt(c.go * c.go + 2 * BRAKE * d)); } return true;
    }
    static constexpr float BRAKE = 170, WIDE = 0.75f, FAR = 150;
    // the picture's camera: the matrix that puts the player's car closest to the eye
    static const rt::GeoCamera *camera(const float *car) {
        const rt::GeoCamera *best = nullptr; float least = 16; for (int j = 0; j < rt::geo_cameras_n; j++) { const rt::GeoCamera &k = rt::geo_cameras[j]; const float *m = k.m; float t[3], d = 0, n = 0; for (int i = 0; i < 3; i++) t[i] = car[0] * m[i] + car[1] * m[3 + i] + car[2] * m[6 + i] + m[9 + i], d += t[i] * t[i], n += m[3 * i] * m[3 * i]; if (std::fabs(n - 1) > 0.02f || std::hypot(m[9], m[11]) < 3 || t[2] < -6) continue; d = std::sqrt(d); if (d < least) least = d, best = &k; } return best;
    }
    // ox, oy: the middle of the view on the board's 496 x 384; margin: the wider view's
    template <class Board> void make(Board &b, int k, float ox, float oy, float margin, std::vector<LineQuad> &out) {
        out.clear(); if (!open(k)) return; float car[3]; for (int i = 0; i < 3; i++) { const uint32_t w = b.read_dword(0x50519c + 4 * uint32_t(i)); std::memcpy(&car[i], &w, 4); } const float speed = float(b.read_dword(0x505198) & 0xffff);
        const rt::GeoCamera *c = camera(car); if (!c) return; const size_t N = p.size(); float d = 1e9f; auto near = [&](size_t i) { const float x = p[i].x - car[0], z = p[i].z - car[2], h = p[i].h - car[1], e = x * x + z * z + h * h; if (e < d) d = e, at = i; };
        // the place beside the car: around the one of the picture before; the whole lap only if that is not it (a new race, a state, a wrong way)
        const size_t was = at; for (size_t i = 0; i < 24; i++) near((was + N - 8 + i) % N); if (d > 400) for (size_t i = 0; i < N; i++) near(i); if (d > 3600) return;
        const float X = 640.0f / (496 + 2 * margin), Y = 1.25f; auto see = [&](float x, float h, float z, LineQuad &o, int j) { const float *m = c->m; float t[3]; for (int i = 0; i < 3; i++) t[i] = x * m[i] + h * m[3 + i] + z * m[6 + i] + m[9 + i]; if (t[2] < 1.5f) return false; o.x[j] = (ox + margin + t[0] * c->fx / t[2]) * X, o.y[j] = (oy - t[1] * c->fy / t[2]) * Y, o.w[j] = 1 / t[2]; return true; };
        float run = 0; for (size_t i = at + 1; i < at + N / 2 && run < FAR; i++) { const P &a = q(i), &e = q(i + 1); const float L = std::hypot(e.x - a.x, e.z - a.z); run += L;
            const float v = std::fabs(speed), t = std::clamp((v / a.go - 0.99f) / 0.10f, 0.0f, 1.0f), r = std::min(1.0f, 2 * t), g = std::min(1.0f, 2 - 2 * t), fade = std::min(1.0f, std::min((run + 1) / 4, (FAR - run) / 50)); if (fade <= 0) continue;
            // a band without gaps (single arrows broke up into dots far ahead and flickered), and nearby a lighter arrow on every other piece of it
            auto colour = [&](float al, float white) { auto c8 = [&](float x) { return uint32_t(x + (255 - x) * white); }; return uint32_t(al * fade) << 24 | c8(20 + 235 * r) << 16 | c8(10 + 215 * g) << 8 | c8(30); };
            auto quad = [&](const float *side, const float *on, uint32_t c) { LineQuad o; o.c = c; bool ok = true; for (int j = 0; j < 4 && ok; j++) { const float f = on[j] / L, tx = a.tx + (e.tx - a.tx) * f, tz = a.tz + (e.tz - a.tz) * f, t = a.tilt + (e.tilt - a.tilt) * f; ok = see(a.x + (e.x - a.x) * f + tz * side[j], a.h + (e.h - a.h) * f + t * side[j] + LIFT, a.z + (e.z - a.z) * f - tx * side[j], o, j); } if (ok) out.push_back(o); };
            const float S[4] = {-WIDE, WIDE, -WIDE, WIDE}, O[4] = {0, 0, L, L}; quad(S, O, colour(205, 0));
            if (run < 70 && i % 2 == 0) for (int s = -1; s <= 1; s += 2) { const float W = float(s) * WIDE * 0.8f, A[4] = {0, W, 0, W}, B[4] = {0.55f * L, 0.1f * L, 0.95f * L, 0.5f * L}; quad(A, B, colour(210 * std::min(1.0f, (70 - run) / 30), 0.6f)); } }
    }
    static constexpr float LIFT = 0.06f;
    static void words(const std::vector<LineQuad> &l, std::vector<uint32_t> &o) {
        if (l.empty()) return; auto f = [](float v) { uint32_t u; std::memcpy(&u, &v, 4); return u; }; const uint32_t h[8] = {4u << 29 | 2u << 24 | 1u << 23, 6u << 29 | 1u << 26, 4u << 29 | 5u << 26 | 2u << 22 | 1u << 20, 0, 0, 0, 0, 0}; o.insert(o.end(), h, h + 8);
        for (const auto &q : l) for (int j = 0; j < 4; j++) { const uint32_t v[8] = {7u << 29 | (j == 3 ? 1u << 28 : 0), f(q.x[j]), f(q.y[j]), f(1 / (0.975f / q.w[j] - 0.15f)), 0, 0, q.c, 0}; o.insert(o.end(), v, v + 8); }
    }
};
}
