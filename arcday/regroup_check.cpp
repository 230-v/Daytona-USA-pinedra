// regroup_check.cpp: how many states each picture of a race has (vr2_states.h), OLD=1: without the grouping (tests only): IMAGES NVRAM SCRIPT FIRST LAST [OUT: the lists of each, for states_check]
#include "racing_line.h"
#include "runtime/game_loop.h"
#include "../ref/daytona-arcade-recomp/tools/common/input_script.h"
#include "../ref/daytona-arcade-recomp/tools/common/nvram.h"
#include "../model2/vr2_scene.h"
#include "../model2/gamma.h"
#include "../model2/vr2_states.h"
#include "colours.h"
#include <memory>
namespace rt { bool vr2_make(const VideoMem &, const u8 *, const u32 *, int); }
int main(int c, char **v) {
    auto g = std::make_unique<rt::GameLoop>(v[1]); tools::load_nvram(*g, v[2]); g->board().video().set_external_3d(true); tools::Script s; s.load(v[3]); uint32_t most = 0, high = 0, over = 0; const int A = std::atoi(v[4]), B = std::atoi(v[5]); static uint8_t gam[256]; rt::gamma_curve(gam, 0); int course = -1;
    static rt::Vr2Scene S; S.vram.resize(0x1000000); S.tex_at = S.tex_end = 0x500000; uint64_t gen = 0;
    for (int f = 1; f <= B; f++) { g->run_frame(s.at(g->board().frame())); g->board().io().drive_commands.clear(); if (g->sound()) g->sound()->take_fm(), g->sound()->take_pcm(); daytona::hold(g->board(), most); if (f < A) continue;
        const auto &V = g->board().video(); const int k = g->board().read_byte(daytona::COURSE); if (k != course) rt::vr2_make(V.gpu_mem(), gam, daytona::COLOURS[k][0], 52), course = k; const auto M = V.gpu_mem(); if (M.tex_generation != gen) gen = M.tex_generation, S.tex.clear(), S.near_tex.clear(), S.tex_at = S.tex_end = 0x500000;
        S.ta.clear(); rt::vr2_scene(S, V.gpu_polys(), V.gpu_windows(), M, V.crtc_x(), V.crtc_y(), gam); high = std::max(high, rt::vr2_states); over += rt::vr2_states > 2028; if (c > 6) { char n[200]; std::snprintf(n, sizeof n, "%s/%05d.ta", v[6], f); if (FILE *o = std::fopen(n, "wb")) std::fwrite(S.ta.data(), 4, S.ta.size(), o), std::fclose(o); }
        if (f % 300 == 0 || (c > 6 && f % 6 == 0)) std::printf("%d: %zu polygons, %u states, %u saved\n", f, V.gpu_polys().size(), rt::vr2_states, rt::regroup.saved); }
    std::printf("most %u, over 2028: %u pictures\n", high, over);
}
