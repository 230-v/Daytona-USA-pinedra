// state.h: save states for the Model 2 engine. Knows no game. A state is a list of the board's own values and memories, each under its name with its size (parts.cpp): it holds no address of the program's, so that a later build reads it as well.
// A value that is new in a later build and not in the file stays as after a fresh start; one that has gone is passed over; one of another size: the state is refused. Never rename a part or change its meaning: give the new one a new name.
// It is laid over a fresh start's engine, before the first picture: the program ends and is started again to restore, nothing of the run before is left over
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <utility>
#include <string>
#include <vector>
namespace rt { class GameLoop; }
namespace rt::state {
struct Inside { Inside(); ~Inside(); bool was; };      // while one lives, this thread's `new` takes from the engine's own block of memory: around all that runs the engine
std::vector<uint8_t> take(GameLoop &g, const void *extra, size_t n);          // a state as bytes: only between two pictures, with nothing of the engine running. extra: what the program itself wants kept
bool fits(GameLoop &g, const char *file, size_t n);       // whole, of this game, and every part of it fits (looked at before the running game is left for it; changes nothing)
bool put(GameLoop &g, const std::vector<uint8_t> &b, void *extra, size_t n, std::string &why);       // over a fresh start; false: nothing was changed
size_t used();
// the board's images, in a block of their own
void keeping_on(bool);
template <class Images> Images images(const std::string &dir) {
    Images i; const std::pair<const char *, std::vector<uint8_t> *> F[] = {{"program", &i.program}, {"main_data", &i.main_data}, {"copro_tables", &i.copro_tables}, {"copro_data", &i.copro_data}, {"polygons", &i.polygons}, {"textures", &i.textures}, {"sound_program", &i.sound_program}, {"pcm1", &i.pcm1}, {"pcm2", &i.pcm2}};
    for (auto &f : F) { FILE *o = std::fopen((dir + "/" + f.first + ".bin").c_str(), "rb"); if (!o) continue; std::fseek(o, 0, SEEK_END); keeping_on(true); f.second->resize(size_t(std::ftell(o))); keeping_on(false); std::rewind(o); if (std::fread(f.second->data(), 1, f.second->size(), o) != f.second->size()) f.second->clear(); std::fclose(o); }
    return i;
}
}
