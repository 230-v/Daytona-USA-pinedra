#include <cstdlib>
#include <cstdio>
#include <stdexcept>
// license:BSD-3-Clause
// copyright-holders:R. Belmont, Olivier Galibert, ElSemi, Angelo Salese, Matthew Daniels, Ville Linde, Aaron Giles
//
// Model 2 3D layer, CPU reference: MAME's model2_3d_project,
// render_polygons, model2_3d_render, model2rd.ipp and the poly.h triangle
// and polygon setup, transplanted (see raster.h). Changes: polygons are drawn
// immediately (MAME's work queue keeps the same per-pixel order); float to
// int conversions that can overflow or see a NaN are pinned to the x86 result
// MAME's reference build gives, so every host agrees.

#include "runtime/raster.h"
#ifdef M2_VITA_RENDER_OPT
#include "runtime/raster_texel.h"
#endif

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <map>
#include <vector>
#include <cstring>
#include <limits>
#include <numeric>
#include "compat/bit_cast.h"
#include "vr2_scene.h"
#include "vr2_states.h"
namespace rt {

namespace {

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using s32 = int32_t;

inline u32 f2u(float f) { return compat::bit_cast<u32>(f); }
inline u32 rgb(u32 r, u32 g, u32 b) { return 0xff000000u | (r << 16) | (g << 8) | b; } // rgb_t(r, g, b)

// x86 cvttss2si: NaN and out of range give INT32_MIN.
inline s32 to_s32(float f) {
    if (!(f >= -2147483648.0f && f < 2147483648.0f)) return std::numeric_limits<s32>::min();
    return s32(f);
}

// poly.h round_coordinate (float), with NaN pinned as above.
inline s32 round_coordinate(float value) {
    if (std::isnan(value)) return std::numeric_limits<s32>::min();
    if (value >= float(std::numeric_limits<s32>::max())) return std::numeric_limits<s32>::max();
    const float ipart = std::floor(value);
    if (ipart < float(std::numeric_limits<s32>::min())) return std::numeric_limits<s32>::min();
    const float fpart = value - ipart;
    return s32(ipart) + ((fpart > 0.5f) ? 1 : 0);
}

constexpr u32 LERP(u32 x, u32 y, unsigned a) { return (x + (((y - x) * a) >> 8)) & 0x00ff00ff; }

inline s32 fast_log2(float value) {
    if (value < 0.0F) return 0;
    u32 ival = f2u(value) >> 16;
    s32 exp = s32(ival >> 7) - 127;
    static u8 const s_log2_table[128] = {
        0,   2,   5,   8,   11,  14,  16,  19,  22,  25,  27,  30,  33,  35,  38,  40,  43,  46,  48,  51,  53,  56,
        58,  61,  63,  65,  68,  70,  73,  75,  77,  80,  82,  84,  87,  89,  91,  93,  96,  98,  100, 102, 104, 106,
        109, 111, 113, 115, 117, 119, 121, 123, 125, 127, 129, 132, 134, 136, 138, 140, 141, 143, 145, 147, 149, 151,
        153, 155, 157, 159, 161, 162, 164, 166, 168, 170, 172, 173, 175, 177, 179, 181, 182, 184, 186, 188, 189, 191,
        193, 194, 196, 198, 200, 201, 203, 205, 206, 208, 209, 211, 213, 214, 216, 218, 219, 221, 222, 224, 225, 227,
        229, 230, 232, 233, 235, 236, 238, 239, 241, 242, 244, 245, 247, 248, 250, 251, 253, 254};
    return (exp << 8) | s_log2_table[ival & 127];
}

#ifndef M2_VITA_RENDER_OPT
inline u16 get_texel(u32 base_x, u32 base_y, int x, int y, const u32 *sheet) {
    int x2 = int(base_x) + x;
    int y2 = int(base_y) + y;
    if (x2 >= 1024) {
        // texture sheets are mapped as 2048x1024 but stored in RAM as 1024x2048
        x2 -= 1024;
        y2 ^= 1024;
    }
    u32 offset = u32(((y2 / 2) * 512) + (x2 / 2));
    u32 texel = sheet[(offset >> 1) & 0x7ffff];
    if (offset & 1) texel >>= 16;
    if ((y & 1) == 0) texel >>= 8;
    if ((x & 1) == 0) texel >>= 4;
    return texel & 0x0f;
}

#endif

inline u16 le16(const uint8_t *base, u32 index) { return u16(base[index * 2] | base[index * 2 + 1] << 8); }

} // namespace

struct Raster::Extra {
    u8 checker = 0;
    u32 lumabase = 0, colorbase = 0;
    const u32 *texsheet[2] = {nullptr, nullptr};
    u32 texwidth = 0, texheight = 0, texx = 0, texy = 0;
    u8 texwrapx = 0, texwrapy = 0, texmirrorx = 0, texmirrory = 0, utex = 0, utexminlod = 0;
    u32 utexx = 0, utexy = 0;
    s32 texlod = 0;
    u8 luma = 0;
#ifdef M2_VITA_RENDER_OPT
    struct Level {
        u32 width = 0, height = 0, x = 0, y = 0;
        const u32 *sheet = nullptr;
    };
    Level levels[13]; // 0 = microtexture, 1..12 = mip levels 0..11
    s32 max_level = 0;
    mutable const u32 *shades = nullptr;
#endif
};

#ifdef M2_DC_MEMORY
// The Dreamcast: the CPU rasterizer's buffers (1.25 MB) only once it renders
// (the PVR draws the 3D there).
Raster::Raster() {
#else
Raster::Raster() : dest_(512 * 512), fill_(512 * 512) {
#endif
    // MAME video_start
    for (int i = 0; i < 256; i++) {
        double raw_value = std::max((double(i) - 64.0) * 255.0 / 191.0, 0.0);
        gamma_[i] = u8(raw_value);
    }
}

void Raster::set_wide_margin(int margin) {
    margin_ = std::max(margin, 0);
    const int stride = std::max(512, 496 + 2 * margin_);
    if (stride != stride_) {
        stride_ = stride;
        dest_.assign(size_t(stride_) * 512, 0u);
        fill_.assign(size_t(stride_) * 512, u8(0));
    }
}

uint64_t Raster::hash(int minx, int maxx, int miny, int maxy) const {
    uint64_t h = 0xcbf29ce484222325ULL;
    for (int y = miny; y <= maxy; y++)
        for (int x = minx; x <= maxx; x++) {
            const u32 px = dest_[size_t(y) * size_t(stride_) + size_t(x)];
            for (int b = 0; b < 4; b++) {
                h ^= (px >> (8 * b)) & 0xff;
                h *= 0x100000001b3ULL;
            }
        }
    return h;
}

void Raster::render(const std::vector<GeoPoly> &polys, int windows, const VideoMem &mem, int crtc_x, int crtc_y,
                    int render_x, int render_y, int clip_minx, int clip_maxx, int clip_miny, int clip_maxy) {
    mem_ = &mem;
#ifdef M2_DC_MEMORY
    if (dest_.empty()) {
        dest_.assign(size_t(stride_) * 512, 0u);
        fill_.assign(size_t(stride_) * 512, u8(0));
    }
#endif
#ifdef M2_VITA_RENDER_OPT
    for (auto &entry : shades_) entry.key = 0xffffffffu;
#endif
    std::fill(dest_.begin(), dest_.end(), 0u);
    std::fill(fill_.begin(), fill_.end(), u8(0));
    // MAME: for window = cur_window..0, for z = min_z..max_z, each bucket
    // newest first.
#ifdef M2_VITA_RENDER_OPT
    order_.resize(polys.size());
    auto &order = order_;
#else
    std::vector<size_t> order(polys.size());
#endif
    std::iota(order.begin(), order.end(), size_t(0));
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        if (polys[a].window != polys[b].window) return polys[a].window > polys[b].window;
        if (polys[a].z != polys[b].z) return polys[a].z < polys[b].z;
        return a > b;
    });
    for (size_t i : order)
        if (polys[i].window <= windows) render_one(polys[i], crtc_x, crtc_y, render_x, render_y, clip_minx, clip_maxx, clip_miny, clip_maxy);
}

int Raster::coverage_estimate(const std::vector<GeoPoly> &polys, int windows, int crtc_x, int crtc_y) const {
    constexpr int kCell = 8, CW = 496 / kCell, CH = 384 / kCell;
    std::array<uint8_t, size_t(CW) * CH> cells{};
    for (const GeoPoly &poly : polys) {
        if (poly.window > windows || poly.num_vertices < 3) continue;
        float px[8], py[8];
        for (int i = 0; i < poly.num_vertices; i++) { // as model2_3d_project, in 496-wide coordinates
            const GeoVertex &v = poly.v[i];
            const float z = v.p[0] + std::numeric_limits<float>::min();
            px[i] = float(crtc_x + poly.center[0]) + v.x / z - float(margin_);
            py[i] = float((384 - poly.center[1]) + crtc_y) - v.y / z;
        }
        for (int t = 1; t + 1 < poly.num_vertices; t++) { // fan; a cell counts when its centre is inside
            const float ax = px[0], ay = py[0], bx = px[t], by = py[t], cx = px[t + 1], cy = py[t + 1];
            const float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
            if (!(std::fabs(area) > 0.0f)) continue;
            const int x0 = std::max(0, int(std::floor(std::min({ax, bx, cx}) / kCell)));
            const int x1 = std::min(CW - 1, int(std::floor(std::max({ax, bx, cx}) / kCell)));
            const int y0 = std::max(0, int(std::floor(std::min({ay, by, cy}) / kCell)));
            const int y1 = std::min(CH - 1, int(std::floor(std::max({ay, by, cy}) / kCell)));
            for (int gy = y0; gy <= y1; gy++)
                for (int gx = x0; gx <= x1; gx++) {
                    const float qx = (float(gx) + 0.5f) * kCell, qy = (float(gy) + 0.5f) * kCell;
                    const float w0 = (bx - ax) * (qy - ay) - (by - ay) * (qx - ax);
                    const float w1 = (cx - bx) * (qy - by) - (cy - by) * (qx - bx);
                    const float w2 = (ax - cx) * (qy - cy) - (ay - cy) * (qx - cx);
                    if ((w0 >= 0 && w1 >= 0 && w2 >= 0) || (w0 <= 0 && w1 <= 0 && w2 <= 0))
                        cells[size_t(gy) * CW + size_t(gx)] = 1;
                }
        }
    }
    int covered = 0;
    for (uint8_t c : cells) covered += c;
    return covered * 100 / (CW * CH);
}

