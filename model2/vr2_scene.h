// vr2_scene.h: a Model 2 picture as the SPEC VR2 core's own lists (raster_vr2.cpp). The board's part only: nothing here knows a game; what is a game's comes in as arguments
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <span>
#include <cstdio>
#include <stdexcept>
#include <vector>
#include "runtime/raster.h"
#include "flat2d.h"
namespace rt {
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t;
struct Vr2Box { float x0, y0, x1, y1; u32 c; };          // a message's, over all
struct Vr2Move { float x0, x1, y0, y1, dx; };     // in the wider view: what of the flat layers in front lies in this box (the board's dots) goes dx to the side
struct Vr2Scene { std::vector<Vr2Move> moves; std::vector<Vr2Box> over; std::vector<u32> glass;      /* glass: words for the end of the translucent list, over all (counter.h) */
    std::vector<u32> ta; std::vector<u8> vram; u32 tex_at = 0, tex_end = 0; std::map<std::array<u32, 5>, std::array<u32, 3>> tex; u32 op = 0, pt = 0, solid = 0, checker = 0, clipped = 0, verts = 0, made = 0, squared = 0; uint64_t t_near = 0; Vr2Flat flat; u32 flat_at[12] = {}; std::vector<u32> near_tex; };
extern int vr2_margin; extern bool vr2_sky;      /* a wider view: so many of the board's dots more on each side of the 496, drawn into the same 640 (the screen widens them again). The flat layers keep their shape in the middle; vr2_sky: those behind go on to both sides (they repeat) */
extern std::vector<float> vr2_near; extern size_t vr2_glass_at; extern u32 vr2_states;      /* of the picture just made: how much nearer each polygon was put (the board's order), where S.glass lies in S.ta, and how many states it has without S.glass */
extern uint64_t (*vr2_clock)();             /* for measuring: the time when the depth order was done goes to t_near */
bool vr2_load(const char *table); bool vr2_make(const VideoMem &m, const u8 *gam, const u32 *key, int n); void vr2_palette(u32 *out);      /* the 64 colour sets: a table made for each game (each course) */
void vr2_scene(Vr2Scene &, std::span<const GeoPoly>, int windows, const VideoMem &, int cx, int cy, const u8 *gamma);   /* the 2D layers: S.flat, their textures at S.flat_at */
// the same, but a picture that cannot be drawn (its textures do not fit: a broken list) is left out, with the 2D alone, and the textures begin anew from `tex` on: one bad picture does not end the game
[[gnu::noinline]] inline void vr2_scene_or_none(Vr2Scene &S, u32 tex, std::span<const GeoPoly> polys, int windows, const VideoMem &m, int cx, int cy, const u8 *gamma) {
    try { vr2_scene(S, polys, windows, m, cx, cy, gamma); } catch (const std::runtime_error &e) { std::fprintf(stderr, "a picture left out: %s\n", e.what()); S.ta.clear(); S.tex.clear(); S.near_tex.clear(); S.tex_at = S.tex_end = tex; vr2_scene(S, {}, 0, m, cx, cy, gamma); }
}
// one of flat2d.h's textures, whole, twiddled (Vr2Out sends only what changed)
template <class Video> void vr2_layer(const Video &V, int tex, u8 *to) {
    for (u32 y = 0; y < 512; y++) for (u32 x = 0; x < 512; x++) {
        u32 o = 0; for (int b = 0; b < 9; b++) o |= (y >> b & 1) << (2 * b) | (x >> b & 1) << (2 * b + 1);
        const u32 i = y * 512 + x; const u16 q = Flat2d::texel(tex, V.pens_[V.system24_pixels(tex & 3)[i] & 0x1fff], V.system24_flags(tex & 3)[i]); std::memcpy(&to[2 * o], &q, 2); }
}
}
