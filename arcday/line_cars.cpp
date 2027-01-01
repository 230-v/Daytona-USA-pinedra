// line_cars.cpp: where the cars of a race drive, for racing_path.py: every 4th picture, a line for each car: its number (0: the player's), x, height, z: IMAGES NVRAM SCRIPT PICTURES
#define private public
#include "runtime/game_loop.h"
#undef private
#include "racing_line.h"
#include "tools/common/input_script.h"
#include "tools/common/nvram.h"
#include <memory>
int main(int, char **v) {
    auto g = std::make_unique<rt::GameLoop>(v[1]); tools::load_nvram(*g, v[2]); g->board().video().set_external_3d(true); tools::Script s; s.load(v[3]); uint32_t most = 0;
    for (int f = 1, E = std::atoi(v[4]); f <= E; f++) { g->run_frame(s.at(g->board().frame())); g->board().io().drive_commands.clear(); if (g->sound()) g->sound()->take_fm(), g->sound()->take_pcm(); if (daytona::hold(g->board(), most) != daytona::RACE || f % 4) continue;
        for (uint32_t k = 0; k < 41; k++) { float c[3]; for (uint32_t i = 0; i < 3; i++) { const uint32_t w = g->board().read_dword(0x50519c + 0x300 * k + 4 * i); std::memcpy(&c[i], &w, 4); } if (std::fabs(c[0]) < 5000 && std::fabs(c[2]) < 5000 && std::fabs(c[1]) < 1000 && (c[0] != 0 || c[2] != 0)) std::printf("%u %.2f %.2f %.2f\n", k, c[0], c[1], c[2]); } }
}