bool Raster::find_race_hud(const std::vector<GeoPoly> &polys, int crtc_x, int crtc_y) {
    for (const GeoPoly &poly : polys) {
        if (poly.z > kHudOverlayZ || poly.texheader[0] != 0x8000 || poly.num_vertices < 3) continue;
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (int i = 0; i < poly.num_vertices; i++) { // as model2_3d_project
            const GeoVertex &v = poly.v[i];
            const float z = v.p[0] + std::numeric_limits<float>::min();
            const float x = float(crtc_x + poly.center[0]) + v.x / z - float(margin_);
            const float y = float((384 - poly.center[1]) + crtc_y) - v.y / z;
            x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
        }
        if (x0 >= 375 && x1 <= 472 && y0 >= 57 && y1 <= 159 && x1 - x0 >= 60 && y1 - y0 >= 60) {
            hud_box_[0] = x0, hud_box_[1] = x1, hud_box_[2] = y0, hud_box_[3] = y1;
            hud_z_ = poly.z;
            return true;
        }
    }
    return false;
}

int Raster::hud_polygon_offset(const GeoPoly& poly) const {
    if (poly.num_vertices && hud_dx_ && poly.z == hud_z_) {
        float x0 = poly.v[0].x, x1 = x0, y0 = poly.v[0].y, y1 = y0;
        for (int i = 1; i < poly.num_vertices; i++) {
            x0 = std::min(x0, poly.v[i].x), x1 = std::max(x1, poly.v[i].x);
            y0 = std::min(y0, poly.v[i].y), y1 = std::max(y1, poly.v[i].y);
        }
        constexpr float tolerance = 1.5f;
        if (x0 >= hud_box_[0] + margin_ - tolerance && x1 <= hud_box_[1] + margin_ + tolerance &&
            y0 >= hud_box_[2] - tolerance && y1 <= hud_box_[3] + tolerance) return hud_dx_;
    }
    return 0;
}

void Raster::render_one(GeoPoly poly, int crtc_x, int crtc_y, int render_x, int render_y, int clip_minx, int clip_maxx,
                        int clip_miny, int clip_maxy) {
    // Widescreen: a viewport spanning the screen extends into the side margins.
    const int wide = margin_ && poly.viewport[0] <= 0 && poly.viewport[2] >= 495 ? margin_ : 0;
    // model2_3d_project
    for (int i = 0; i < poly.num_vertices; i++) {
        GeoVertex &v = poly.v[i];
        v.x = float(crtc_x + poly.center[0]) + (v.x / (v.p[0] + std::numeric_limits<float>::min()));
        v.y = float((384 - poly.center[1]) + crtc_y) - (v.y / (v.p[0] + std::numeric_limits<float>::min()));
    }

    // Widescreen, HUD at the edges: the condition panel's own overlay quads
    // (its z, inside its box) move with the HUD; nothing else does.
    if (hud_dx_ && poly.z == hud_z_) {
        float x0 = poly.v[0].x, x1 = x0, y0 = poly.v[0].y, y1 = y0;
        for (int i = 1; i < poly.num_vertices; i++) {
            x0 = std::min(x0, poly.v[i].x), x1 = std::max(x1, poly.v[i].x);
            y0 = std::min(y0, poly.v[i].y), y1 = std::max(y1, poly.v[i].y);
        }
        const float sx = float(margin_); // projected x includes the margin
        constexpr float kTol = 1.5f;
        if (x0 - sx >= hud_box_[0] - kTol && x1 - sx <= hud_box_[1] + kTol && y0 >= hud_box_[2] - kTol &&
            y1 <= hud_box_[3] + kTol) {
            for (int i = 0; i < poly.num_vertices; i++) poly.v[i].x += float(hud_dx_);
            render_x += hud_dx_;
        }
    }
    // model2_3d_render
    Extra extra;
    const int renderer = (poly.texheader[0] >> 13) & 3;
    // rectangle(minx, maxx, miny, maxy) &= cliprect, in the renderer's offsets
    int clip[4] = {std::max(poly.viewport[0] - wide + render_x, clip_minx),
                   std::min(poly.viewport[2] + wide + render_x, clip_maxx),
                   std::max((384 - poly.viewport[3]) + render_y, clip_miny),
                   std::min((384 - poly.viewport[1]) + render_y, clip_maxy)};

    extra.checker = (poly.texheader[0] >> 15) & 1;
    extra.lumabase = u32(poly.texheader[1] & 0xff) << 7;
    extra.colorbase = (poly.texheader[3] >> 6) & 0x3ff;
    extra.luma = poly.luma;
    extra.texlod = poly.texlod;

    if (renderer & 2) {
        extra.texmirrorx = (poly.texheader[0] >> 8) & 1;
        extra.texmirrory = (poly.texheader[0] >> 9) & 1;
        extra.texwrapx = (poly.texheader[0] >> 6) & 1 & ~extra.texmirrorx;
        extra.texwrapy = (poly.texheader[0] >> 7) & 1 & ~extra.texmirrory;
        extra.texsheet[0] = (poly.texheader[2] & 0x1000) ? mem_->tex1 : mem_->tex0;
        extra.texsheet[1] = (poly.texheader[2] & 0x1000) ? mem_->tex0 : mem_->tex1;
        extra.texwidth = 32u << ((poly.texheader[0] >> 0) & 0x7);
        extra.texheight = 32u << ((poly.texheader[0] >> 3) & 0x7);
        extra.texx = 32u * ((poly.texheader[2] >> 0) & 0x3f);
        extra.texy = 32u * ((poly.texheader[2] >> 6) & 0x1f);
        extra.utex = (poly.texheader[0] >> 12) & 1;
        extra.utexminlod = (poly.texheader[0] >> 10) & 3;
        extra.utexx = ((poly.texheader[2] >> 13) & 1) * 128;
        extra.utexy = ((poly.texheader[2] >> 14) & 3) * 128;
#ifdef M2_VITA_RENDER_OPT
        extra.max_level = 30 - std::countl_zero(std::min(extra.texwidth, extra.texheight));
        extra.levels[0] = {128, 128, extra.utexx, extra.utexy, extra.texsheet[1]};
        for (int level = 0; level <= extra.max_level; ++level)
            extra.levels[level + 1] = {extra.texwidth >> level, extra.texheight >> level,
                ((extra.texx - 2048) >> level) & 2047, ((extra.texy - 1024) >> level) & 1023,
                extra.texsheet[level & 1]};
#endif
        for (int i = 0; i < poly.num_vertices; i++) {
            GeoVertex &v = poly.v[i];
            v.p[0] = 1.0f / (v.p[0] + std::numeric_limits<float>::min());
            v.p[1] = v.p[1] * v.p[0] * (1.0f / 8.0f);
            v.p[2] = v.p[2] * v.p[0] * (1.0f / 8.0f);
        }
    }

    switch (poly.num_vertices) {
    case 3: render_triangle(clip, renderer, extra, poly.v[0], poly.v[1], poly.v[2]); break;
    case 4: render_polygon<4>(clip, renderer, extra, poly.v); break;
    case 5: render_polygon<5>(clip, renderer, extra, poly.v); break;
    case 6: render_polygon<6>(clip, renderer, extra, poly.v); break;
    case 7: render_polygon<7>(clip, renderer, extra, poly.v); break;
    case 8: render_polygon<8>(clip, renderer, extra, poly.v); break;
    default: break;
    }
}

#ifdef M2_VITA_RENDER_OPT
const uint32_t *Raster::shade_table(const Extra &o) {
    const u32 color = le16(mem_->palram, o.colorbase + 0x1000) & 0x7fff;
    const u32 key = color | (u32(o.luma) << 15) | ((o.lumabase >> 7) << 23);
    auto &entry = shades_[(key * 2654435761u) >> 26];
    if (entry.key != key) {
        const u32 cr = ((color >> 0) & 0x1f) << 8;
        const u32 cg = 0x4000 / 2 + (((color >> 5) & 0x1f) << 8);
        const u32 cb = 0x8000 / 2 + (((color >> 10) & 0x1f) << 8);
        for (u32 t = 0; t < 128; ++t) {
            u8 luma = u8(u32(mem_->lumaram[(o.lumabase + t) * 4]) * o.luma / 256);
            luma = std::min(luma, u8(0x3f));
            entry.colors[t] = rgb(gamma_[le16(mem_->colorxlat, cr + luma) & 0xff],
                gamma_[le16(mem_->colorxlat, cg + luma) & 0xff],
                gamma_[le16(mem_->colorxlat, cb + luma) & 0xff]);
        }
        entry.key = key;
    }
    return entry.colors.data();
}
#endif

void Raster::scanline(int renderer, int32_t y, int32_t x0, int32_t x1, const float *start, const float *dpdx, const Extra &o) {
#ifdef M2_VITA_RENDER_OPT
    if (x0 >= x1) return;
    // A completely filled span cannot contribute any pixel. Test four bytes
    // at a time with memcpy (valid for unaligned pointers); partial spans keep
    // the original per-pixel FP additions, including additions over occlusion.
    const u8 *filled = fill_.data() + size_t(y) * size_t(stride_) + size_t(x0);
    int remaining = x1 - x0;
    bool covered = true;
    while (remaining >= 4) {
        u32 word; std::memcpy(&word, filled, sizeof word);
        if (word != 0xffffffffu) { covered = false; break; }
        filled += 4; remaining -= 4;
    }
    if (covered) {
        while (remaining-- > 0) if (*filled++ != 0xff) { covered = false; break; }
        if (covered) return;
    }
#endif
    switch (renderer) {
    case 0: draw_scanline_solid<false>(y, x0, x1, start, dpdx, o); break;
    case 1: draw_scanline_solid<true>(y, x0, x1, start, dpdx, o); break;
    case 2: draw_scanline_tex<false>(y, x0, x1, start, dpdx, o); break;
    default: draw_scanline_tex<true>(y, x0, x1, start, dpdx, o); break;
    }
}

