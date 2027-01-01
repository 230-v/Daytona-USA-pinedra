// line_drive.cpp: the player's car in a race, a line for each picture: picture, x, height, z, speed (tests only): IMAGES NVRAM SCRIPT PICTURES
#define private public
#include "runtime/game_loop.h"
#undef private
#include "racing_line.h"
#include "tools/common/input_script.h"
#include "tools/common/nvram.h"
#include <memory>
int main(int, char **v) {
    auto g = std::make_unique<rt::GameLoop>(v[1]); tools::load_nvram(*g, v[2]); g->board().video().set_external_3d(true); tools::Script s; s.load(v[3]); uint32_t most = 0;
    for (int f = 1, E = std::atoi(v[4]); f <= E; f++) { g->run_frame(s.at(g->board().frame())); g->board().io().drive_commands.clear(); if (g->sound()) g->sound()->take_fm(), g->sound()->take_pcm(); if (daytona::hold(g->board(), most) != daytona::RACE) continue;
        float c[3]; for (int i = 0; i < 3; i++) { const uint32_t w = g->board().read_dword(0x50519c + 4 * uint32_t(i)); std::memcpy(&c[i], &w, 4); } std::printf("%d %.2f %.2f %.2f %d\n", f, c[0], c[1], c[2], int(g->board().read_dword(0x505198) & 0xffff)); }
}
