// live.cpp: arcade Daytona USA on the MiSTer's SPEC VR2 core: live IMAGES NVRAM TABLE.vr2 SCRIPT FRAMES (alphanu1's daytona-arcade-recomp, BSD-3-Clause, runs the game). So far: an input script, no sound put out
// Processor 0: the game, its geometry, the 2D layers' changed tiles. Processor 1: the lists of the picture before; the sound board on whichever has time. HOLD=1 infinite time, SHOTS=N,N,... pictures (shots/N.ppm), FREE=1 as fast as it can, LATES=1 every late picture and why (pictures by SHOTS stop it for 0.14 s each: not together)
#include <algorithm>
#include <array>
#include <atomic>
#include <bitset>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <pthread.h>
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#define private public                   // (the 2D layers' pens: vr2_scene.h)
#include "../model2/gamma.h"
#include "runtime/enhance.h"
#include "runtime/game_loop.h"
#include "runtime/rom_import.h"
#undef private
#include "daytona.h"
#include "colours.h"
#include "panel.h"
#include "racing_line.h"
#include "../model2/vr2_states.h"
#include "../model2/vr2_out.h"
#include "../model2/menu.h"
#include "tools/common/input_script.h"
#include "tools/common/nvram.h"
extern double snd_ms[2]; extern long snd_calls[2];          // (model2/sound_fast.py)
static double now(clockid_t c = CLOCK_MONOTONIC) { timespec t; clock_gettime(c, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void on_core(int c, int nice) { cpu_set_t s; CPU_ZERO(&s); CPU_SET(c, &s); sched_setaffinity(0, sizeof s, &s); setpriority(PRIO_PROCESS, pid_t(syscall(SYS_gettid)), nice); }
struct Times { std::vector<double> v; void add(double x) { v.push_back(x); } void say(const char *n) { if (v.empty()) return; std::sort(v.begin(), v.end()); std::printf("  %s %.1f/%.1f/%.1f", n, v[v.size() / 2], v[v.size() * 9 / 10], v.back()); v.clear(); } };
static const int swapped = std::getenv("SWAP") ? std::atoi(std::getenv("SWAP")) & 1 : 1;     // 1: the game on core 1, away from the system's interrupts
namespace rt { extern uint64_t (*vr2_clock)(), vr2_t_tex, vr2_t_pick; extern uint32_t vr2_n_tex, vr2_n_pick; }
// the player's own ROM zip, as MAME has it, read at every start (each file is checked by its CRC); the images then go where the save states want them (state.h)
static rt::M2Board::Images from_zip(const std::string &zip) {
    auto a = rt::import_rom_set(zip); rt::M2Board::Images b; auto put = [](std::vector<uint8_t> &to, std::vector<uint8_t> &of) { rt::state::keeping_on(true); to.resize(of.size()); rt::state::keeping_on(false); std::copy(of.begin(), of.end(), to.begin()); std::vector<uint8_t>().swap(of); };
    put(b.program, a.program), put(b.main_data, a.main_data), put(b.copro_tables, a.copro_tables), put(b.copro_data, a.copro_data), put(b.polygons, a.polygons), put(b.textures, a.textures), put(b.sound_program, a.sound_program), put(b.pcm1, a.pcm1), put(b.pcm2, a.pcm2); return b;
}
namespace rt { extern double sound_step; extern const void *geo_lent; }      // sound_step.py
int main(int c, char **v) {
    // live --check ZIP: is it the right ROM set? One line for each file that is not as it should be, before the core is loaded
    if (c == 3 && !std::strcmp(v[1], "--check")) { int bad = 0; try { for (auto &r : rt::check_rom_set(v[2])) if (!r.ok) std::printf("%s: %s\n", r.file.c_str(), r.problem.c_str()), bad++; } catch (const std::exception &e) { std::printf("%s\n", e.what()); return 1; } return bad ? 1 : 0; }
    if (c < 6) return 2; const bool files = std::getenv("TABLES") && rt::vr2_load(v[3]);      // (TABLES=1: the colour tables from files, for comparing)
    try {
        static uint8_t gam[256]; rt::gamma_curve(gam, 0); int curve = 0;
        const std::string from_ = v[1]; const double read0 = now(); auto img = from_.size() > 4 && from_.compare(from_.size() - 4, 4, ".zip") == 0 ? from_zip(from_) : rt::state::images<rt::M2Board::Images>(from_); std::printf("game files: %.0f ms\n", now() - read0); std::fflush(stdout); rt::GameLoop *made; { rt::state::Inside in; made = new rt::GameLoop(std::move(img)); made->board().video().set_external_3d(true); } rt::GameLoop &g = *made; if (!std::getenv("STATE_LOAD")) { rt::state::Inside in; tools::load_nvram(g, v[2]); } /* (a state has its own) */ tools::Script s; if (std::strcmp(v[4], "-")) s.load(v[4]); const uint64_t n = std::strtoull(v[5], 0, 10); uint32_t most = 0;
        std::vector<uint64_t> shots; if (const char *e = std::getenv("SHOTS")) { std::stringstream q(e); std::string w; while (std::getline(q, w, ',')) shots.push_back(std::stoull(w)); }
        uint32_t pal[1024]; rt::vr2_palette(pal); rt::Vr2Out out; if (!out.open(pal)) { std::fprintf(stderr, "no SPEC VR2 core\n"); return 3; } std::printf("core level %u, %u pictures before\n", dev_vr2_level(out.dev()), out.frames);
        { const auto t = rt::Counter::font(); out.place(rt::Counter::FONT, t.data(), 131072); }
        rt::Vr2Scene S; S.vram.resize(rt::Vr2Out::END); int half = 0; S.tex_at = S.tex_end = rt::Vr2Out::TEX[0]; uint64_t gen = 0;
        // the picture handed from one processor to the other: a copy of its polygons
        struct Job { std::span<const rt::GeoPoly> polys; std::vector<rt::GeoPoly> own;      /* polys: the engine's own list, lent (geo_ring.py); a copy only where something in it is moved */ int windows = 0, cx = 0, cy = 0; rt::VideoMem mem; rt::Vr2Flat flat; uint32_t at[12] = {}; uint64_t f = 0; double due = 0; bool quit = false, sky = true; int margin = 0; size_t line = 0;      /* line: so many words of S.glass are the racing line */ } job; std::mutex m; std::condition_variable cv; bool full = false; std::string err;
        Times T[8]; std::atomic<double> t_li{0}, t_so{0}, t_up{0}; const bool sound = !std::getenv("SILENT"), always = std::getenv("HOLD"), free_run = std::getenv("FREE");
        daytona::Speaker speaker; daytona::Panel panel; const bool play = std::getenv("PLAY"), tell = std::getenv("LATES"); if (sound && !std::getenv("MUTE")) speaker.open(g.sound()->fm_rate(), g.sound()->pcm_rate()); FILE *wav = std::getenv("SOUNDFILE") ? std::fopen(std::getenv("SOUNDFILE"), "wb") : nullptr;      // PLAY=1: the pad, not the script
        // the sound's packets, one picture's each, in their order: the processor that has time does them (the lists' one after its lists, the game's one instead of waiting)
        std::deque<rt::GameLoop::SoundPacket> heard; bool sounding = false; std::atomic<unsigned> helped{0}; const bool help = !std::getenv("NOHELP"), help2 = !std::getenv("NOHELP2"), pace = std::getenv("PACE"); static const double evenly = std::getenv("EVEN") ? std::atof(std::getenv("EVEN")) : 24; std::vector<std::pair<uint64_t, double>> shown;
        auto one = [&](std::unique_lock<std::mutex> &l) { sounding = true; auto p = std::move(heard.front()); heard.pop_front(); l.unlock(); const double d = now(); std::vector<float> fm, pcm; { rt::state::Inside in; p.execute(); fm = g.sound()->take_fm(), pcm = g.sound()->take_pcm(); } speaker.play(fm, pcm); if (wav) std::fwrite(speaker.out.data(), 2, speaker.out.size(), wav); t_so = now() - d; l.lock(); sounding = false; cv.notify_all(); };
        if (std::getenv("LATES")) rt::vr2_clock = [] { return uint64_t(now() * 1000); };
        std::thread w([&] { on_core(1 ^ swapped, -15); try { for (;;) { { std::unique_lock<std::mutex> l(m); for (;;) { cv.wait(l, [&] { return full || (!heard.empty() && !sounding); }); if (full) break; one(l); } } if (job.quit) return;
            const double a = now(); if (job.mem.tex_generation != gen) { gen = job.mem.tex_generation; S.tex.clear(); S.near_tex.clear(); half ^= 1; S.tex_at = S.tex_end = rt::Vr2Out::TEX[half]; }
            const uint32_t from = S.tex_end; S.ta.clear(); std::swap(S.flat, job.flat); std::memcpy(S.flat_at, job.at, sizeof S.flat_at); rt::vr2_margin = job.margin; rt::vr2_sky = job.sky; daytona::outward(job.own, job.cx, job.cy, float(job.margin), S.moves); rt::vr2_scene_or_none(S, rt::Vr2Out::TEX[half], job.polys, job.windows, job.mem, job.cx, job.cy, gam); { static rt::FewerStates fewer; static uint32_t most = 0, left = 0, over = 0; fewer.look(S.ta, rt::vr2_states + 20); most = std::max(most, fewer.before), left = std::max(left, fewer.after), over += fewer.before > fewer.MOST; if (pace && job.f % 600 == 0) std::printf("states: %u at most (of 2048), %u after, %u pictures had too many\n", most, left, over), most = left = over = 0; } if (job.line && !job.polys.empty() && rt::vr2_glass_at + job.line <= S.ta.size()) daytona::RacingLine::follow(S.ta.data() + rt::vr2_glass_at, job.line, job.polys, rt::vr2_near, float(job.cx), float(job.cy), float(job.margin)); const double b = now(); if (std::getenv("LATES") && b - a > 25) std::printf("lists %.1f ms at %llu: %u textures %.1f ms, %u colours %.1f ms, %u KB\n", b - a, (unsigned long long)job.f, rt::vr2_n_tex, rt::vr2_t_tex / 1e3, rt::vr2_n_pick, rt::vr2_t_pick / 1e3, (S.tex_end - from) >> 10); rt::vr2_n_tex = rt::vr2_n_pick = 0; rt::vr2_t_tex = rt::vr2_t_pick = 0;
            out.textures(S, from);
            // handed over evenly: each picture 'evenly' ms after its turn began, not as soon as its lists are ready (between 19 and 27 ms: seen as unevenness when things pass the camera). The sound is made in the time before
            if (evenly > 0 && !free_run) { if (job.due - now() > t_so + 0.5) { std::unique_lock<std::mutex> l(m); if (!heard.empty() && !sounding) one(l); } const double left = job.due - now(); if (left > 0 && left < 40) { timespec t{0, long(left * 1e6)}; nanosleep(&t, 0); } }
            out.show(S); rt::pace.add(now()); if (pace) shown.push_back({job.f, now()}); if (std::find(shots.begin(), shots.end(), job.f) != shots.end()) { char q[64]; std::snprintf(q, sizeof q, "shots/%05llu.ppm", (unsigned long long)job.f); out.shot(out.frames, q); std::snprintf(q, sizeof q, "shots/%05llu.ta", (unsigned long long)job.f); if (FILE *o = std::fopen(q, "wb")) std::fwrite(S.ta.data(), 4, S.ta.size(), o), std::fclose(o); }
            const double d = now(); t_li = b - a, t_up = d - b; { std::lock_guard<std::mutex> l(m); full = false; } cv.notify_all(); } } catch (const std::exception &e) { err = e.what(); std::lock_guard<std::mutex> l(m); full = false; job.quit = true; cv.notify_all(); } });
        // PACE=1: what the screen really took: every 600 refreshes, how many showed the picture of the one before once more
        std::atomic<bool> watching{pace}; std::thread eye([&] { uint32_t n = out.takes(), base = out.taken(); int turns = 0, same = 0, row = 0, most_ = 0, missed = 0; double t0 = now(); while (watching) { usleep(1500); const uint32_t k = out.takes(); if (k == n) continue; missed += int((k - n) & 0xff) - 1; n = k; usleep(200); const uint32_t b = out.taken(); if (b == base) same++, row++, most_ = std::max(most_, row); else row = 0; base = b; if (++turns == 600) { const double z = now(); std::printf("screen: %.2f refreshes a second, %d of 600 without a new picture, %d in a row at most, %d not looked at\n", 600e3 / (z - t0), same, most_, missed); std::fflush(stdout); t0 = z, turns = same = most_ = missed = 0; } } });
        struct Eye { std::atomic<bool> &on; std::thread &t; ~Eye() { on = false; if (t.joinable()) t.join(); } } eye_{watching, eye};
        struct Stop { std::function<void()> f; ~Stop() { f(); } } stop{[&] { if (!w.joinable()) return; { std::unique_lock<std::mutex> l(m); cv.wait(l, [&] { return !full; }); job.quit = true; full = true; } cv.notify_all(); w.join(); }};      // an error in the engine: the other processor's part is ended first
        // the menu, the slots, and what a state keeps of ours. AT=N: a state is saved there and the program goes on; STATE_LOAD=FILE: from there
        const char *sd = std::getenv("SAVE"); rt::Menu menu(out.dev(), "daytonaarc", sd ? sd : v[2]); struct Kept { uint64_t f; int gear; uint32_t most; int course; } kept{0, 0, 0, -1}; int course = -1; uint64_t first = 1; const uint64_t save_at = std::getenv("AT") ? std::strtoull(std::getenv("AT"), 0, 10) : 0; std::string tables = v[3]; tables.resize(tables.find_last_of('/') + 1);
        auto quiet = [&](std::unique_lock<std::mutex> &l) { cv.wait(l, [&] { return !full && heard.empty() && !sounding; }); };      // nothing of the engine runs
        auto colours = [&](int k) { const char *n = daytona::table(k); if (!n || k == course) return; bool made = true; { std::unique_lock<std::mutex> l(m); quiet(l); if (files) rt::vr2_load((tables + n + rt::gamma_name(curve) + ".vr2").c_str()); else { uint8_t t[256]; rt::gamma_curve(t, curve); made = rt::vr2_make(g.board().video().gpu_mem(), t, daytona::COLOURS[k][curve], 52); } rt::vr2_palette(pal); out.palette(pal); } if (!made) { course = -1; return; } course = k; std::printf("course %d: %s's colours\n", k, n); };
        if (const char *e = std::getenv("STATE_LOAD")) { const double a = now(); std::vector<uint8_t> b; if (FILE *i = std::fopen(e, "rb")) { std::fseek(i, 0, SEEK_END); b.resize(size_t(std::ftell(i))); std::rewind(i); if (std::fread(b.data(), 1, b.size(), i) != b.size()) b.clear(); std::fclose(i); }
            std::string why; if (rt::state::put(g, b, &kept, sizeof kept, why)) { first = kept.f, panel.gear = kept.gear, most = kept.most; colours(kept.course); const char *q = std::strrchr(e, '.'); menu.say(q && q > e && q[-1] >= '1' && q[-1] <= '4' ? std::string("Restore state ") + q[-1] : "Restore state"); std::printf("state: %.1f MB laid in, %.0f ms\n", b.size() / 1e6, now() - a); } else { rt::state::Inside in; tools::load_nvram(g, v[2]); menu.say("State could not be loaded"); std::fprintf(stderr, "state: %s: %s\n", e, why.c_str()); } }
        const auto region = [&] { const char *e = std::getenv("REGION"); return std::clamp(e ? std::atoi(e) : int(menu.choice("region")), 0, 2); }; const int region_was = region();      // (another one starts the game again; a state keeps the one it was made with)
        if (first == 1) { rt::state::Inside in; if (access((std::string(v[2]) + "/ioboard_eeprom.bin").c_str(), R_OK)) daytona::first_settings(g.board()), std::printf("first start: one cabinet, not linked\n"); daytona::set_country(g.board(), daytona::country(region_was)); std::printf("country %d\n", daytona::country(region_was)); }
        int leave = 0; std::vector<uint8_t> kept_ram(g.board().backup_ram().begin(), g.board().backup_ram().end());
        on_core(0 ^ swapped, -10); const double start = now(), board_step = 1000 / rt::GameLoop::kFrameHz; double step = board_step; double next = start, was = start; unsigned late = 0;
        for (uint64_t f = first; f <= n && err.empty(); f++) {
            menu.look(); const bool hold = always || menu.choice("time"); if (f == save_at) menu.save = 0;
            for (bool paused = false;;) {
                if (menu.reset || region() != region_was) leave = 9; if (menu.load >= 0) { if (menu.ask(menu.load, [&](const char *q) { std::unique_lock<std::mutex> l(m); quiet(l); return rt::state::fits(g, q, sizeof(Kept)); })) leave = 10; menu.load = -1; } if (leave) break;
                if (menu.save >= 0) { const double a = now(); kept = {f, panel.gear, most, course}; std::vector<uint8_t> b; { std::unique_lock<std::mutex> l(m); quiet(l); b = rt::state::take(g, &kept, sizeof kept); } const double z = now(); menu.store(menu.save, b); menu.save = -1; std::printf("state: %.1f MB, taken in %.0f ms, in memory after %.0f\n", b.size() / 1e6, z - a, now() - a); }
                if (menu.choice("pause") != 1) { if (paused) next = now(); break; } paused = true; usleep(10000); menu.look();
            }
            if (play && (leave || f % 1200 == 0) && !std::equal(kept_ram.begin(), kept_ram.end(), g.board().backup_ram().begin())) kept_ram.assign(g.board().backup_ram().begin(), g.board().backup_ram().end()), tools::save_nvram(g, sd ? sd : v[2]);      // records and settings
            if (leave) break;
            // how far the scenery is drawn (0: as the game does, 1 and 2: more cells of the course around the car; the road's own 14 sections stay)
            { static const char *const e = std::getenv("DRAW"); const int want = std::clamp(e ? std::atoi(e) : int(menu.choice("draw")), 0, 2); if (want != rt::Enhance::draw_distance) rt::Enhance::draw_distance = want, std::printf("draw distance %d\n", want); }
            // the menu's "Speed": 60 pictures a second instead of the board's 57.52: even on a 60 Hz screen. The game goes 4 in 100 faster, the music and the sounds keep their speed
            { static const char *const e = std::getenv("HZ60"); const double want = (e ? std::atoi(e) : int(menu.choice("rate"))) == 1 ? 1000 / 60.0 : board_step; if (want != step) { std::unique_lock<std::mutex> l(m); quiet(l); rt::sound_step = want / 1000; step = want; std::printf("%.2f pictures a second\n", 1000 / step); } }
            // 16:9 (a trial): 94 of the board's dots more on each side for the 3D, the flat layers in the middle as they are; the screen is told to fill (the core's own word for "Full screen", for as long as the core runs)
            { static const char *const e = std::getenv("WIDE"); const int want = (e ? std::atoi(e) < 0 ? int(f / 500 & 1) : std::atoi(e) : int(menu.choice("wide"))) ? 94 : 0; auto &B = g.board(); if (want != B.geo_->wide_margin_) B.geo_->set_wide_margin(want), out.fill(want), std::printf("wide %d\n", want); B.scenery_.width = 496 + 2 * want; }
            // the menu's gamma: the 3D's by the course's other table, the 2D layers' palette worked out again (also after a state from another choice)
            { const int want = std::getenv("GAMMA") ? std::atoi(std::getenv("GAMMA")) : menu.choice("gamma"); auto &V = g.board().video(); if (want != curve || V.gamma_[128] != gam[128]) { std::unique_lock<std::mutex> l(m); quiet(l); rt::gamma_curve(gam, curve = want); std::memcpy(V.gamma_, gam, 256); const auto &M = V.gpu_mem(); if (M.palram && M.colorxlat) for (uint32_t i = 0; i < 0x2000; i++) V.palette_w(i, M.palram, M.colorxlat); course = -1; std::printf("gamma %d\n", want); } }
            if (f == 20) course = -1;          // (the board's colour memories are filled in picture 15)
            colours(g.board().read_byte(daytona::COURSE));
            const double a = now(), a0 = now(CLOCK_THREAD_CPUTIME_ID); rt::Inputs in = play ? rt::Inputs() : s.at(g.board().frame()); if (play) panel.read(in); rt::GameLoop::SoundPacket packet; rt::geo_cameras_n = 0; { rt::state::Inside inside; packet = g.run_frame_sound_packet(in); g.board().io().drive_commands.clear(); }
            if (course < 0) colours(g.board().read_byte(daytona::COURSE));      // (the first picture, also after a state)
            if (hold) daytona::hold(g.board(), most); const double b = now(), b0 = now(CLOCK_THREAD_CPUTIME_ID); const auto &V = g.board().video();
            { std::unique_lock<std::mutex> l(m); while (full) { if (help && !heard.empty() && !sounding) helped++, one(l); else cv.wait(l, [&] { return !full || (help && !heard.empty() && !sounding); }); } } if (!err.empty()) break;
            const double d = now(); T[2].add(t_li), T[3].add(t_up), T[4].add(t_so);
            out.flat(V, job.flat, job.at); const double e = now();
            { const auto &p = V.gpu_polys(); if (g.board().geo_->wide_margin_ > 0) job.own = p, job.polys = job.own, rt::geo_lent = nullptr; else job.polys = p, rt::geo_lent = p.data(); } job.windows = V.gpu_windows(), job.cx = V.crtc_x(), job.cy = V.crtc_y(), job.mem = V.gpu_mem(), job.f = f, job.due = next + evenly, job.margin = g.board().geo_->wide_margin_, job.sky = V.gpu_windows() < 2 && V.gpu_polys().size() >= 50; menu.draw(S);
            // the racing line (racing_line.h): the menu's line or the right stick pressed
            job.line = 0; { static daytona::RacingLine way(std::getenv("LINES_DIR") ? std::getenv("LINES_DIR") : ""); static const bool forced = std::getenv("LINE"); static std::vector<daytona::LineQuad> quads; static std::vector<uint32_t> words;
              if ((forced || menu.choice("line") == 1) != bool(panel.line & 1) && g.board().read_byte(daytona::MODE) == daytona::RACE && !job.polys.empty()) { int x = 0, y = 0, k = 0; for (const auto &p : job.polys) { if (!k) x = p.center[0], y = p.center[1]; k += p.center[0] == x && p.center[1] == y ? 1 : -1; }      /* the view's middle: most polygons have it */
                  way.make(g.board(), g.board().read_byte(daytona::COURSE), float(job.cx + x), float(384 - y + job.cy), float(job.margin), quads); words.clear(); way.words(quads, words); S.glass.insert(S.glass.begin(), words.begin(), words.end()); job.line = words.size(); } }
            { std::lock_guard<std::mutex> l(m); full = true; if (sound) heard.push_back(std::move(packet)); } cv.notify_all(); const double h = now();
            rt::pace.cpu = float(b0 - a0); T[0].add(b - a), T[1].add(b0 - a0), T[5].add(d - b), T[6].add(e - d), T[7].add(h - e);
            next += step; if (help && !free_run) { std::unique_lock<std::mutex> l(m); while (!heard.empty() && !sounding && (heard.size() > 1 || next - now() > 9 || (help2 && t_li + t_up + t_so > 14.5 && next - now() > t_so + 0.7))) helped++, one(l); }      /* (the second rule: the other processor would be full with its lists and the sound, and it fits here) */ const double left = next - now(); if (!free_run) { if (left > 0) { timespec t{0, long(left * 1e6)};
                    // at 60: in step with the screen's own refresh (59.9 or 60.0): up to 1.5 ms before the time it is looked for, and the time set to it
                    if (step != board_step && left > 1.5) { t.tv_nsec = long((left - 1.5) * 1e6); nanosleep(&t, 0); const uint32_t k = out.takes(); while (out.takes() == k && now() < next + 1) usleep(150); const double z = now(); next = z < next + 1 ? z : next + 0.5; }      /* (not seen: half a millisecond later each time, until it is) */
                    else nanosleep(&t, 0); } else { late++; if (tell) std::printf("late %llu by %.1f: game %.1f (its own %.1f) waiting %.1f 2D %.1f copy %.1f; before: lists %.1f to the core %.1f sound %.1f; %zu polygons\n", (unsigned long long)f, -left, b - a, b0 - a0, d - b, e - d, h - e, double(t_li), double(t_up), double(t_so), job.polys.size()); if (left < -50) next = now(); } }
            if (f % 600 == 0) { const double z = now(); std::printf("%6llu mode %d: %.1f a second, %u late, %u sounds by the game's processor;", (unsigned long long)f, int(g.board().read_byte(daytona::MODE)), 600e3 / (z - was), late, helped.exchange(0)); static const char *const N[8] = {"game", "(its own)", "lists", "to the core", "sound", "waiting", "2D", "copy"}; for (int i = 0; i < 8; i++) T[i].say(N[i]);
                std::printf("  FM %.1f, PCM %.1f in %ld turns", snd_ms[0] / 600, snd_ms[1] / 600, snd_calls[1] / 600); snd_ms[0] = snd_ms[1] = 0, snd_calls[1] = 0;
                std::printf(" ms (median/90%%/most), %zu polygons, %u KB of textures\n", job.polys.size(), (S.tex_end - S.tex_at) >> 10); std::fflush(stdout); was = now(); late = 0; }
        }
        { std::unique_lock<std::mutex> l(m); cv.wait(l, [&] { return !full; }); job.quit = true; full = true; } cv.notify_all(); w.join(); // how even the pictures came, as a 60 Hz screen sees it: of its turns, how many got no new picture (the board's 57.52 a second alone make 4.1 in 100), and how many pictures were never seen; the best of ten phases
        if (pace && shown.size() > 1000) for (size_t a = 600; a + 600 <= shown.size(); a += 600) { int none = 1 << 30, lost = 0, row = 0; const double v = 1000 / 60.0; for (int ph = 0; ph < 10; ph++) { int e = 0, l = 0, r = 0, most_ = 0; size_t i = a; for (double t = shown[a].second + v * ph / 10; i < a + 600; t += v) { int k = 0; while (i < a + 600 && shown[i].second <= t) i++, k++; if (!k) e++, r++, most_ = std::max(most_, r); else l += k - 1, r = 0; } if (e < none) none = e, lost = l, row = most_; }
            std::printf("pace to %llu: %d turns without a new picture (25 at best, 0 at 60 Hz), %d in a row at most, %d pictures unseen\n", (unsigned long long)shown[a + 599].first, none, row, lost); }
        std::printf("sound: %lu frames, loudest %.0f, %lu clipped\n", speaker.frames, speaker.peak, speaker.clipped); if (wav) std::fclose(wav); if (!err.empty()) { std::fprintf(stderr, "live: %s\n", err.c_str()); return 1; }
        if (leave) { std::fflush(stdout); _exit(leave); }          // 9: again from the beginning, 10: again from the state in /tmp/daytonaarc_load (run.sh)
    } catch (const std::exception &e) { std::fprintf(stderr, "live: %s\n", e.what()); return 1; }
}
extern "C" int pnd_core(int role) { return role; }     // (pnd_dev.c: which processor for which part)