// poly.h render_triangle<3>, clip = {left, right, top, bottom} inclusive.
int vr2_frame = 0;
void Raster::render_triangle(const int *clip, int renderer, const Extra &o, const GeoVertex &_v1, const GeoVertex &_v2,
                             const GeoVertex &_v3) {
    const GeoVertex *v1 = &_v1, *v2 = &_v2, *v3 = &_v3;
    if (v2->y < v1->y) std::swap(v1, v2);
    if (v3->y < v2->y) {
        std::swap(v2, v3);
        if (v2->y < v1->y) std::swap(v1, v2);
    }
    const int32_t v1y = round_coordinate(v1->y);
    const int32_t v3y = round_coordinate(v3->y);
    const int32_t v1yclip = std::max(v1y, clip[2]);
    const int32_t v3yclip = std::min(v3y, clip[3] + 1);
    if (v3yclip - v1yclip <= 0) return;

    const float dxdy_v1v2 = (v2->y == v1->y) ? 0.0f : (v2->x - v1->x) / (v2->y - v1->y);
    const float dxdy_v1v3 = (v3->y == v1->y) ? 0.0f : (v3->x - v1->x) / (v3->y - v1->y);
    const float dxdy_v2v3 = (v3->y == v2->y) ? 0.0f : (v3->x - v2->x) / (v3->y - v2->y);

    std::array<float, 3> param_start, param_dpdx, param_dpdy;
    const float a00 = v2->y - v3->y, a01 = v3->x - v2->x, a02 = v2->x * v3->y - v3->x * v2->y;
    const float a10 = v3->y - v1->y, a11 = v1->x - v3->x, a12 = v3->x * v1->y - v1->x * v3->y;
    const float a20 = v1->y - v2->y, a21 = v2->x - v1->x, a22 = v1->x * v2->y - v2->x * v1->y;
    const float det = a02 + a12 + a22;
    if (std::abs(det) < 0.00001f) {
        for (int p = 0; p < 3; p++) param_dpdx[p] = 0.0f, param_dpdy[p] = 0.0f, param_start[p] = v1->p[p];
    } else {
        const float idet = 1.0f / det;
        for (int p = 0; p < 3; p++) {
            param_dpdx[p] = idet * (v1->p[p] * a00 + v2->p[p] * a10 + v3->p[p] * a20);
            param_dpdy[p] = idet * (v1->p[p] * a01 + v2->p[p] * a11 + v3->p[p] * a21);
            param_start[p] = idet * (v1->p[p] * a02 + v2->p[p] * a12 + v3->p[p] * a22);
        }
    }

    for (int32_t curscan = v1yclip; curscan < v3yclip; curscan++) {
        const float fully = float(curscan) + 0.5f;
        const float startx = v1->x + (fully - v1->y) * dxdy_v1v3;
        const float stopx = fully < v2->y ? v1->x + (fully - v1->y) * dxdy_v1v2 : v2->x + (fully - v2->y) * dxdy_v2v3;
        int32_t istartx = round_coordinate(startx), istopx = round_coordinate(stopx);
        if (istartx > istopx) std::swap(istartx, istopx);
        istartx = std::max(istartx, clip[0]);
        istopx = std::min(istopx, clip[1] + 1);
        if (istartx >= istopx) istartx = istopx = 0;
        const float fullstartx = float(istartx) + 0.5f;
        float start[3], dpdx[3];
        for (int p = 0; p < 3; p++) {
            start[p] = param_start[p] + fullstartx * param_dpdx[p] + fully * param_dpdy[p];
            dpdx[p] = param_dpdx[p];
        }
        scanline(renderer, curscan, istartx, istopx, start, dpdx, o);
    }
}

// poly.h render_polygon<NumVerts, 3>
template <int NumVerts>
void Raster::render_polygon(const int *clip, int renderer, const Extra &o, const GeoVertex *v) {
    int minv = 0, maxv = 0;
    for (int vertnum = 1; vertnum < NumVerts; vertnum++) {
        if (v[vertnum].y < v[minv].y) minv = vertnum;
        else if (v[vertnum].y > v[maxv].y) maxv = vertnum;
    }
    const int32_t miny = round_coordinate(v[minv].y);
    const int32_t maxy = round_coordinate(v[maxv].y);
    const int32_t minyclip = std::max(miny, clip[2]);
    const int32_t maxyclip = std::min(maxy, clip[3] + 1);
    if (maxyclip - minyclip <= 0) return;

    struct poly_edge {
        const GeoVertex *v1 = nullptr, *v2 = nullptr;
        float dxdy = 0;
        std::array<float, 3> dpdy{};
    };
    poly_edge fedgelist[NumVerts - 1], bedgelist[NumVerts - 1];
    poly_edge *edgeptr = &fedgelist[0];
    for (int curv = minv; curv != maxv; curv = (curv == NumVerts - 1) ? 0 : (curv + 1)) {
        edgeptr->v1 = &v[curv];
        edgeptr->v2 = &v[(curv == NumVerts - 1) ? 0 : (curv + 1)];
        if (edgeptr->v1->y == edgeptr->v2->y) continue;
        const float ooy = 1.0f / (edgeptr->v2->y - edgeptr->v1->y);
        edgeptr->dxdy = (edgeptr->v2->x - edgeptr->v1->x) * ooy;
        for (int p = 0; p < 3; p++) edgeptr->dpdy[p] = (edgeptr->v2->p[p] - edgeptr->v1->p[p]) * ooy;
        ++edgeptr;
    }
    edgeptr = &bedgelist[0];
    for (int curv = minv; curv != maxv; curv = (curv == 0) ? (NumVerts - 1) : (curv - 1)) {
        edgeptr->v1 = &v[curv];
        edgeptr->v2 = &v[(curv == 0) ? (NumVerts - 1) : (curv - 1)];
        if (edgeptr->v1->y == edgeptr->v2->y) continue;
        const float ooy = 1.0f / (edgeptr->v2->y - edgeptr->v1->y);
        edgeptr->dxdy = (edgeptr->v2->x - edgeptr->v1->x) * ooy;
        for (int p = 0; p < 3; p++) edgeptr->dpdy[p] = (edgeptr->v2->p[p] - edgeptr->v1->p[p]) * ooy;
        ++edgeptr;
    }

    const poly_edge *ledge, *redge;
    if ((fedgelist[0].v1 == bedgelist[0].v1 && fedgelist[0].dxdy < bedgelist[0].dxdy) ||
        (fedgelist[0].v1 != bedgelist[0].v1 && fedgelist[0].v1->x < bedgelist[0].v1->x)) {
        ledge = fedgelist;
        redge = bedgelist;
    } else {
        ledge = bedgelist;
        redge = fedgelist;
    }

    for (int32_t curscan = minyclip; curscan < maxyclip; curscan++) {
        const float fully = float(curscan) + 0.5f;
        while (fully > ledge->v2->y && fully < v[maxv].y) ++ledge;
        while (fully > redge->v2->y && fully < v[maxv].y) ++redge;
        const float startx = ledge->v1->x + (fully - ledge->v1->y) * ledge->dxdy;
        const float stopx = redge->v1->x + (fully - redge->v1->y) * redge->dxdy;
        int32_t istartx = round_coordinate(startx), istopx = round_coordinate(stopx);
        if (istartx > istopx) std::swap(istartx, istopx);
        istartx = std::max(istartx, clip[0]);
        istopx = std::min(istopx, clip[1] + 1);
        float start[3], dpdx[3];
        const float ldy = fully - ledge->v1->y;
        const float rdy = fully - redge->v1->y;
        const float oox = 1.0f / (stopx - startx);
        for (int p = 0; p < 3; p++) {
            const float lparam = ledge->v1->p[p] + ldy * ledge->dpdy[p];
            const float rparam = redge->v1->p[p] + rdy * redge->dpdy[p];
            const float d = (rparam - lparam) * oox;
            start[p] = lparam + (float(istartx) + 0.5f - startx) * d;
            dpdx[p] = d;
        }
        if (istartx >= istopx) istartx = istopx = 0;
        scanline(renderer, curscan, istartx, istopx, start, dpdx, o);
    }
}

template <bool Translucent>
void Raster::draw_scanline_solid(int32_t y, int32_t x0, int32_t x1, const float *, const float *, const Extra &o) {
    if (Translucent) return; // nothing to render
    u32 *const p = &dest_[size_t(y) * size_t(stride_)];
    u8 *const fill = &fill_[size_t(y) * size_t(stride_)];
    const u8 luma = o.luma >> 2;
    const u32 color = le16(mem_->palram, o.colorbase + 0x1000) & 0xffff;
    const u32 tr = gamma_[le16(mem_->colorxlat, 0x0000 / 2 + (((color >> 0) & 0x1f) << 8) + luma) & 0xff];
    const u32 tg = gamma_[le16(mem_->colorxlat, 0x4000 / 2 + (((color >> 5) & 0x1f) << 8) + luma) & 0xff];
    const u32 tb = gamma_[le16(mem_->colorxlat, 0x8000 / 2 + (((color >> 10) & 0x1f) << 8) + luma) & 0xff];
    const u32 c = rgb(tr, tg, tb);
    int x = x0;
    const int dx = o.checker ? 2 : 1;
    if (o.checker && !((x ^ y) & 1)) x++;
    for (; x < x1; x += dx)
        if (fill[x] == 0) p[x] = c, fill[x] = 0xff;
}

