// counter.h: the frame rate panel of a Model 2 program, in the look of our other ports' one (game/port/runtime/pnd_hud.c: its font, its colours, its place): the rate, a picture's time, the game's processor time, the longest
// time of the last 64 pictures, and their times as a line (flat: even; a red dot: half a picture late or more). Knows no game. The words go into the picture's translucent list (Vr2Scene::glass)
#pragma once
#include "../game/port/runtime/hud_font.h"
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
namespace rt {
// when the pictures went to the core (written by the lists' processor)
struct Pace { static constexpr unsigned N = 64; std::atomic<float> ms[N] = {}; std::atomic<unsigned> n{0}; std::atomic<float> cpu{0}; double last = 0; void add(double now) { const double d = last > 0 && now > last && now - last < 1000 ? now - last : 0; last = now; const unsigned k = n; ms[k % N] = float(d); n = k + 1; } };
inline Pace pace;
class Counter {
    static constexpr uint32_t SOLID = 252; std::vector<uint32_t> *o_ = nullptr; float fps_ = 0, ms_ = 0, cpu_ = 0, most_ = 0, sum_cpu_ = 0; int at_ = 0;
    static uint32_t f(float v) { uint32_t u; std::memcpy(&u, &v, 4); return u; }
    void head(bool tex, uint32_t c) { const uint32_t w[8] = {5u << 29 | 2u << 24 | 1u << 23 | (tex ? 9u : 0), 7u << 29 | 1u << 26 | (tex ? 1u << 25 | 1u << 22 : 0), 4u << 29 | 5u << 26 | 2u << 22 | 1u << 20 | (tex ? 1u << 13 | 3u << 6 | 5u << 3 | 5u : 0), tex ? 2u << 27 | 1u << 26 | FONT >> 3 : 0, c, 0, 0, 0}; o_->insert(o_->end(), w, w + 8); }
    void sprite(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1) { const uint32_t z = f(3e7f); auto uv = [](float u, float v) { return (f(u) & 0xffff0000u) | f(v) >> 16; }; const uint32_t w[16] = {7u << 29 | 1u << 28, f(x0), f(y0), z, f(x1), f(y0), z, f(x1), f(y1), z, f(x0), f(y1), 0, uv(u0, v0), uv(u1, v0), uv(u1, v1)}; o_->insert(o_->end(), w, w + 16); }
    void box(float x0, float y0, float x1, float y1) { sprite(x0, y0, x1, y1, 0, 0, 0, 0); }
    static float width(float s, const char *t) { float x = 0; for (; *t; t++) x += hud_glyph[*t - 32].adv * s; return x; }
    float text(float x, float base, float s, const char *t) { const float y = base - HUD_FONT_ASCENT * s; for (; *t; t++) { const auto &g = hud_glyph[*t - 32]; if (g.w && g.h) sprite(x + g.xo * s, y + g.yo * s, x + (g.xo + g.w) * s, y + (g.yo + g.h) * s, g.x / 256.0f, g.y / 256.0f, (g.x + g.w) / 256.0f, (g.y + g.h) / 256.0f); x += g.adv * s; } return x; }
public:
    static constexpr uint32_t FONT = 0x80000;          // the font's place in the texture memory (vr2_out.h: nothing else below its LAYERS but the background's words)
    static std::vector<uint16_t> font() { std::vector<uint8_t> p; for (size_t i = 0; i + 1 < sizeof hud_font_rle; i += 2) p.insert(p.end(), hud_font_rle[i], hud_font_rle[i + 1]); p.resize(65536); for (uint32_t y = SOLID; y < 256; y++) std::memset(&p[y * 256 + SOLID], 255, 256 - SOLID); std::vector<uint16_t> t(65536); for (size_t i = 0; i < t.size(); i++) t[i] = uint16_t((p[i] >> 4) << 12 | 0xfff); return t; }
    void draw(std::vector<uint32_t> &out) {
        o_ = &out; const unsigned n = pace.n, K = Pace::N; float v[Pace::N], all = 0, most = 0; int have = 0; for (unsigned i = 0; i < K; i++) { v[i] = pace.ms[(n + i) % K]; if (v[i] > 0) all += v[i], have++; most = std::max(most, v[i]); }
        sum_cpu_ += pace.cpu; if (++at_ >= 15) { ms_ = have ? all / have : 0, fps_ = ms_ > 0 ? 1000 / ms_ : 0, cpu_ = sum_cpu_ / at_, most_ = most, sum_cpu_ = 0, at_ = 0; }
        const float w = 184, h = 70, x0 = 12, y0 = 480 - 34 - h; char a[32], b[48]; head(false, 0xa00a0a0au), box(x0, y0, x0 + w, y0 + h);
        std::snprintf(a, sizeof a, "%.2f", fps_), std::snprintf(b, sizeof b, "%.1f ms", ms_); head(true, ~0u); const float x = text(x0 + 9, y0 + 26, 0.78f, a); text(x0 + w - 8 - width(0.46f, b), y0 + 26, 0.46f, b);
        head(true, 0xb0ffffffu), text(x + 3, y0 + 26, 0.42f, "fps"); std::snprintf(b, sizeof b, "CPU %.1f   max %.0f ms", cpu_, std::min(most_, 999.0f)); text(x0 + 9, y0 + 43, 0.42f, b);
        // the graph: 0 to 35 ms, the faint line a picture's own time
        const float gx = x0 + 9, gw = w - 17, gy = y0 + 48, gh = h - 52, k = gh / 34.77f, bw = gw / K; auto at = [&](float ms) { return gy + gh - std::min(ms * k, gh); }; head(false, 0x50ffffffu), box(gx, at(17.385f) - 0.5f, gx + gw, at(17.385f) + 0.5f);
        head(false, 0xfffef100u); for (unsigned i = 1; i < K; i++) { const float p = at(v[i - 1]), q = at(v[i]); box(gx + float(i) * bw, std::min(p, q) - 0.8f, gx + float(i + 1) * bw, std::max(p, q) + 0.8f); }
        bool red = false; for (unsigned i = 1; i < K; i++) if (v[i] > 26) { if (!red) head(false, 0xffff3020u), red = true; const float q = at(v[i]); box(gx + float(i) * bw - 1, q - 2, gx + float(i + 1) * bw + 1, q + 2); }
    }
};
}
