// vr2_out.h: a Model 2 picture's lists (vr2_scene.h) to the SPEC VR2 core and onto the screen. Knows no game. The core's own memory: 16 MB of textures (0x39000000), the parameters in areas taken in turn
#pragma once
#include "vr2_scene.h"
extern "C" {
#include "../game/port/runtime/dev.h"
}
#include <algorithm>
#include <cstdio>
#include <cstdlib>
namespace rt {
class Vr2Out {
    static constexpr u32 VRAM = 0x39000000u, TA = 0x36000000u, TA_SIZE = 0x400000u, REGS = 0x38000000u, REGS_SIZE = 0x8000u, FRAME = 9u << 24;
    pnd_dev *d_ = nullptr; u8 regs_[0x2000] = {}; std::vector<u32> pens_[12]; uint64_t seen_[12] = {}; Flat2d flat_; u32 place_[12] = {}, places_ = 0;
    static u32 spread(u32 v) { u32 r = 0; for (int b = 0; b < 9; b++) r |= (v >> b & 1) << (2 * b); return r; }
    void reg(u32 a, u32 v) { std::memcpy(&regs_[a], &v, 4); }
public:
    u32 frames = 0; unsigned long tiles = 0;
    // the texture memory's plan: 0 the background's words, LAYERS up to 8 of the 2D layers' textures (flat2d.h), each at its first use, TEX the textures in two halves (a new set of textures goes into the other half: the core still draws from the first)
    static constexpr u32 LAYERS = 0x100000, TEX[2] = {0x500000, 0xa80000}, END = 0x1000000;
    pnd_dev *dev() { return d_; }
    void palette(const u32 *p) { std::memcpy(&regs_[0x1000], p, 4096); }          // from the next picture on
    // the screen: how many refreshes it has made (8 bits), and which framebuffer it took at the last
    u32 takes() const { return static_cast<volatile u32 *>(dev_ptr(d_, PND_CTRL))[0x2038 / 4] & 0xff; }
    u32 taken() const { return static_cast<volatile u32 *>(dev_ptr(d_, PND_CTRL))[0x203c / 4] & ~3u; }
    void place(u32 at, const void *p, u32 n) { dev_write(d_, VRAM + at, p, n); }
    void forget() { for (int l = 0; l < 12; l++) pens_[l].clear(), seen_[l] = 0; flat_.forget(); }          // the 2D layers' tiles are all to be sent again
    bool open(const u32 *palette) {
        d_ = dev_open(0, 0); if (!d_) return false;
        static const u32 R[][2] = {{0x14, ~0u}, {0x20, 0x400000}, {0x2c, 0x401000}, {0x30, 0x101}, {0x44, 0x800005}, {0x48, 9}, {0x4c, 0xa0}, {0x50, 0xc00000}, {0x54, 0xc00500}, {0x5c, 0x177d3f}, {0x60, 0x800000}, {0x64, 0xc00000}, {0x68, 0x27f0000},
            {0x6c, 0x1df0000}, {0x74, 1}, {0x78, 0x3e4ccccc}, {0x7c, 0x27df77}, {0x80, 7}, {0x88, 0x3727c5a0}, {0x8c, 0x1000000}, {0x98, 0x800408}, {0xbc, ~0u}, {0xf4, 0x400}, {0x108, 0}, {0x118, 0x8040}, {0x11c, 0x80}, {0x13c, 0xe0013}, {0x140, 0x100303}};
        for (auto &r : R) reg(r[0], r[1]);
        std::memcpy(&regs_[0x1000], palette, 4096);
        // the background polygon (black, behind all) and the region array's first tile, at their places of the 32-bit path (every other word)
        static const u32 B[15] = {0x80800000, 0x20800000, 0, 0, 0x43f00000, 0x3727c5ac, 0xff000000, 0, 0, 0x3727c5ac, 0xff000000, 0x44200000, 0x43f00000, 0x3727c5ac, 0xff000000}, T[6] = {0, 0x595780, 0x8059ed80, 0x59ed80, 0x805a8380, 0x805a8380};
        u32 w[32] = {}; for (int i = 0; i < 15; i++) w[2 * i + 1] = B[i]; dev_write(d_, VRAM, w, sizeof w); u32 t[12] = {}; for (int i = 0; i < 6; i++) t[2 * i + 1] = T[i]; dev_write(d_, VRAM + 0x2000, t, sizeof t);
        frames = dev_fence_read(d_); return true;
    }
    // a 2D layer into the texture memory: only the 8 x 8 tiles built anew since the last time (the engine numbers them), or all that use a colour that changed
    template <class Video> void layer(const Video &V, int l) {
        const int from = l & 3;         const u16 *p = V.system24_pixels(from); const u8 *fl = V.system24_flags(from); auto &pens = pens_[l]; const bool first = pens.empty(); if (first) pens.assign(8192, 0); const uint64_t seen = seen_[l]; seen_[l] = V.system24_texture_generation_;
        static u8 moved[8192]; bool any = false; if (std::memcmp(pens.data(), V.pens_, sizeof V.pens_)) { std::memset(moved, 0, sizeof moved); for (u32 i = 0; i < 8192; i++) if (pens[i] != V.pens_[i]) pens[i] = V.pens_[i], moved[i] = 1, any = true; }
        if (!any && !first && seen == seen_[l]) return;
        static u8 in[64]; static bool made; if (!made) { made = true; for (u32 i = 0; i < 64; i++) in[i] = u8(spread(i >> 3) | spread(i & 7) << 1); }
        for (u32 t = 0; t < 4096; t++) {
            const u32 ty = t >> 6, tx = t & 63, at = ty * 8 * 512 + tx * 8; bool d = first || V.system24_tile_generations_[size_t(from) * 0x1000 + t] > seen; if (any && !d) for (u32 y = 0; y < 8 && !d; y++) for (u32 x = 0; x < 8 && !d; x++) d = moved[p[at + y * 512 + x] & 8191];
            if (!d) continue; tiles++; u16 q[64];
            for (u32 y = 0; y < 8; y++) for (u32 x = 0; x < 8; x++) { const u32 i = at + y * 512 + x; q[in[y * 8 + x]] = Flat2d::texel(l, V.pens_[p[i] & 8191], fl[i]); }
            dev_write(d_, VRAM + place_[l] + 128 * (spread(ty) | spread(tx) << 1), q, 128);
        }
    }
    // all 2D of a picture: the quads into F, their textures to the core
    template <class Video> void flat(const Video &V, Vr2Flat &F, u32 *at) {
        flat_.look(V, F); for (int l = 0; l < 12; l++) if (F.used >> l & 1) { if (!place_[l]) { if (places_ == 8) { F.used &= ~(1u << l); for (auto *q : {&F.back, &F.front}) q->erase(std::remove_if(q->begin(), q->end(), [&](const Vr2Quad &k) { return k.tex == l; }), q->end()); continue; } place_[l] = LAYERS + 0x80000 * places_++; } layer(V, l); }
        std::memcpy(at, place_, sizeof place_);
    }
    void textures(const Vr2Scene &S, u32 from) { if (S.tex_end > from) { const u32 a = from & ~7u, b = std::min<u32>((S.tex_end + 7) & ~7u, u32(S.vram.size())); dev_write(d_, VRAM + a, &S.vram[a], b - a); } }
    // the picture to the core. Waits for the one before the last (so at most two are on their way)
    void show(const Vr2Scene &S) {
        const u32 k = ++frames, ta = TA + k % 8 * TA_SIZE, regs = REGS + k % 3 * REGS_SIZE, n = u32(S.ta.size() * 4); if (n > TA_SIZE) return;
        dev_fence_wait(d_, k - 2); dev_write(d_, ta, S.ta.data(), n); dev_write(d_, regs, regs_, sizeof regs_);
        const u32 desc[16] = {ta, n, regs, VRAM, 0, 0, 8u}; dev_write(d_, regs + 0x2000, desc, sizeof desc);
        const u32 ring[] = {u32(OP_SET_FB) << 24, pnd_fb(k % 3), 640u | 480u << 16, 640 * 4, FRAME, regs + 0x2000, u32(OP_FRAME_END) << 24, u32(OP_FENCE) << 24, PND_FENCE, k}; dev_submit(d_, ring, sizeof ring / 4);
    }
    // the picture k as the core drew it, as a .ppm
    // the core's own word for what its Video page says (as Pinedra Collection's daemon writes it): bit 7, "Full screen"; the core forgets it at its reset
    void fill(bool on) { const u32 w[2] = {0x80u << 16 | (on ? 0x80u : 0u), 0x444C4F48u}; dev_write(d_, 0x31000068u, w, sizeof w); }
    void shot(u32 k, const char *name) { dev_fence_wait(d_, k); std::vector<u8> b(640 * 480 * 4); dev_read(d_, pnd_fb(k % 3), b.data(), b.size()); FILE *f = std::fopen(name, "wb"); if (!f) return; std::fprintf(f, "P6 640 480 255\n"); std::vector<u8> o(640 * 480 * 3);
        for (u32 i = 0; i < 640 * 480; i++) o[3 * i] = b[4 * i + 2], o[3 * i + 1] = b[4 * i + 1], o[3 * i + 2] = b[4 * i]; std::fwrite(o.data(), 1, o.size(), f); std::fclose(f); }
};
}
