// flat2d.h: the board's four 2D layers (System 24 tile maps, 512 x 512 each) as quads for the core. Knows no game. Back: layers 3 and 2 whole, then what 1 and 0 have of category 0; then the 3D; front: what every layer has
// of category 1. With the board's tricks: a pair joined at a line or a column (split modes 1, 2 and 3 of the word 5004 + (layer & 2)), a scroll for each line (table 4000 + 200h a layer), the windows' masks (6000, 6800)
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>
namespace rt {
// the textures: 0..3 layer N whole (RGB565), 4..7 layer N's category 0, 8..11 layer N's category 1 (ARGB1555, holes). Each has its place only if the game needs it (Vr2Out::place)
struct Vr2Quad { uint8_t tex; float x0, y0, x1, y1, u, v; uint8_t still = 0; };      // still: 1 the same column all over it, 2 the same line
struct Vr2Flat { std::vector<Vr2Quad> back, front; uint32_t used = 0; };
class Flat2d {
    uint8_t kind_[4][4096] = {}; int of_[4][2] = {}; uint64_t seen_ = 0; bool first_ = true;
    template <class V> void tiles(const V &v) {          // which layers have anything of which category: looked at again only in tiles built anew
        const uint64_t now = v.system24_texture_generation_; if (!first_ && now == seen_) return;
        for (uint32_t l = 0; l < 4; l++) { const uint8_t *f = v.system24_flags(int(l)); for (uint32_t t = 0; t < 4096; t++) { if (!first_ && v.system24_tile_generations_[size_t(l) * 0x1000 + t] <= seen_) continue;
            const uint8_t *p = f + (t >> 6) * 4096 + (t & 63) * 8; uint8_t k = 0; for (int y = 0; y < 8; y++, p += 512) for (int x = 0; x < 8; x++) if (p[x] & 0x10) k |= p[x] & 15 ? 2 : 1;
            uint8_t &was = kind_[l][t]; for (int c = 0; c < 2; c++) of_[l][c] += (k >> c & 1) - (was >> c & 1); was = k; } }
        seen_ = now, first_ = false;
    }
    // where layer L (as the board's draw() goes through them) puts which pixels: at(source layer, x0, x1, y0, y1, sx, sy)
    template <class V, class F> static void walk(const V &v, int L, F at) {
        constexpr int W = 496, H = 384; const uint16_t hs = v.tile(0x5000 + uint32_t(L)), vs = v.tile(0x5004 + uint32_t(L)), mode = v.tile(0x5004 + uint32_t(L & 2)) >> 13 & 3; const uint32_t lines = 0x4000 + 0x200 * uint32_t(L); if (vs & 0x8000) return;
        auto put = [&](int l, int x0, int x1, int y0, int y1, int sx, int sy) { x0 = std::max(x0, 0), x1 = std::min(x1, W), y0 = std::max(y0, 0), y1 = std::min(y1, H); if (x0 < x1 && y0 < y1) at(l, x0, x1, y0, y1, (x0 + sx) & 511, (y0 + sy) & 511); };
        if (mode) {
            if (L & 1) return; const int sy = vs & 0x1ff; const bool each = hs & 0x8000;
            const int cut = (-vs) & 0x1ff, up = (-vs) & 0x200 ? L : L ^ 1;
            for (int y = 0; y < H;) {
                const uint16_t h = each ? v.tile(lines + uint32_t(y)) : hs; int e = each ? y + 1 : H; if (each) while (e < H && !((v.tile(lines + uint32_t(e)) ^ h) & 0x3ff)) e++;
                const int x = h & 0x1ff;
                if (mode == 1) put(up, 0, W, y, std::min(e, cut), -x, sy), put(up ^ 1, 0, W, std::max(y, cut), e, -x, sy);
                else { const int l = h & 0x200 ? L : L ^ 1; put(l, 0, x, y, e, -x, sy), put(l ^ 1, x, W, y, e, -x, sy); }
                y = e;
            }
            return;
        }
        const uint32_t mask = L & 2 ? 0x6800 : 0x6000; const bool win = L & 1, each = hs & 0x8000;
        auto row = [&](int y) { uint64_t m = 0; for (uint32_t k = 0; k < 4; k++) m = m << 16 | uint16_t(win ? ~v.tile(mask + uint32_t(y) * 4 + k) : v.tile(mask + uint32_t(y) * 4 + k)); return m; };
        for (int y = 0; y < H;) {
            const uint64_t m = row(y); const uint16_t h = each ? v.tile(lines + uint32_t(y)) : hs; int e = y + 1; while (e < H && row(e) == m && (!each || !((v.tile(lines + uint32_t(e)) ^ h) & 0x1ff))) e++;
            for (int x = 0; x < 62;) { if (m >> (63 - x) & 1) { x++; continue; } int z = x + 1; while (z < 62 && !(m >> (63 - z) & 1)) z++; put(L, x * 8, z * 8, y, e, -int(h & 0x1ff), vs & 0x1ff); x = z; }
            y = e;
        }
    }
public:
    void forget() { first_ = true; std::memset(kind_, 0, sizeof kind_); std::memset(of_, 0, sizeof of_); }
    template <class V> void look(const V &v, Vr2Flat &o) {
        tiles(v); o.back.clear(), o.front.clear(), o.used = 0; constexpr float X = 640.0f / 496, Y = 480.0f / 384;
        auto add = [&](std::vector<Vr2Quad> &to, int tex, int x0, int x1, int y0, int y1, int u, int w) { to.push_back({uint8_t(tex), x0 * X, y0 * Y, x1 * X, y1 * Y, u / 512.0f, w / 512.0f}); o.used |= 1u << tex; };
        for (int L = 3; L >= 2; L--) walk(v, L, [&](int l, int x0, int x1, int y0, int y1, int u, int w) { if (x1 - x0 == 496 && y1 - y0 == 384) o.back.clear(), o.used = 0;
            // two layers joined where each texture ends: the core's filter would mix in the texture's other end there (a thin dark line across the sky). So half a dot at the seam stands still
            const float a = y0 > 0 && !w ? 0.5f : 0, b = y1 < 384 && !((w + y1 - y0) & 511) ? 0.5f : 0, c = y1 - y0 >= 8 && x0 > 0 && !u ? 0.5f : 0, d = y1 - y0 >= 8 && x1 < 496 && !((u + x1 - x0) & 511) ? 0.5f : 0; o.used |= 1u << l;
            auto part = [&](float px, float qx, float py, float qy, int still) { o.back.push_back({uint8_t(l), px * X, py * Y, qx * X, qy * Y, (u + px - x0) / 512.0f, (w + py - y0) / 512.0f, uint8_t(still)}); };
            part(x0 + c, x1 - d, y0 + a, y1 - b, 0);
            if (a) part(x0, x1, y0, y0 + a, 2), o.back.back().v = (w + 0.5f) / 512; if (b) part(x0, x1, y1 - b, y1, 2);
            if (c) part(x0, x0 + c, y0 + a, y1 - b, 1), o.back.back().u = (u + 0.5f) / 512; if (d) part(x1 - d, x1, y0 + a, y1 - b, 1); });
        for (int c = 0; c < 2; c++) for (int L = c ? 3 : 1; L >= 0; L--) walk(v, L, [&](int l, int x0, int x1, int y0, int y1, int u, int w) { if (of_[l][c]) add(c ? o.front : o.back, 4 + 4 * c + l, x0, x1, y0, y1, u, w); });
    }
    // one pixel of a texture, as the core wants it
    static uint16_t texel(int tex, uint32_t c, uint8_t f) { return tex < 4 ? uint16_t((c >> 8 & 0xf800) | (c >> 5 & 0x7e0) | (c >> 3 & 31)) : uint16_t(((f & 0x10) && (f & 15) == (tex >> 3) ? 0x8000 : 0) | (c >> 9 & 0x7c00) | (c >> 6 & 0x3e0) | (c >> 3 & 31)); }
};
}
