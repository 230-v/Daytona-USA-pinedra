// keys.cpp: for each course's colour table (.vr2) the 52 polygon colours whose own curves its sets are: keys IMAGES NVRAM SCRIPTDIR TABLEDIR > arcday/colours.h. With those numbers the program makes the
// tables itself, from the player's own game (raster_vr2.cpp, vr2_make). Also says when the board's two colour memories change
#include "daytona.h"
#include "runtime/game_loop.h"
#include "tools/common/input_script.h"
#include "tools/common/nvram.h"
#include "../model2/gamma.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <cmath>
typedef uint32_t u32; struct Pick { u32 key; uint8_t set, mul[3], add[3], pad; };
static u32 le(const uint8_t *p, u32 i) { return p[i * 2] | p[i * 2 + 1] << 8; }
int main(int, char **v) {
    const char *const C[3] = {"race_basic", "course_expert", "course_advanced"}; int bad = 0;
    std::printf("/* colours.h: made by keys.cpp. Which polygon colours the 52 colour sets of a course are made from (colour, light, curve: see vr2_make): numbers chosen by our own fitting, the colours themselves come from the player's game */\n#pragma once\n#include <cstdint>\nnamespace daytona {\ninline constexpr uint32_t COLOURS[3][3][52] = {      // course; gamma\n");
    for (int c = 0; c < 3; c++) {
        rt::GameLoop g(v[1]); tools::load_nvram(g, v[2]); g.board().video().set_external_3d(true); tools::Script s; s.load((std::string(v[3]) + "/" + C[c] + ".txt").c_str()); u32 was = 0;
        for (int f = 1; f <= 7000; f++) { g.run_frame(s.at(g.board().frame())); g.board().io().drive_commands.clear(); if (g.sound()) g.sound()->take_fm(), g.sound()->take_pcm();
            const auto &m = g.board().video().gpu_mem(); u32 h = 0; const uint8_t *l = reinterpret_cast<const uint8_t *>(m.lumaram), *x = reinterpret_cast<const uint8_t *>(m.colorxlat); for (u32 i = 0; i < 0x20000; i += 4) { u32 w; std::memcpy(&w, l + i, 4); h = h * 31 + w; } for (u32 i = 0; i < 0xc000; i += 4) { u32 w; std::memcpy(&w, x + i, 4); h = h * 31 + w; }
            if (h != was) std::fprintf(stderr, "%s: colour memories changed in picture %d (mode %d, course byte %d)\n", C[c], f, int(g.board().read_byte(daytona::MODE)), int(g.board().read_byte(daytona::COURSE))), was = h; }
        const auto &m = g.board().video().gpu_mem(); const uint8_t *x = reinterpret_cast<const uint8_t *>(m.colorxlat); std::printf("  {");
        for (int k = 0; k < 3; k++) {
            uint8_t gam[256]; rt::gamma_curve(gam, k); FILE *f = std::fopen((std::string(v[4]) + "/" + C[c] + rt::gamma_name(k) + ".vr2").c_str(), "rb"); u32 h[4]; if (!f || std::fread(h, 4, 4, f) != 4) return 2;
            std::vector<uint16_t> sets(h[1] * 16); std::fread(sets.data(), 2, sets.size(), f); std::vector<Pick> p(h[2]); std::fread(p.data(), sizeof(Pick), p.size(), f); std::fclose(f); std::printf("{");
            for (u32 j = 0; j < h[1]; j++) { u32 found = ~0u;
                for (auto &q : p) { const u32 color = q.key & 0x7fff, light = q.key >> 15 & 255, base = (q.key >> 23) << 7, at[3] = {(color & 31) << 8, 0x2000 + ((color >> 5 & 31) << 8), 0x4000 + ((color >> 10 & 31) << 8)}; static const double top[3] = {31, 63, 31}; u32 n[3][16];
                    for (int i = 0; i < 3; i++) { double y[16], t = 0; for (u32 e = 0; e < 16; e++) { const u32 l = std::min<u32>(u32(m.lumaram[(base + (e << 3)) * 4]) * light / 256, 63); y[e] = gam[le(x, at[i] + l) & 0xff] / 255.0; t = std::max(t, y[e]); } for (int e = 0; e < 16; e++) n[i][e] = t > 0 ? u32(std::floor(y[e] / t * top[i] + 0.5)) : 0; }
                    bool same = true; for (int e = 0; e < 16 && same; e++) same = (n[0][e] << 11 | n[1][e] << 5 | n[2][e]) == sets[j * 16 + e]; if (same) { found = q.key; break; } }
                if (found == ~0u) bad++; std::printf("%s0x%xu", j ? ", " : "", found); }
            std::printf("}%s", k < 2 ? ",\n   " : ""); std::fprintf(stderr, "%s gamma %d: %u sets, %u colours, not found so far: %d\n", C[c], k, h[1], h[2], bad); }
        std::printf("}%s\n", c < 2 ? "," : "");
    }
    std::printf("};\n}\n"); return bad ? 1 : 0;
}