template <bool Translucent>
uint32_t Raster::fetch_bilinear_texel(const Extra &o, int32_t miplevel, int32_t u, int32_t v) const {
#ifdef M2_VITA_RENDER_OPT
    const auto &level = o.levels[miplevel + 1];
    const u32 tex_width = level.width, tex_height = level.height, tex_x = level.x, tex_y = level.y;
    const u32 *sheet = level.sheet;
    if (miplevel == -1) {
        u <<= 1 << o.utexminlod;
        v <<= 1 << o.utexminlod;
    } else {
        u >>= miplevel;
        v >>= miplevel;
    }
#else
    u32 tex_width, tex_height, tex_x, tex_y;
    const u32 *sheet;
    if (miplevel == -1) { // microtexture
        tex_width = 128;
        tex_height = 128;
        tex_x = o.utexx;
        tex_y = o.utexy;
        sheet = o.texsheet[1];
        u <<= 1 << o.utexminlod;
        v <<= 1 << o.utexminlod;
    } else {
        tex_width = o.texwidth >> miplevel;
        tex_height = o.texheight >> miplevel;
        tex_x = ((o.texx - 2048) >> miplevel) & 2047;
        tex_y = ((o.texy - 1024) >> miplevel) & 1023;
        sheet = o.texsheet[miplevel & 1];
        u >>= miplevel;
        v >>= miplevel;
    }
#endif
    if (o.texmirrorx && (u & s32(tex_width << 8))) u = ~u;
    if (o.texmirrory && (v & s32(tex_height << 8))) v = ~v;
    u -= 0x80;
    v -= 0x80;
    u32 ufrac = u32(u) & 0xff;
    u32 vfrac = u32(v) & 0xff;
    u32 u0 = u32(u >> 8) & (tex_width - 1);
    u32 u1 = (u0 + 1) & (tex_width - 1);
    u32 v0 = u32(v >> 8) & (tex_height - 1);
    u32 v1 = (v0 + 1) & (tex_height - 1);
    if (!o.texwrapx && u1 == 0) {
        if (ufrac >= 0x80) u0 = u1, u1++, ufrac = 0;
        else u1 = u0, u0--, ufrac = 0x100;
    }
    if (!o.texwrapy && v1 == 0) {
        if (vfrac >= 0x80) v0 = 0, v1++, vfrac = 0;
        else v1 = v0, v0--, vfrac = 0x100;
    }
#ifdef M2_VITA_RENDER_OPT
    const auto quad = read_texel_quad(tex_x, tex_y, u0, u1, v0, v1, sheet);
    u32 tex00 = quad.t00, tex01 = quad.t01, tex10 = quad.t10, tex11 = quad.t11;
#else
    u32 tex00 = u32(get_texel(tex_x, tex_y, int(u0), int(v0), sheet)) << 4;
    u32 tex01 = u32(get_texel(tex_x, tex_y, int(u1), int(v0), sheet)) << 4;
    u32 tex10 = u32(get_texel(tex_x, tex_y, int(u0), int(v1), sheet)) << 4;
    u32 tex11 = u32(get_texel(tex_x, tex_y, int(u1), int(v1), sheet)) << 4;
#endif
    if (Translucent) {
        if (tex00 != 0xf0) tex00 |= 0x00800000;
        if (tex01 != 0xf0) tex01 |= 0x00800000;
        if (tex10 != 0xf0) tex10 |= 0x00800000;
        if (tex11 != 0xf0) tex11 |= 0x00800000;
        if (tex00 == 0x000000f0) tex00 = tex01 & 0xff;
        if (tex01 == 0x000000f0) tex01 = tex00 & 0xff;
        if (tex10 == 0x000000f0) tex10 = tex11 & 0xff;
        if (tex11 == 0x000000f0) tex11 = tex10 & 0xff;
    }
    u32 tex0x = LERP(tex00, tex01, ufrac);
    u32 tex1x = LERP(tex10, tex11, ufrac);
    if (Translucent) {
        if (tex0x == 0x000000f0) tex0x = tex1x & 0xff;
        if (tex1x == 0x000000f0) tex1x = tex0x & 0xff;
    }
    return LERP(tex0x, tex1x, vfrac);
}

template <bool Translucent>
void Raster::draw_scanline_tex(int32_t y, int32_t x0, int32_t x1, const float *start, const float *dpdx, const Extra &o) {
#ifdef M2_VITA_RENDER_OPT
    // Building 128 shades for a four-pixel polygon is a regression. Short
    // spans retain the original lighting equations; wider spans amortize a
    // table and subsequent rows reuse it. This chooses work, not image quality.
    if (!o.shades && x1 - x0 >= 32) o.shades = shade_table(o);
    if (o.shades) { draw_tex_span<Translucent, true>(y, x0, x1, start, dpdx, o); return; }
#endif
    draw_tex_span<Translucent, false>(y, x0, x1, start, dpdx, o);
}

// how the SPEC VR2 core would colour a polygon (vr2_way 1: grey palette of the light level x colour + base; 0 the board's own)
int vr2_way = 0; std::vector<float> vr2_near; size_t vr2_glass_at = 0; u32 vr2_states = 0; static u32 vr2_last[4];
static void vr2_shades(const VideoMem &m, const u8 *gam, u32 color, u32 lumabase, u32 light, u32 *out) {
    const u32 at[3] = {(color & 31) << 8, 0x2000 + ((color >> 5 & 31) << 8), 0x4000 + ((color >> 10 & 31) << 8)}, gr[3] = {31 << 8, 0x2000 + (31 << 8), 0x4000 + (31 << 8)};
    const double top[3] = {31, 63, 31}; double c[3][16];
    for (int k = 0; k < 3; k++) {
        double X[16], Y[16], sx = 0, sy = 0, xx = 0, xy = 0;
        for (u32 i = 0; i < 16; i++) {
            const u32 g = std::min<u32>(u32(m.lumaram[(lumabase + (i << 3)) * 4]) * (light & 0xf0) / 256, 63), l = std::min<u32>(u32(m.lumaram[(lumabase + (i << 3)) * 4]) * light / 256, 63);
            X[i] = std::floor(gam[le16(m.colorxlat, gr[k] + g) & 0xff] / 255.0 * top[k] + 0.5) / top[k]; Y[i] = gam[le16(m.colorxlat, at[k] + l) & 0xff] / 255.0;
            sx += X[i], sy += Y[i], xx += X[i] * X[i], xy += X[i] * Y[i];
        }
        const double d = 16 * xx - sx * sx; double A = d > 1e-9 ? (16 * xy - sx * sy) / d : 0, B = (sy - A * sx) / 16;
        if (A > 1) A = 1, B = (sy - sx) / 16;
        if (A < 0) A = 0;
        if (B < 0) B = 0, A = std::min(1.0, xx > 0 ? xy / xx : 0.0);
        A = std::floor(A * 255 + 0.5) / 255, B = std::floor(B * 255 + 0.5) / 255;
        for (int i = 0; i < 16; i++) c[k][i] = std::min(1.0, X[i] * A + B) * 255;
    }
    for (u32 t = 0; t < 128; t++) {                 // (the filter works on the palette's colours, not on the shade's number)
        const u32 i = t >> 3, j = std::min<u32>(i + 1, 15); const double f = (t & 7) / 8.0; u32 v[3];
        for (int k = 0; k < 3; k++) v[k] = u32(c[k][i] * (1 - f) + c[k][j] * f + 0.5);
        out[t] = rgb(v[0], v[1], v[2]);
    }
}

