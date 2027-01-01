// menu.h: a Model 2 program's lines in MiSTer's OSD, its save states' slots and its messages. Knows no game. Lines as in our other ports (osd.txt, put there by the start script: PND_OSD_MAP says where each one's bits are)
#pragma once
#include "state.h"
#include "counter.h"
#include "vr2_scene.h"
extern "C" {
#include "../game/port/runtime/dev.h"
int dev_input_keys(pnd_dev *d, uint32_t *pos, uint32_t *keys, int max);
}
#include <cstdlib>
#include <fcntl.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
extern "C" char **environ;
namespace rt {
class Menu {
    pnd_dev *d_; uint64_t was_ = 0; bool first_ = true; uint32_t pos_ = ~0u; int alt_ = 0; std::string dir_, name_, text_; int left_ = 0; pid_t copying_ = 0; int slot_ = 0; int clock_ = 0; Counter counter_;
    uint64_t word(bool pulsed) const { volatile uint32_t *c = static_cast<volatile uint32_t *>(dev_ptr(d_, PND_CTRL)) + (pulsed ? 0x2018 : 0x2010) / 4; return c[0] | uint64_t(c[1]) << 32; }
    static bool line(const char *n, int &bit, int &bits) { const char *m = std::getenv("PND_OSD_MAP"); const size_t k = std::strlen(n); for (; m && *m; m = std::strchr(m, ','), m = m ? m + 1 : nullptr) if (!std::strncmp(m, n, k) && m[k] == ':') return std::sscanf(m + k, ":%d:%d", &bit, &bits) == 2 && bit >= 0 && bit < 64; return false; }
    std::string file(int slot, bool ram) const { uint32_t h = 2166136261u; for (char q : dir_) h = (h ^ uint8_t(q)) * 16777619u; char b[64]; if (ram) { std::snprintf(b, sizeof b, "/tmp/%s_%08x_state%d.st", name_.c_str(), h, slot + 1); return b; } if (const char *e = std::getenv("STATE_FILES"); e && *e) return std::string(e) + "_" + std::to_string(slot + 1) + ".ss"; return dir_ + "/state" + std::to_string(slot + 1) + ".st"; }      // STATE_FILES (the start script): DIR/GAME, where MiSTer's own cores have theirs
    static bool collection() { char l[96]; bool on = false; FILE *f = std::fopen("/media/fat/pinedra/settings/all.cfg", "r"); while (f && std::fgets(l, sizeof l, f)) if (!std::strncmp(l, "overlay=", 8)) on = std::atoi(l + 8) == 1 || std::atoi(l + 8) == 2; if (f) std::fclose(f); return on; }      // Pinedra Collection's Performance overlay, as our other ports
public:
    int save = -1, load = -1; bool reset = false;          // what was asked for since the last look: a slot, 0 to 3
    Menu(pnd_dev *d, std::string name, std::string dir) : d_(d), dir_(std::move(dir)), name_(std::move(name)) {}
    int choice(const char *n) const { int b, k; return line(n, b, k) && k > 0 ? int(word(false) >> b & ((1u << k) - 1)) : 0; }          // 0: the first, or no such line
    void look() {
        const uint64_t now = word(true); if (first_) was_ = now; const int slot = choice("slot") & 3; int b, k; auto hit = [&](const char *n) { return line(n, b, k) && ((now ^ was_) >> b & 1); };
        if (hit("savestate")) save = slot; if (hit("loadstate")) load = slot; if (hit("reset")) reset = true; was_ = now;
        uint32_t key[32]; int n; while ((n = dev_input_keys(d_, &pos_, key, 32)) > 0) { for (int i = 0; i < n; i++) { const int code = key[i] & 0x1ff, down = key[i] >> 9 & 1; if ((code & 0xff) == 0x11) alt_ = down; else if (down && !first_) { const int s = code == 0x05 ? 0 : code == 0x06 ? 1 : code == 0x04 ? 2 : code == 0x0c ? 3 : -1; if (s >= 0) (alt_ ? save : load) = s; } } if (n < 32) break; }
        // the processor's clock: the start script sees /tmp/pnd_clock and sets it, the game goes on
        if (line("clock", b, k)) { const int c = choice("clock") & 3; if (!first_ && c != clock_) { static const int mhz[4] = {1000, 800, 1200, 1000}; if (FILE *f = std::fopen("/tmp/pnd_clock.new", "w")) { std::fprintf(f, "%d\n", mhz[c]); std::fclose(f); std::rename("/tmp/pnd_clock.new", "/tmp/pnd_clock"); } say("CPU Clock " + std::to_string(mhz[c]) + " MHz"); } clock_ = c; }
        first_ = false; if (copying_) { int st; if (waitpid(copying_, &st, WNOHANG) == copying_) { copying_ = 0; if (st) say("State not saved to SDCard"); else say("State " + std::to_string(slot_ + 1) + " saved"); } }
    }
    void say(const std::string &t) { text_ = t, left_ = 90; std::fprintf(stderr, "menu: %s\n", t.c_str()); }
    static long room_kb() { char l[128]; long kb = 1 << 30; FILE *f = std::fopen("/proc/meminfo", "r"); while (f && std::fgets(l, sizeof l, f)) if (std::sscanf(l, "MemAvailable: %ld", &kb) == 1) break; if (f) std::fclose(f); return kb; }
    // little memory left: straight to the card (also with "Savestates to SDCard: Off": better there than lost)
    // a state into memory first (/tmp), the card's copy after it by a program of its own
    void store(int slot, const std::vector<uint8_t> &b) {
        if (copying_) { say("Still saving"); return; } const bool low = room_kb() < 60 * 1024; const std::string c = file(slot, false), r = low ? c : file(slot, true); if (low) std::remove(file(slot, true).c_str()); FILE *f = std::fopen((r + ".new").c_str(), "wb"); const bool ok = f && std::fwrite(b.data(), 1, b.size(), f) == b.size(); if (f) std::fclose(f);
        if (!ok || std::rename((r + ".new").c_str(), r.c_str())) { std::remove((r + ".new").c_str()); say("State not saved"); return; } slot_ = slot; if (low || choice("stateto") == 1) { say("State " + std::to_string(slot + 1) + " saved"); return; } say("Save to state " + std::to_string(slot + 1));
        const std::string how = "cp '" + r + "' '" + c + ".new' && mv '" + c + ".new' '" + c + "' && sync"; const char *a[] = {"sh", "-c", how.c_str(), nullptr}; if (posix_spawnp(&copying_, "sh", nullptr, nullptr, const_cast<char **>(a), environ)) copying_ = 0, say("State not saved to SDCard");
    }
    // the file to go on from after a new start, its name in /tmp/NAME_load; false: the slot is empty
    template <class Fits> bool ask(int slot, Fits fits) { std::string r = file(slot, true); if (access(r.c_str(), R_OK)) r = file(slot, false); if (access(r.c_str(), R_OK)) { say("State " + std::to_string(slot + 1) + " is empty"); return false; } if (!fits(r.c_str())) { say("State " + std::to_string(slot + 1) + " could not be loaded"); return false; } FILE *f = std::fopen(("/tmp/" + name_ + "_load").c_str(), "w"); if (!f) return false; std::fprintf(f, "%s\n", r.c_str()); std::fclose(f); return true; }
    // the message as boxes over the picture, 5 x 7 letters; the line "fps": counter.h's panel
    void draw(Vr2Scene &S) {
        S.over.clear(); S.glass.clear(); static const bool forced = std::getenv("FPS") || collection(); if (forced || choice("fps") == 1) counter_.draw(S.glass); if (left_ <= 0) return;
        static const uint8_t F[26][5] = {{126,17,17,17,126}, {127,73,73,73,54}, {62,65,65,65,34}, {127,65,65,34,28}, {127,73,73,73,65}, {127,9,9,9,1}, {62,65,73,73,122}, {127,8,8,8,127}, {0,65,127,65,0}, {32,64,65,63,1}, {127,8,20,34,65}, {127,64,64,64,64}, {127,2,12,2,127}, {127,4,8,16,127}, {62,65,65,65,62}, {127,9,9,9,6}, {62,65,81,33,94}, {127,9,25,41,70},
            {70,73,73,73,49}, {1,1,127,1,1}, {63,64,64,64,63}, {31,32,64,32,31}, {63,64,56,64,63}, {99,20,8,20,99}, {7,8,112,8,7}, {97,81,73,69,67}},
            N[10][5] = {{62,81,73,69,62}, {0,66,127,64,0}, {98,81,73,73,70}, {34,65,73,73,54}, {24,20,18,127,16}, {39,69,69,69,57}, {62,73,73,73,48}, {1,97,25,5,3}, {54,73,73,73,54}, {6,73,73,73,62}}, DOT[5] = {0,96,96,0,0},
            L[26][5] = { {32,84,84,84,120}, {127,72,68,68,56}, {56,68,68,68,32}, {56,68,68,72,127}, {56,84,84,84,24}, {8,126,9,1,2}, {24,164,164,164,124}, {127,8,4,4,120}, {0,68,125,64,0}, {64,128,132,125,0}, {127,16,40,68,0}, {0,65,127,64,0}, {124,4,24,4,120}, {124,8,4,4,120}, {56,68,68,68,56}, {252,36,36,36,24}, {24,36,36,36,252}, {124,8,4,4,8}, {72,84,84,84,32}, {4,63,68,64,32}, {60,64,64,32,124}, {28,32,64,32,28}, {60,64,48,64,60}, {68,40,16,40,68}, {28,160,160,160,124}, {68,100,84,76,68} };
        auto put = [&](const std::string &t, float x, float y) {
            S.over.push_back({x - 8, y - 6, x + float(t.size()) * 12 + 6, y + 20, 0xff000000u});
            for (char q : t) { const uint8_t *g = q >= 'A' && q <= 'Z' ? F[q - 'A'] : q >= 'a' && q <= 'z' ? L[q - 'a'] : q >= '0' && q <= '9' ? N[q - '0'] : q == '.' ? DOT : nullptr; for (int c = 0; g && c < 5; c++) for (int r = 0; r < 8; r++) if (g[c] >> r & 1) { const int from = r; while (r < 7 && g[c] >> (r + 1) & 1) r++; S.over.push_back({x + float(c) * 2, y + float(from) * 2, x + float(c) * 2 + 2, y + float(r) * 2 + 2, 0xffffffffu}); } x += 12; } };
        if (left_ > 0) left_--, put(text_, 320 - float(text_.size()) * 6, 412);
    }
};
}
