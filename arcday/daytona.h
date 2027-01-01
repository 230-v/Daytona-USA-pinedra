// daytona.h: all that our own code knows of Daytona USA itself (Revision A). The board's part is in ../model2; another game gets a file like this one
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
namespace daytona {
constexpr uint32_t MODE = 0x5010a0, CLOCK = 0x5010d0;      // the game's mode (a byte; 22 race, 3 attract, 18 selection), the race's clock (32 bits, one down a frame)
constexpr uint32_t COURSE = 0x501460;                        // the course: 0 beginner, 1 expert, 2 advanced (a word; arcday/find_course.cpp)
// the cabinet's country, as the test menu's GAME SYSTEM page keeps it: a byte of the settings (128 bytes with a CRC-16/XMODEM of 0x0a on at 0x08; the same twice at the battery RAM's start).
// 0 USA (English, miles), 1 Japan (Japanese, km), 2 export (English, km). The menu's order: USA first, Japan, export
constexpr int COUNTRY = 0x1b; inline int country(int choice) { return choice == 1 ? 1 : choice == 2 ? 2 : 0; }
template <class Board> inline void set_country(Board &b, int c) {
    auto &s = b.io().eeprom; s[COUNTRY] = uint8_t(c); uint32_t k = 0; for (int i = 0x0a; i < 0x80; i++) { k ^= uint32_t(s[i]) << 8; for (int j = 0; j < 8; j++) k = k & 0x8000 ? (k << 1 ^ 0x1021) & 0xffff : k << 1; }
    s[8] = uint8_t(k), s[9] = uint8_t(k >> 8); auto &r = b.backup_ram(); for (int i = 0; i < 0x80; i++) r[i] = r[i + 0x80] = s[i];
}
// a cabinet that was never set up: one machine, not linked (the game's own first setting is a twin, which waits for its other half for ever). What the test menu's GAME SYSTEM page would write; the game adds its records
template <class Board> inline void first_settings(Board &b) {
    auto &s = b.io().eeprom; std::fill(s.begin(), s.end(), 0); static const struct { uint8_t at, v; } S[] = {{0, 'S'}, {1, 'E'}, {2, 'G'}, {3, 'A'}, {4, 0x40}, {5, 0x82}, {6, 2}, {0x10, 0x1a}, {0x11, 1}, {0x12, 1}, {0x13, 1}, {0x14, 1}, {0x15, 1}, {0x16, 1}, {0x1a, 1}, {0x1b, 1},
        {0x20, 1}, {0x30, 2}, {0x31, 2}, {0x32, 0x14}, {0x33, 0x1c}, {0x35, 1}, {0x37, 1}, {0x38, 4}, {0x39, 1}, {0x7c, 1}}; for (auto &q : S) s[q.at] = q.v;
    set_country(b, 0);
}
inline const char *table(int course) { return course == 0 ? "race_basic" : course == 1 ? "course_expert" : course == 2 ? "course_advanced" : nullptr; }          // its colour table (.vr2)
constexpr int RACE = 22, SKY = 2, PANEL = 0;               // the 2D layers in use in a race
// infinite time: the clock held at its highest while the race runs (for tests)
template <class Board> inline int hold(Board &b, uint32_t &most) {
    const int mode = b.read_byte(MODE); const uint32_t t = b.read_dword(CLOCK);
    if (mode != RACE) most = 0; else if (t > most) most = t; else if (t > 0) b.write_dword(CLOCK, most);
    return mode;
}
// the wider view in a race: laps and times go out to the left, position, condition (a dark box and the cars on it: polygons at the very front) and map (polygons too, at depth 0) to the right; the speed stays. A race is
// told by that box. (Where they lie: the reference project's kHudGroups and find_race_hud; banners run below both boxes, so that none is cut)
template <class Polys, class Moves> inline void outward(Polys &polys, int cx, int cy, float m, Moves &moves) {
    moves.clear(); if (m <= 0) return; float box[4]; int z = -1;
    auto lies = [&](const auto &p, float *b) { b[0] = b[2] = 1e9f, b[1] = b[3] = -1e9f; for (int i = 0; i < p.num_vertices; i++) { const float w = p.v[i].p[0] + 1e-30f, x = float(cx + p.center[0]) + p.v[i].x / w, y = float(384 - p.center[1] + cy) - p.v[i].y / w; b[0] = std::min(b[0], x), b[1] = std::max(b[1], x), b[2] = std::min(b[2], y), b[3] = std::max(b[3], y); } };
    for (const auto &p : polys) { if (p.z > 0x0fff || p.texheader[0] != 0x8000 || p.num_vertices < 3) continue; lies(p, box); if (box[0] >= 375 && box[1] <= 472 && box[2] >= 57 && box[3] <= 175 && box[1] - box[0] >= 60 && box[3] - box[2] >= 60) { z = int(p.z); break; } }
    if (z < 0) return; for (auto &p : polys) if (int(p.z) <= z && p.num_vertices) { float b[4]; lies(p, b); if (b[0] > 380 && b[1] < 475 && b[2] > 165 && b[3] < 295 || int(p.z) == z && b[0] >= box[0] - 1.5f && b[1] <= box[1] + 1.5f && b[2] >= box[2] - 1.5f && b[3] <= box[3] + 1.5f) p.center[0] = decltype(p.center[0] + 0)(p.center[0] + int(m)); }
    moves.push_back({0, 125, 0, 130, -m}); moves.push_back({352, 496, 0, 182, m});
}
}