// vr2_way 2: 64 coloured palettes chosen for the picture (after the Dreamcast version's "gain buckets" by the project's authors): each is one polygon colour's own curve with every channel
// brought to full; the others take the one that suits them best, times a colour plus a base colour. Chosen by the pixels each colour covers (vr2_seen, filled by way 0)
std::map<u32, u32> vr2_seen; static std::map<u32, std::array<u32, 128>> vr2_tab; static const VideoMem *plan_m; int vr2_need = 0, vr2_banks = 64;
struct Curve { double y[3][16] = {}; };
static double fit(const Curve &c, const Curve &p, double *A, double *B) {       // the squared error of c as p x A + B
    double e = 0, d_[3][16];
    for (int k = 0; k < 3; k++) {
        double sx = 0, sy = 0, xx = 0, xy = 0; const double *X = p.y[k], *Y = c.y[k];
        for (int i = 0; i < 16; i++) sx += X[i], sy += Y[i], xx += X[i] * X[i], xy += X[i] * Y[i];
        const double d = 16 * xx - sx * sx; double a = d > 1e-9 ? (16 * xy - sx * sy) / d : 0, b = (sy - a * sx) / 16;
        if (a > 1) a = 1, b = (sy - sx) / 16;
        if (a < 0) a = 0, b = sy / 16;
        if (b < 0) b = 0, a = std::min(1.0, xx > 0 ? xy / xx : 0.0);
        a = std::floor(a * 255 + 0.5) / 255, b = std::floor(b * 255 + 0.5) / 255; A[k] = a, B[k] = b;
        for (int i = 0; i < 16; i++) { const double q = std::min(1.0, X[i] * a + b) - Y[i]; e += q * q; d_[k][i] = q; }
    }
    for (int i = 0; i < 16; i++) { const double u = d_[0][i] - d_[1][i], v = d_[1][i] - d_[2][i]; e += 2 * (u * u + v * v); }      // (a tint shows more than a shade)
    return e;
}
static std::vector<Curve> vr2_fixed;       // way 2, one choice for a whole race: vr2_plan(.., 1) makes it from all that was seen, (.., 2) only gives each colour its best of them
// a course's table, made once (vr2_save after vr2_plan(.., 1)) and only looked up in play (vr2_load, then vr2_plan(.., 3)): the sets as RGB565, and for every colour seen
// its set and what the core multiplies with and adds, a byte for each of red, green, blue. A colour that is not in it is fitted when first met and kept
struct Pick { u32 key; u8 set, mul[3], add[3], pad; }; static std::map<u32, Pick> vr2_pick; int vr2_new, vr2_new_all; static int vr2_table;        // (vr2_table: another number for each table loaded)
static Pick pick_of(u32 key, const Curve &c) {
    // which set suits best: fit's own sums in single precision, a set given up as soon as it is worse than the best so far (0.2 ms a colour before, 80 of them at once when a scene changes)
    struct Sums { float x[3][16], sx[3], xx[3]; }; static std::vector<Sums> sums; static int of_table = -1; if (of_table != vr2_table || sums.size() != vr2_fixed.size()) { of_table = vr2_table; sums.resize(vr2_fixed.size());
        for (size_t j = 0; j < sums.size(); j++) for (int k = 0; k < 3; k++) { Sums &q = sums[j]; q.sx[k] = q.xx[k] = 0; for (int i = 0; i < 16; i++) { const float v = q.x[k][i] = float(vr2_fixed[j].y[k][i]); q.sx[k] += v, q.xx[k] += v * v; } } }
    float y[3][16], sy[3] = {}; for (int k = 0; k < 3; k++) for (int i = 0; i < 16; i++) y[k][i] = float(c.y[k][i]), sy[k] += y[k][i];
    float be = 1e9f; size_t bj = 0; for (size_t j = 0; j < sums.size(); j++) { const Sums &q = sums[j]; float e = 0, d_[3][16];
        for (int k = 0; k < 3 && e < be; k++) { const float *const X = q.x[k], *const Y = y[k]; float xy = 0; for (int i = 0; i < 16; i++) xy += X[i] * Y[i];
            const float d = 16 * q.xx[k] - q.sx[k] * q.sx[k]; float a = d > 1e-6f ? (16 * xy - q.sx[k] * sy[k]) / d : 0, b = (sy[k] - a * q.sx[k]) / 16;
            if (a > 1) a = 1, b = (sy[k] - q.sx[k]) / 16; if (a < 0) a = 0, b = sy[k] / 16; if (b < 0) b = 0, a = std::min(1.0f, q.xx[k] > 0 ? xy / q.xx[k] : 0.0f);
            a = float(int(a * 255 + 0.5f)) / 255, b = float(int(b * 255 + 0.5f)) / 255; for (int i = 0; i < 16; i++) { const float v = std::min(1.0f, X[i] * a + b) - Y[i]; e += v * v; d_[k][i] = v; } }
        if (e >= be) continue; for (int i = 0; i < 16; i++) { const float u = d_[0][i] - d_[1][i], v = d_[1][i] - d_[2][i]; e += 2 * (u * u + v * v); } if (e < be) be = e, bj = j; }
    double A[3], B[3]; fit(c, vr2_fixed[bj], A, B); Pick p{key, u8(bj), {}, {}, 0}; for (int k = 0; k < 3; k++) p.mul[k] = u8(A[k] * 255 + 0.5), p.add[k] = u8(B[k] * 255 + 0.5); return p;
}
bool vr2_save(const char *name) {
    FILE *f = std::fopen(name, "wb"); if (!f) return false; const u32 h[4] = {0x31435644, u32(vr2_fixed.size()), u32(vr2_pick.size()), 0}; std::fwrite(h, 4, 4, f);
    for (auto &c : vr2_fixed) for (int i = 0; i < 16; i++) { const u16 v = u16(u32(c.y[0][i] * 31 + 0.5) << 11 | u32(c.y[1][i] * 63 + 0.5) << 5 | u32(c.y[2][i] * 31 + 0.5)); std::fwrite(&v, 2, 1, f); }
    for (auto &p : vr2_pick) std::fwrite(&p.second, sizeof(Pick), 1, f); return std::fclose(f) == 0;
}
bool vr2_load(const char *name) {
    vr2_table++;
    FILE *f = std::fopen(name, "rb"); u32 h[4]; if (!f || std::fread(h, 4, 4, f) != 4 || h[0] != 0x31435644) return false; vr2_fixed.assign(h[1], Curve()); vr2_pick.clear();
    for (auto &c : vr2_fixed) for (int i = 0; i < 16; i++) { u16 v; if (std::fread(&v, 2, 1, f) != 1) return false; c.y[0][i] = (v >> 11) / 31.0, c.y[1][i] = (v >> 5 & 63) / 63.0, c.y[2][i] = (v & 31) / 31.0; }
    for (u32 i = 0; i < h[2]; i++) { Pick p; if (std::fread(&p, sizeof p, 1, f) != 1) return false; vr2_pick[p.key] = p; } std::fclose(f); return true;
}
// the same table without a file: each set is one polygon colour's own curve with every channel brought to full, and key[] says which colours (found once by vr2_plan; arcday/keys.cpp). The colours come from the
// board's memories m, so from the player's game; what each colour met is multiplied with is worked out when it is first met
bool vr2_make(const VideoMem &m, const u8 *gam, const u32 *key, int n) {
    static const double top[3] = {31, 63, 31}; vr2_table++; vr2_pick.clear(); vr2_fixed.assign(size_t(n), Curve()); if (!m.lumaram || !m.colorxlat) return false;      // (before the first picture, also after a state: to be made again)
    for (int j = 0; j < n; j++) { const u32 q = key[j], light = q >> 15 & 255, base = (q >> 23) << 7;
        for (int k = 0; k < 3; k++) { double *const y = vr2_fixed[size_t(j)].y[k], t = 0; for (u32 i = 0; i < 16; i++) { const u32 l = std::min<u32>(u32(m.lumaram[(base + (i << 3)) * 4]) * light / 256, 63); y[i] = gam[le16(m.colorxlat, 0x2000 * u32(k) + ((q >> (5 * k) & 31) << 8) + l) & 0xff] / 255.0; t = std::max(t, y[i]); }
            for (int i = 0; i < 16; i++) y[i] = t > 0 ? std::floor(y[i] / t * top[k] + 0.5) / top[k] : 0; } }
    return true;
}
void vr2_plan(const VideoMem &m, const u8 *gam, int fixed) {
    static const double top[3] = {31, 63, 31}; std::vector<u32> key; std::vector<Curve> want, pal; std::vector<double> w, best; std::vector<int> of;
    for (auto &q : vr2_seen) {
        const u32 color = q.first & 0x7fff, light = q.first >> 15 & 255, base = (q.first >> 23) << 7; Curve c, n;
        const u32 at[3] = {(color & 31) << 8, 0x2000 + ((color >> 5 & 31) << 8), 0x4000 + ((color >> 10 & 31) << 8)};
        for (int k = 0; k < 3; k++) { double t = 0; for (u32 i = 0; i < 16; i++) { const u32 l = std::min<u32>(u32(m.lumaram[(base + (i << 3)) * 4]) * light / 256, 63); c.y[k][i] = gam[le16(m.colorxlat, at[k] + l) & 0xff] / 255.0; t = std::max(t, c.y[k][i]); }
            for (int i = 0; i < 16; i++) n.y[k][i] = t > 0 ? std::floor(c.y[k][i] / t * top[k] + 0.5) / top[k] : 0; }
        key.push_back(q.first), want.push_back(c), pal.push_back(n), w.push_back(q.second), best.push_back(1e9), of.push_back(-1);
    }
    if (fixed == 2) {
        vr2_tab.clear(); double A[3], B[3];
        for (size_t i = 0; i < key.size(); i++) {
            size_t bj = 0; double be = 1e9; for (size_t j = 0; j < vr2_fixed.size(); j++) { const double e = fit(want[i], vr2_fixed[j], A, B); if (e < be) be = e, bj = j; }
            fit(want[i], vr2_fixed[bj], A, B); auto &o = vr2_tab[key[i]];
            for (u32 t = 0; t < 128; t++) { const u32 a = t >> 3, b = std::min<u32>(a + 1, 15); const double f = (t & 7) / 8.0; u32 v[3];
                for (int k = 0; k < 3; k++) { auto c = [&](u32 x) { return std::min(1.0, vr2_fixed[bj].y[k][x] * A[k] + B[k]) * 255; }; v[k] = u32(c(a) * (1 - f) + c(b) * f + 0.5); } o[t] = rgb(v[0], v[1], v[2]); }
        }
        vr2_need = int(key.size()); return;
    }
    if (fixed == 3) {
        vr2_tab.clear(); vr2_new = 0;
        for (size_t i = 0; i < key.size(); i++) {
            auto q = vr2_pick.find(key[i]); if (q == vr2_pick.end()) q = vr2_pick.emplace(key[i], pick_of(key[i], want[i])).first, vr2_new++, vr2_new_all++;
            const Pick &p = q->second; auto &o = vr2_tab[key[i]];
            for (u32 t = 0; t < 128; t++) { const u32 a = t >> 3, b = std::min<u32>(a + 1, 15); const double f = (t & 7) / 8.0; u32 v[3];
                for (int k = 0; k < 3; k++) { auto c = [&](u32 x) { return std::min(255.0, vr2_fixed[p.set].y[k][x] * p.mul[k] + p.add[k]); }; v[k] = u32(c(a) * (1 - f) + c(b) * f + 0.5); } o[t] = rgb(v[0], v[1], v[2]); }
        }
        vr2_need = int(key.size()); return;
    }
    if (key.size() > 5000) {      // the 5000 most seen
        std::vector<size_t> o(key.size()); for (size_t i = 0; i < o.size(); i++) o[i] = i;
        std::sort(o.begin(), o.end(), [&](size_t a, size_t b) { return w[a] > w[b]; }); o.resize(5000);
        std::vector<u32> k2; std::vector<Curve> a2, p2; std::vector<double> w2; for (size_t i : o) k2.push_back(key[i]), a2.push_back(want[i]), p2.push_back(pal[i]), w2.push_back(w[i]);
        key = k2, want = a2, pal = p2, w = w2, best.resize(5000), of.resize(5000);
    }
    const size_t N = key.size(); vr2_need = int(N); std::vector<float> E(N * N); double A[3], B[3];
    for (size_t i = 0; i < N; i++) for (size_t j = 0; j < N; j++) E[i * N + j] = float(fit(want[i], pal[j], A, B));
    for (int n = 0; n < vr2_banks && n < int(N); n++) {
        size_t bj = 0; double bg = -1;
        for (size_t j = 0; j < N; j++) { double g = 0; for (size_t i = 0; i < N; i++) if (E[i * N + j] < best[i]) g += w[i] * (std::min(best[i], 48.0) - E[i * N + j]); if (g > bg) bg = g, bj = j; }
        if (fixed) vr2_fixed.push_back(pal[bj]);
        for (size_t i = 0; i < N; i++) if (E[i * N + bj] < best[i]) best[i] = E[i * N + bj], of[i] = int(bj);
    }
    if (fixed) for (size_t i = 0; i < N; i++) vr2_pick[key[i]] = pick_of(key[i], want[i]);
    vr2_tab.clear();
    for (size_t i = 0; i < N; i++) {
        fit(want[i], pal[of[i]], A, B); auto &o = vr2_tab[key[i]];
        for (u32 t = 0; t < 128; t++) { const u32 a = t >> 3, b = std::min<u32>(a + 1, 15); const double f = (t & 7) / 8.0; u32 v[3];
            for (int k = 0; k < 3; k++) { auto c = [&](u32 x) { return std::min(1.0, pal[of[i]].y[k][x] * A[k] + B[k]) * 255; }; v[k] = u32(c(a) * (1 - f) + c(b) * f + 0.5); } o[t] = rgb(v[0], v[1], v[2]); }
    }
}

