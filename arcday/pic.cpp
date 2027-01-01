// pic.cpp: arcade Daytona's pictures drawn twice, as the board does and with the colours the SPEC VR2 core could give (raster_vr2.cpp): pic IMAGES FRAMES NVRAM SCRIPT OUT EVERY
#include "daytona.h"
#include "runtime/game_loop.h"
#include "tools/common/input_script.h"
#include "tools/common/nvram.h"
#include <cstdio>
#include <cmath>
#include <map>
#include <string>
#include <vector>
namespace rt { extern int vr2_way, vr2_frame, vr2_need, vr2_banks, vr2_new, vr2_new_all; bool vr2_save(const char *), vr2_load(const char *); extern std::map<uint32_t, uint32_t> vr2_seen; void vr2_plan(const VideoMem &, const uint8_t *, int); }
#include "../model2/gamma.h"
int main(int c, char **v) {
    if (c < 7) return 2;
    // FIXED=N: the race once through first, every 60th picture's colours gathered, then N sets chosen for all of it; the pictures after with those alone
    const int banks = std::getenv("FIXED") ? std::atoi(std::getenv("FIXED")) : 0; static uint8_t gam[256]; rt::gamma_curve(gam, std::getenv("GAMMA") ? std::atoi(std::getenv("GAMMA")) : 0);
    // SAVE=FILE: the course's table written after the first pass, and no pictures; LOAD=FILE: played with that table
    const char *save = std::getenv("SAVE"), *load = std::getenv("LOAD"); if (load && !rt::vr2_load(load)) return 3;
    try {
      for (int pass = banks && !load ? 0 : 1; pass < (save ? 1 : 2); pass++) {
        rt::GameLoop g(v[1]); tools::load_nvram(g, v[3]); g.board().video().set_external_3d(true); tools::Script s; s.load(!pass && std::getenv("TRAIN") ? std::getenv("TRAIN") : v[4]);      /* TRAIN=SCRIPT: the sets chosen from another race */
        const uint64_t n = std::strtoull(v[2], 0, 10), every = std::strtoull(v[6], 0, 10); uint32_t most = 0; rt::Raster A, B;
        for (uint64_t f = 1; f <= n; f++) {
            g.run_frame(s.at(g.board().frame()));
            g.board().io().drive_commands.clear(); if (g.sound()) g.sound()->take_fm(), g.sound()->take_pcm();
            const int mode = daytona::hold(g.board(), most);
            if (!pass) {
                if (mode == daytona::RACE && f % 60 == 30) { const auto &V = g.board().video(); rt::vr2_way = 0; A.render(V.gpu_polys(), V.gpu_windows(), V.gpu_mem(), V.crtc_x(), V.crtc_y(), 0, 495, 0, 383); }
                if (f == n) { rt::vr2_banks = banks; rt::vr2_plan(g.board().video().gpu_mem(), gam, 1); std::printf("%d colours in the race, %d sets chosen\n", int(rt::vr2_seen.size()), banks); if (save && !rt::vr2_save(save)) return 4; }
                continue;
            }
            if (f % every) continue;
            const auto &V = g.board().video(); const auto &P = V.gpu_polys(); const auto &m = V.gpu_mem(); rt::vr2_frame++;
            rt::vr2_seen.clear(); rt::vr2_way = 0; A.render(P, V.gpu_windows(), m, V.crtc_x(), V.crtc_y(), 0, 495, 0, 383);
            if (std::getenv("WAY")) rt::vr2_plan(m, gam, load ? 3 : banks ? 2 : 0); rt::vr2_way = std::getenv("WAY") ? 2 : 1; B.render(P, V.gpu_windows(), m, V.crtc_x(), V.crtc_y(), 0, 495, 0, 383); rt::vr2_way = 0;
            char name[300]; std::snprintf(name, sizeof name, "%s_%05llu.ppm", v[5], (unsigned long long)f);
            FILE *o = std::fopen(name, "wb"); if (!o) return 1; std::fprintf(o, "P6 992 384 255\n"); double e = 0; size_t k = 0, far = 0;
            for (int y = 0; y < 384; y++) {
                for (int w = 0; w < 2; w++) for (int x = 0; x < 496; x++) { const uint32_t q = (w ? B : A).pixels()[size_t(y) * (w ? B : A).stride() + x]; std::fputc(q >> 16 & 255, o), std::fputc(q >> 8 & 255, o), std::fputc(q & 255, o); }
                for (int x = 0; x < 496; x++) { const uint32_t a = A.pixels()[size_t(y) * A.stride() + x], b = B.pixels()[size_t(y) * B.stride() + x]; int d = 0; for (int i = 0; i < 24; i += 8) d = std::max(d, std::abs(int(a >> i & 255) - int(b >> i & 255))); e += d, far += d > 24, k++; }
            }
            std::fclose(o); std::printf("%6llu mode %2d: %zu polygons, mean difference %.2f of 255, over 24: %.2f %%, %d colour sets wanted, %d new\n", (unsigned long long)f, mode, P.size(), e / k, 100.0 * far / k, rt::vr2_need, load ? rt::vr2_new : 0); std::fflush(stdout);
        }
      }
    } catch (const std::exception &e) { std::fprintf(stderr, "pic: %s\n", e.what()); return 1; }
}