template <bool Translucent, bool Cached>
void Raster::draw_tex_span(int32_t y, int32_t x0, int32_t x1, const float *start, const float *dpdx, const Extra &o) {
    u32 *const p = &dest_[size_t(y) * size_t(stride_)];
    u8 *const fill = &fill_[size_t(y) * size_t(stride_)];
    float ooz = start[0], uoz = start[1], voz = start[2];
    float dooz = dpdx[0], duoz = dpdx[1], dvoz = dpdx[2];
#ifdef M2_VITA_RENDER_OPT
    const s32 max_level = o.max_level;
#else
    const s32 max_level = 30 - std::countl_zero(std::min(o.texwidth, o.texheight));
#endif
    u32 cr = 0, cg = 0, cb = 0;
    if constexpr (!Cached) {
        const u32 colorbase = le16(mem_->palram, o.colorbase + 0x1000) & 0x7fff;
        cr = (((colorbase >> 0) & 0x1f) << 8);
        cg = 0x4000 / 2 + (((colorbase >> 5) & 0x1f) << 8);
        cb = 0x8000 / 2 + (((colorbase >> 10) & 0x1f) << 8);
    }
    static u32 way_t[128], way_key = ~0u; static const VideoMem *way_m; static int way_n; extern int vr2_frame;
    const u32 key2 = (le16(mem_->palram, o.colorbase + 0x1000) & 0x7fff) | u32(o.luma) << 15 | (o.lumabase >> 7) << 23; u32 drawn = 0;
    if (vr2_way == 2) { auto q = vr2_tab.find(key2); if (q != vr2_tab.end()) std::copy(q->second.begin(), q->second.end(), way_t); way_key = ~0u; }
    else if (vr2_way) {
        const u32 col = le16(mem_->palram, o.colorbase + 0x1000) & 0x7fff, key = col | u32(o.luma) << 15 | (o.lumabase >> 7) << 23;
        if (key != way_key || way_m != mem_ || way_n != vr2_frame) vr2_shades(*mem_, gamma_, col, o.lumabase, o.luma, way_t), way_key = key, way_m = mem_, way_n = vr2_frame;
    }

    int x = x0;
    int dx = 1;
    if (o.checker) {
        if (!((x ^ y) & 1)) {
            x++;
            ooz += dooz;
            uoz += duoz;
            voz += dvoz;
        }
        dx = 2;
        dooz *= 2.0F;
        duoz *= 2.0F;
        dvoz *= 2.0F;
    }
    for (; x < x1; x += dx, ooz += dooz, uoz += duoz, voz += dvoz) {
        if (fill[x] > 0) continue;
        float const z = 1.0F / ooz;
        s32 const mml = -o.texlod + fast_log2(z);
        s32 const level = std::clamp(mml >> 7, 0, max_level);
        s32 const u = to_s32(uoz * z * 256.0F);
        s32 const v = to_s32(voz * z * 256.0F);
        u32 t = fetch_bilinear_texel<Translucent>(o, level, u, v);
        if (mml > 0 && level < max_level) {
            u32 const t2 = fetch_bilinear_texel<Translucent>(o, level + 1, u, v);
            s32 const frac = (mml & 127) << 1;
            t = LERP(t, t2, unsigned(frac));
        } else if (o.utex && mml < 0) {
            u32 const t2 = fetch_bilinear_texel<Translucent>(o, -1, u, v);
            s32 const frac = std::min(-mml >> o.utexminlod, 127);
            t = LERP(t, t2, unsigned(frac));
        }
        if (Translucent) {
            if (t < 0x00400000) continue;
            t &= 0xff;
        }
#ifdef M2_VITA_RENDER_OPT
        if constexpr (Cached) p[x] = o.shades[t >> 1];
        else
#endif
        if (vr2_way) p[x] = way_t[t >> 1];
        else {
            u8 luma = u8(u32(mem_->lumaram[(o.lumabase + (t >> 1)) * 4]) * o.luma / 256);
            luma = std::min(luma, u8(0x3f));
            const u32 tr = gamma_[le16(mem_->colorxlat, cr + luma) & 0xff];
            const u32 tg = gamma_[le16(mem_->colorxlat, cg + luma) & 0xff];
            const u32 tb = gamma_[le16(mem_->colorxlat, cb + luma) & 0xff];
            p[x] = rgb(tr, tg, tb);
        }
        fill[x] = 0xff; drawn++;
    }
    if (!vr2_way && drawn) vr2_seen[key2] += drawn;
}

// a picture as the core's own lists. Drawn back to front with "always" as the depth's rule, so the board's order holds and each pixel is coloured once (the core colours what is
// left at the end); see-through ones (colour 15) as punch-through against 1/z. ta: the parameters; vram: textures from tex_at on; pal: 64 sets of 16, RGB565
static u32 spread(u32 v) { u32 r = 0; for (int b = 0; b < 11; b++) r |= (v >> b & 1) << (2 * b); return r; }
static u32 lg8(u32 n) { u32 k = 0; while ((8u << k) < n) k++; return k; }
static std::array<u32, 3> vr2_texture(Vr2Scene &S, const VideoMem &m, const u16 *th, bool see) {
    const u32 w = std::min(32u << (th[0] & 7), 1024u), h = std::min(32u << (th[0] >> 3 & 7), 1024u), /* (2048 and 4096 can be written but are larger than the memory; a broken list had them, and 4096 x 4096 took 140 MB here: the program was killed) */ tx = 32u * (th[2] & 0x3f), ty = 32u * (th[2] >> 6 & 0x1f), sh = th[2] >> 12 & 1, n = std::min(std::max(w, h), 1024u);
    const std::array<u32, 5> key{w << 16 | h, tx, ty, sh, see}; auto q = S.tex.find(key); if (q != S.tex.end()) return q->second;
    const u32 *sheet[2] = {sh ? m.tex1 : m.tex0, sh ? m.tex0 : m.tex1}; const u32 at = (S.tex_end + 63) & ~63u, size = n * n * 2 / 3 + 64; if (at + size > S.vram.size()) throw std::runtime_error("textures: no room");
    static const u32 pt[11] = {3, 4, 8, 0x18, 0x58, 0x158, 0x558, 0x1558, 0x5558, 0x15558, 0x55558}; int top = 0; while ((1u << top) < n) top++;
    // every size first as plain rows of its own w x h, then laid out as the core wants it (twiddled, two dots a byte: the same column, an even and an odd row), repeated to a square
    static const auto sp = [] { std::array<u32, 1024> t; for (u32 i = 0; i < 1024; i++) t[i] = spread(i); return t; }(); static std::vector<u8> lev[11];
    { const u32 bx = (tx - 2048) & 2047, by = (ty - 1024) & 1023; auto &L = lev[top]; L.resize(w * h); u8 *o = L.data(); const u16 *const half = reinterpret_cast<const u16 *>(sheet[0]);     // (get_texel's rule two dots at a time: 2 x 2 of them are one of these; tx is always even)
        for (u32 y = 0; y < h; y++) { const u32 y2 = by + y, r0 = (y2 / 2) * 512, r1 = ((y2 ^ 1024) / 2) * 512; const int sh = y & 1 ? 0 : 8;
            for (u32 x = 0; x < w; x += 2) { const u32 x2 = bx + x, t = u32(half[(x2 < 1024 ? r0 + x2 / 2 : r1 + (x2 - 1024) / 2) & 0xfffff]) >> sh; *o++ = u8(t >> 4 & 15); *o++ = u8(t & 15); } } }
    // the small sizes all made by ourselves, each from the next larger (sums: nothing is rounded twice). The game's own are not used (2027-01-01): they lie one dot to the side of the largest. The board blends
    // from one size into the next and hides it; the core changes at once, and the road's white line had a step there. Under the board's last size (2 dots) lies something else anyway.
    // With holes: the same share of them in every size, where most of them are (the game's own small ones have closed them: far fences were white walls)
    static std::vector<u32> sum, gaps; sum.resize(w * h); u32 holes = 0; const u8 *const T = lev[top].data();
    if (see) { gaps.resize(w * h); for (u32 i = 0; i < w * h; i++) { const u32 c = T[i] == 15; gaps[i] = c, holes += c, sum[i] = c ? 0 : T[i]; } } else for (u32 i = 0; i < w * h; i++) sum[i] = T[i];
    const float part = float(holes) / float(w * h); u32 pw = w, ph = h;
    for (int k = top - 1; k >= 0; k--) {
        const u32 lw = std::max(pw / 2, 1u), lh = std::max(ph / 2, 1u), dx = pw > 1, dy = ph > 1 ? pw : 0, sx = 1 + dx, sy = ph > 1 ? 2 * pw : pw, dots = (w / lw) * (h / lh); auto &cell = lev[k]; cell.resize(lw * lh);
        auto four = [&](std::vector<u32> &a) { for (u32 y = 0; y < lh; y++) { const u32 *q = a.data() + y * sy; u32 *const o = a.data() + y * lw; for (u32 x = 0; x < lw; x++, q += sx) o[x] = q[0] + (dx ? q[1] : 0) + (dy ? q[dy] + (dx ? q[dy + 1] : 0) : 0); } };
        four(sum); if (see) four(gaps); pw = lw, ph = lh;
        if (!see) { for (u32 i = 0; i < lw * lh; i++) cell[i] = u8((sum[i] + dots / 2) / dots); continue; }
        static std::vector<std::pair<u32, u32>> open; open.clear();
        for (u32 i = 0; i < lw * lh; i++) { const u32 solid = dots - gaps[i]; cell[i] = u8(solid ? std::min((sum[i] + solid / 2) / solid, 14u) : 14u); open.push_back({gaps[i], i}); }
        std::stable_sort(open.begin(), open.end(), [](auto &a, auto &b) { return a.first > b.first; }); const size_t want = size_t(part * float(lw * lh) + 0.4f); for (size_t i = 0; i < want && i < open.size(); i++) cell[open[i].second] = 15;
    }
    S.vram[at] = S.vram[at + 1] = u8(lev[0][0] * 17);        // (the one dot of the last size: the core reads another half of the byte than the third, which left the farthest road black)
    for (int k = 1; k <= top; k++) {
        const u32 e = 1u << k; const int lv = top - k; const u32 lw = std::max(w >> lv, 1u), lh = std::max(h >> lv, 1u); const u8 *const L = lev[k].data(); u8 *const to = &S.vram[at + pt[k] / 2];
        for (u32 y = 0; y < e; y += 2) { const u8 *const a = L + (y & (lh - 1)) * lw, *const b = L + ((y + 1) & (lh - 1)) * lw; u8 *const r = to + sp[y] / 2; for (u32 x = 0; x < e; x++) { const u32 q = x & (lw - 1); r[sp[x]] = u8(a[q] | b[q] << 4); } }
    }
    if (see && std::getenv("MIPS")) { std::fprintf(stderr, "mips %ux%u board to level %d:", w, h, 30 - std::countl_zero(std::min(w, h))); for (int k = top; k >= 0; k--) { u32 c = 0, z = 0, e = 1u << k; for (u32 i = 0; i < e * e; i++) { const u32 o = pt[k] + i, t = S.vram[at + o / 2] >> 4 * (o & 1) & 15; c += t == 15; z += t; } std::fprintf(stderr, " %u:%u%%(%u)", e, c * 100 / (e * e), z / (e * e)); } std::fputc(10, stderr); }
    S.tex_end = at + size; S.made++; if (w != h) S.squared++;
    return S.tex[key] = {at, n, w << 16 | h};
}
static u32 fbits(float v) { u32 r; std::memcpy(&r, &v, 4); return r; }
uint64_t (*vr2_clock)(); uint64_t vr2_t_tex, vr2_t_pick; u32 vr2_n_tex, vr2_n_pick;      // (what a picture's new textures and new colours cost, with vr2_clock)
 int vr2_margin = 0; bool vr2_sky = true;
void vr2_scene(Vr2Scene &S, std::span<const GeoPoly> polys, int windows, const VideoMem &m, int cx, int cy, const u8 *gam) {
    // the board's order, back to front in each window; what is drawn, by the core's list: 0 opaque, 1 blended (chequered: half there), 2 with holes (colour 15)
    struct Key { int window; float z; u32 i; }; static std::vector<Key> order; static std::vector<u32> of[3]; order.clear(); for (auto &o : of) o.clear();
    static std::vector<u8> kind; kind.assign(polys.size(), 9);
    for (size_t i = 0; i < polys.size(); i++) { const GeoPoly &p = polys[i]; const int r = p.texheader[0] >> 13 & 3; if (p.window > windows || p.num_vertices < 3 || r == 1) continue;
        kind[i] = p.texheader[0] >> 15 & 1 ? 1 : r == 3 ? 2 : 0; order.push_back({int(p.window), float(p.z), u32(i)}); }
    std::sort(order.begin(), order.end(), [](const Key &a, const Key &b) { return a.window != b.window ? a.window < b.window : a.z != b.z ? a.z > b.z : a.i < b.i; });
    const float M = float(vr2_margin), N = 496 + 2 * M, X = 640.0f / N, Y = 480.0f / 384, CX = 62.0f / N;
    // each corner's 1/z times one number a polygon (the texture stays right), so that depth says what the board's order says; looked at in the middles of 8 x 8 cells and at the corners. An opaque one
    // is drawn over all earlier opaque ones anyway and has to beat only see-through ones (DS). So only the cells that a see-through one touches matter: those first (each row a word of 62 bits),
    // and an opaque one that touches none of them is done at once
    constexpr int CW = 62, CH = 48; struct Hit { u32 cell; float w, s; };      /* s: how much 1/z changes inside the cell (at most a twentieth): without it a shadow came through the tyre beside it in thin slivers, others in each picture */
    std::vector<float> &near = vr2_near; near.assign(polys.size(), 1.0f); static float D[CW * CH], DS[CW * CH]; std::memset(D, 0, sizeof D); std::memset(DS, 0, sizeof DS); uint64_t mask[CH] = {}; bool any = false;
    static std::vector<Hit> hits; size_t nh = 0;      /* (plain room, grown before a polygon: at most 8 corners and 6 triangles of all cells) */
     static std::vector<std::array<u32, 2>> span; span.assign(polys.size(), {0, 0}); float most = 1; u32 moved = 0;
    auto cells = [&](const GeoPoly &p, bool all) {
        if (hits.size() < nh + 8 + 8 * 128 + 6 * CW * CH) hits.resize(2 * nh + 8 + 8 * 128 + 6 * CW * CH);
        Hit *o = hits.data() + nh;
        const int nv = p.num_vertices; float x[8], y[8], w[8], lx = 1e9f, hx = -1e9f, ly = 1e9f, hy = -1e9f; const float ox = float(cx + p.center[0]), oy = float((384 - p.center[1]) + cy);
        for (int k = 0; k < nv; k++) { const float z = p.v[k].p[0] + std::numeric_limits<float>::min(); w[k] = 1.0f / z; x[k] = (ox + M + p.v[k].x / z) * CX; y[k] = (oy - p.v[k].y / z) / 8;
            lx = std::min(lx, x[k]), hx = std::max(hx, x[k]), ly = std::min(ly, y[k]), hy = std::max(hy, y[k]); }
        if (!(hx >= 0 && hy >= 0 && lx < CW && ly < CH)) return;
        if (!all) { const int a = int(std::max(0.0f, lx)), b = int(std::min(CW - 1.0f, hx)), c = int(std::max(0.0f, ly)), d = int(std::min(CH - 1.0f, hy)); const uint64_t q = (~0ull >> (63 - (b - a))) << a; bool t = false;
            for (int g = c; g <= d && !t; g++) t = mask[g] & q; if (!t) return; }
        for (int k = 0; k < nv; k++) if (x[k] >= 0 && y[k] >= 0 && x[k] < CW && y[k] < CH && (all || mask[int(y[k])] >> int(x[k]) & 1)) *o++ = {u32(y[k]) * CW + u32(x[k]), w[k], 0};
        // a see-through one along its edges too, a point a cell: a thin strip lies between the cells' middles, and what is drawn later did not know of it
        // (only strips longer than six cells and on average thinner than one and a half: for all of them it cost 2.5 ms a picture, from one cell on 1.0)
        bool thin = false; if (all) { const float e = std::max(hx - lx, hy - ly); if (e > 6) { float A = 0; for (int k = 0; k < nv; k++) { const int n = k + 1 < nv ? k + 1 : 0; A += x[k] * y[n] - x[n] * y[k]; } thin = std::fabs(A) < 3 * e; } }
        if (thin) for (int k = 0; k < nv; k++) { const int n = k + 1 < nv ? k + 1 : 0; const float dx = x[n] - x[k], dy = y[n] - y[k]; float a = 0, b = 1;
            for (auto [p, d, e] : {std::array<float, 3>{x[k], dx, float(CW)}, std::array<float, 3>{y[k], dy, float(CH)}}) { if (std::fabs(d) < 1e-6f) { if (p < 0 || p >= e) b = -1; continue; } const float q = -p / d, r = (e - p) / d; a = std::max(a, std::min(q, r)), b = std::min(b, std::max(q, r)); }
            if (!(a < b)) continue; const int m = std::min(128, 1 + int(std::max(std::fabs(dx), std::fabs(dy)) * (b - a)));
            for (int j = 0; j < m; j++) { const float f = a + (b - a) * (j + 0.5f) / m, px = x[k] + dx * f, py = y[k] + dy * f; if (px >= 0 && py >= 0 && px < CW && py < CH) { const float W = w[k] + (w[n] - w[k]) * f; *o++ = {u32(py) * CW + u32(px), W, std::min(std::fabs(w[n] - w[k]) * (b - a) / m, 0.05f * W)}; } } }
        for (int t = 1; t + 1 < nv; t++) {
            const float ax = x[0], ay = y[0], bx = x[t], by = y[t], qx = x[t + 1], qy = y[t + 1], A = (bx - ax) * (qy - ay) - (by - ay) * (qx - ax); if (!(std::fabs(A) > 1e-6f)) continue;
            const int x0 = int(std::max(0.0f, std::min({ax, bx, qx}))), x1 = int(std::min(CW - 1.0f, std::max({ax, bx, qx}))), y0 = int(std::max(0.0f, std::min({ay, by, qy}))), y1 = int(std::min(CH - 1.0f, std::max({ay, by, qy})));
            if (x1 < x0) continue; const uint64_t q = (~0ull >> (63 - (x1 - x0))) << x0;
            // (one division a triangle; b, c and 1/z go up by the same step from cell to cell)
            const float iA = 1.0f / A, bx1 = (qy - ay) * iA, by1 = -(qx - ax) * iA, cx1 = -(by - ay) * iA, cy1 = (bx - ax) * iA, wb = w[t] - w[0], wc = w[t + 1] - w[0], slope = 0.5f * (std::fabs(wb * bx1 + wc * cx1) + std::fabs(wb * by1 + wc * cy1));
            for (int gy = y0; gy <= y1; gy++) { uint64_t r = all ? q : q & mask[gy]; if (!r) continue; const float Y0 = gy + 0.5f - ay, b0 = Y0 * by1 + (0.5f - ax) * bx1, c0 = Y0 * cy1 + (0.5f - ax) * cx1;
                for (; r; r &= r - 1) { const int gx = __builtin_ctzll(r); const float b = b0 + gx * bx1, c = c0 + gx * cx1; if (b >= 0 && c >= 0 && b + c <= 1) { const float W = w[0] + wb * b + wc * c; *o++ = {u32(gy * CW + gx), W, std::min(slope, 0.05f * W)}; } } }
        }
        nh = size_t(o - hits.data());
    };
    for (auto &q : order) { of[kind[q.i]].push_back(q.i); if (bool(kind[q.i]) & (nh < 400000)) { /* (a limit, should a broken list hold very many see-through shapes as large as the screen: the rest keep their own depth) */ const u32 a = u32(nh); cells(polys[q.i], true); span[q.i] = {a, u32(nh)}; for (u32 h = a; h < nh; h++) mask[hits[h].cell / CW] |= 1ull << hits[h].cell % CW; any |= nh > a; } }
    if (any) for (auto &q : order) {
        const u32 i = q.i; const bool op = !kind[i]; const size_t keep = nh; u32 a = span[i][0], b = span[i][1]; if (op) cells(polys[i], false), a = u32(keep), b = u32(nh); if (a == b) continue;
        float k = 1; for (u32 j = a; j < b; j++) { const Hit &h = hits[j]; if (!(h.w > 0)) continue; const float over = (op ? DS[h.cell] : D[h.cell]) * 1.002f; const float low = op ? h.w - h.s : h.w; if (over > k * low) k = over / low; }     /* (a division only where it is beaten) */
        near[i] = k; moved += k > 1; most = std::max(most, k); for (u32 j = a; j < b; j++) { const Hit &h = hits[j]; D[h.cell] = op ? h.w * k : std::max(D[h.cell], h.w * k); if (!op) DS[h.cell] = std::max(DS[h.cell], (h.w + h.s) * k); }
        if (op) nh = keep;
    }
    if (vr2_clock) S.t_near = vr2_clock();
    static const bool say_near = std::getenv("NEAR"); if (say_near) std::fprintf(stderr, "depth: %u of %zu moved, by %g at most\n", moved, polys.size(), most);
    static const u32 mipd = std::getenv("MIPD") ? u32(std::atoi(std::getenv("MIPD"))) & 15 : 1u;       // the core's size choice: quarters of its own (4 = as the core would)
    // the lists. Room for all of them at once, then plain words one after the other
    fewer_states(polys, of[0], vr2_states); vr2_states = 0; size_t words = 8 * (3 + 3 * 5) + S.glass.size(); for (auto &q : order) words += 8 * (1 + size_t(polys[q.i].num_vertices)); words += 40 * (S.over.size() + S.flat.back.size() + S.flat.front.size() * (S.moves.empty() ? 1 : 49)); const size_t start = S.ta.size(); S.ta.resize(start + words); u32 *o = S.ta.data() + start;
    auto head = [&](u32 list, u32 isp, u32 tsp, u32 tcw, bool tex, bool off) { o[0] = 4u << 29 | list << 24 | 1u << 23 | (tex ? 8u : 0) | (off ? 4u : 0), o[1] = isp | (tex ? 1u << 25 : 0) | (off ? 1u << 24 : 0), o[2] = tsp, o[3] = tcw, o[4] = o[5] = o[6] = o[7] = 0;
        vr2_states += u32(((o[0] ^ vr2_last[0]) | (o[1] ^ vr2_last[1]) | (o[2] ^ vr2_last[2]) | (o[3] ^ vr2_last[3])) != 0); std::memcpy(vr2_last, o, 16); o += 8; };      /* (counted on the way, for vr2_states.h) */
    auto vert = [&](bool end, float x, float y, float z, float u, float v, u32 c, u32 a) { o[0] = 7u << 29 | (end ? 1u << 28 : 0), o[1] = fbits(x), o[2] = fbits(y), o[3] = fbits(z), o[4] = fbits(u), o[5] = fbits(v), o[6] = c, o[7] = a; o += 8; S.verts++; };
    auto flat = [&](u32 list, const Vr2Quad &q, float z, float dx = 0) { const bool holes = q.tex > 3; head(list, 7u << 29, 1u << 29 | 2u << 22 | 1u << 13 | (list ? 1u << 20 | 0u << 19 : 0) | 3u << 6 | 6u << 3 | 6u, (holes ? 0u : 1u) << 27 | S.flat_at[q.tex] / 8, true, false);
        const bool on = z < 1 && vr2_sky && vr2_margin; const float l = on && q.x0 <= 0 ? M : 0, r = on && q.x1 >= 639.9f ? M : 0, x0 = 320 + (q.x0 - 320) * (496 / N) + (dx - l) * X, x1 = 320 + (q.x1 - 320) * (496 / N) + (dx + r) * X, u = q.u - l / 512;
        const float U = q.still & 1 ? u : q.u + (q.x1 - q.x0) * (496 / 640.0f / 512) + r / 512, V = q.still & 2 ? q.v : q.v + (q.y1 - q.y0) * (384 / 480.0f / 512); vert(false, x0, q.y0, z, u, q.v, ~0u, 0), vert(false, x1, q.y0, z, U, q.v, ~0u, 0), vert(false, x0, q.y1, z, u, V, ~0u, 0), vert(true, x1, q.y1, z, U, V, ~0u, 0); };
    auto behind = [&](u32 list) { float z = 1e-5f; for (const Vr2Quad &q : S.flat.back) { if ((q.tex > 3) == (list == 4)) flat(list, q, z); z *= 1.001f; } };          // (one a little before the other, all of them behind the 3D)
    // the last colours and textures met, before the maps are asked
    struct PC { u32 key; Pick p; }; static std::vector<PC> pc(4096, PC{~0u, {}}); static int pc_of = 0; if (pc_of != vr2_table) pc_of = vr2_table, std::fill(pc.begin(), pc.end(), PC{~0u, {}}); struct TC { uint64_t key; std::array<u32, 3> t; }; if (S.near_tex.empty()) S.near_tex.assign(1024 * sizeof(TC) / 4, ~0u); TC *const tc = reinterpret_cast<TC *>(S.near_tex.data());
    for (u32 l = 0; l < 3; l++) {
        const u32 list = 2 * l; if (l != 1) behind(list);
        for (u32 i : of[l]) {
            const GeoPoly &p = polys[i]; const u16 *th = p.texheader; const int nv = p.num_vertices; const bool see = (th[0] >> 13 & 3) == 3, tex = th[0] >> 13 & 2, half = l == 1;
            const u32 color = le16(m.palram, (th[3] >> 6 & 0x3ff) + 0x1000) & 0x7fff; S.checker += half; S.clipped += p.viewport[0] > 0 || p.viewport[2] < 495;
            const u32 al = (half ? 0x80u : 0xffu) << 24; u32 tsp = (list ? 1u << 20 : 0) | (half ? 4u << 29 | 5u << 26 : 1u << 29) | 2u << 22, tcw = 0, mul = 0, add = 0; float su = 1, sv = 1;
            if (tex) {
                const uint64_t tk = uint64_t(th[0] & 63) << 32 | u32(th[2] & 0x1fff) << 1 | see; TC &T = tc[(tk ^ tk >> 7 ^ tk >> 32 << 3) & 1023]; if (T.key != tk) { const u32 made = S.made; const uint64_t t0 = vr2_clock ? vr2_clock() : 0; T.t = vr2_texture(S, m, th, see), T.key = tk; if (vr2_clock) vr2_t_tex += vr2_clock() - t0; vr2_n_tex += S.made - made; } const auto &t = T.t;
                const u32 k = lg8(t[1]), key = color | u32(p.luma) << 15 | u32(th[1] & 0xff) << 23; PC &C = pc[(key ^ key >> 11 ^ key >> 21) & 4095];
                if (C.key != key) { auto q = vr2_pick.find(key);
                    if (q == vr2_pick.end()) { const uint64_t t0 = vr2_clock ? vr2_clock() : 0; Curve c; const u32 at[3] = {(color & 31) << 8, 0x2000 + ((color >> 5 & 31) << 8), 0x4000 + ((color >> 10 & 31) << 8)};
                        for (int j = 0; j < 3; j++) for (u32 e = 0; e < 16; e++) c.y[j][e] = gam[le16(m.colorxlat, at[j] + std::min<u32>(u32(m.lumaram[((u32(th[1] & 0xff) << 7) + (e << 3)) * 4]) * p.luma / 256, 63)) & 0xff] / 255.0; q = vr2_pick.emplace(key, pick_of(key, c)).first; vr2_n_pick++; if (vr2_clock) vr2_t_pick += vr2_clock() - t0; }
                    C.key = key, C.p = q->second; }
                const Pick &P = C.p; mul = al | u32(P.mul[0]) << 16 | u32(P.mul[1]) << 8 | P.mul[2]; add = u32(P.add[0]) << 16 | u32(P.add[1]) << 8 | P.add[2];
                const u32 mx = th[0] >> 8 & 1, my = th[0] >> 9 & 1;   // (no clamping: the board repeats every texture, its "wrap" bits are only about the filter at the edge)
                // (mipd: the core's smaller sizes a quarter as early, its sharpest: with a half, the road's white lines went grey far ahead, the original's stay white; 2027-01-01)
                tsp |= mx << 18 | my << 17 | 1u << 13 | mipd << 8 | (list ? 3u : 1u) << 6 | k << 3 | k; tcw = 1u << 31 | 5u << 27 | u32(P.set) << 21 | t[0] / 8; su = 1.0f / (8 * t[1]), sv = su;
            } else { const u32 lu = p.luma >> 2; mul = al; for (int j = 0; j < 3; j++) mul |= u32(gam[le16(m.colorxlat, 0x2000 * u32(j) + ((color >> (5 * j) & 31) << 8) + lu) & 0xff]) << (16 - 8 * j); S.solid++; }
            head(list, (list ? 6u : 7u) << 29, tsp, tcw, tex, tex && add); (list ? S.pt : S.op)++;
            const float ox = float(cx + p.center[0]), oy = float((384 - p.center[1]) + cy);
            for (int k = 0; k < nv; k++) { const GeoVertex &v = p.v[k == 0 ? 0 : k & 1 ? (k + 1) / 2 : nv - k / 2]; const float z = v.p[0] + std::numeric_limits<float>::min();
                vert(k == nv - 1, (ox + M + v.x / z) * X, (oy - v.y / z) * Y, near[i] / z, v.p[1] * su, v.p[2] * sv, mul, add); }
        }
        if (l == 2 && S.moves.empty()) { float z = 1e6f; for (const Vr2Quad &q : S.flat.front) flat(4, q, z), z *= 1.0005f; }
        // some of it moved: each rectangle cut at the boxes' sides, the pieces inside one go with it (the lists' room: 'words')
        if (l == 2 && !S.moves.empty()) { float z = 1e6f; for (const Vr2Quad &q : S.flat.front) { float xs[8], ys[8]; int nx = 0, ny = 0; xs[nx++] = q.x0, ys[ny++] = q.y0; xs[nx++] = q.x1, ys[ny++] = q.y1;
                for (const Vr2Move &b : S.moves) { for (float x : {b.x0 * (640 / 496.0f), b.x1 * (640 / 496.0f)}) if (x > q.x0 && x < q.x1 && nx < 8) xs[nx++] = x; for (float y : {b.y0 * 1.25f, b.y1 * 1.25f}) if (y > q.y0 && y < q.y1 && ny < 8) ys[ny++] = y; }
                std::sort(xs, xs + nx), std::sort(ys, ys + ny); for (int i = 0; i + 1 < nx; i++) for (int k = 0; k + 1 < ny; k++) { if (xs[i + 1] <= xs[i] || ys[k + 1] <= ys[k]) continue; const float mx = (xs[i] + xs[i + 1]) / 2 * (496 / 640.0f), my = (ys[k] + ys[k + 1]) / 2 * 0.8f; float dx = 0; for (const Vr2Move &b : S.moves) if (mx > b.x0 && mx < b.x1 && my > b.y0 && my < b.y1) dx = b.dx;
                    const Vr2Quad p{q.tex, xs[i], ys[k], xs[i + 1], ys[k + 1], q.u + (xs[i] - q.x0) * (496 / 640.0f / 512), q.v + (ys[k] - q.y0) * (0.8f / 512)}; flat(4, p, z, dx); } z *= 1.0005f; } }
        if (l == 2) { float z = 2e7f; for (const Vr2Box &b : S.over) { head(4, 6u << 29, 1u << 29 | 2u << 22 | 1u << 20, 0, false, false); vert(false, b.x0, b.y0, z, 0, 0, b.c, 0), vert(false, b.x1, b.y0, z, 0, 0, b.c, 0), vert(false, b.x0, b.y1, z, 0, 0, b.c, 0), vert(true, b.x1, b.y1, z, 0, 0, b.c, 0); z = 3e7f; } }
        if (l == 1 && !S.glass.empty()) vr2_glass_at = size_t(o - S.ta.data()), std::memcpy(o, S.glass.data(), S.glass.size() * 4), o += S.glass.size();
        std::memset(o, 0, 32); o += 8;
    }
    S.ta.resize(size_t(o - S.ta.data()));
}
// (ARGB1555: 15 is the hole of the see-through ones; the opaque ones do not look at it)
void vr2_palette(u32 *out) { for (size_t j = 0; j < 64; j++) for (int i = 0; i < 16; i++) out[j * 16 + i] = j < vr2_fixed.size() ? (i < 15 ? 0x8000u : 0u) | u32(vr2_fixed[j].y[0][i] * 31 + 0.5) << 10 | u32(vr2_fixed[j].y[1][i] * 31 + 0.5) << 5 | u32(vr2_fixed[j].y[2][i] * 31 + 0.5) : 0; }

} // namespace rt
