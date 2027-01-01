// jit_check.cpp: the arcade program run picture by picture, a check sum of each: jit_check IMAGES NVRAM SCRIPT PICTURES. Two builds (code written beforehand; the translators) must print the same.
#include <algorithm>
#include <array>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#define private public
#include "runtime/game_loop.h"
#undef private
#include "tools/common/input_script.h"
#include "tools/common/nvram.h"
#include <cstdio>
#include <cstdlib>
#include <ctime>
extern "C" __attribute__((weak)) void i960_jit_stats(unsigned long *);
static uint32_t sum(const void *p, size_t n) { const uint32_t *w = static_cast<const uint32_t *>(p); uint32_t a = 1, b = 0; for (size_t i = 0; i < n / 4; i++) a = a * 31 + w[i], b += a; return a ^ b; }
static double ms() { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
int main(int, char **v) {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    try {
        rt::GameLoop g(v[1], getenv("SOUND") != nullptr); tools::load_nvram(g, v[2]); tools::Script s; s.load(v[3]); const int n = atoi(v[4]); auto &B = g.board(); B.video().set_external_3d(true);
        const bool speed = getenv("SPEED"); double t0 = ms(); std::vector<double> t;
        for (int f = 1; f <= n; f++) {
            const double a = ms(); g.run_frame(s.at(B.frame())); t.push_back(ms() - a); B.io().drive_commands.clear(); uint32_t snd = 0;
            if (g.sound()) { auto x = g.sound()->take_fm(); auto y = g.sound()->take_pcm(); snd = sum(x.data(), x.size() * sizeof x[0]) ^ sum(y.data(), y.size() * sizeof y[0]) * 7; }
            if (speed) { if (f % 600 == 0) { std::sort(t.begin(), t.end()); printf("%d: %.2f ms, 9 of 10 under %.2f\n", f, t[t.size() / 2], t[t.size() * 9 / 10]); t.clear(); } continue; }
            auto &c = *g.cpu_; printf("%d ip %x n %llu regs %08x ac %x work %08x ram %08x tex %08x polys %zu tgp %08x st %x snd %08x\n", f, c.m_IP, (unsigned long long)g.ls_->count, sum(c.m_r, 128), c.m_AC, sum(B.work_.data(), B.work_.size()), sum(B.ram_.data(), B.ram_.size()),
                f % 20 ? 0 : sum(B.tex0_.data(), B.tex0_.size()), B.video().gpu_polys().size(), sum(B.tgp_.tgp_.data, sizeof B.tgp_.tgp_.data), B.tgp_.tgp_.st, snd);
        }
        if (i960_jit_stats) { unsigned long q[3]; i960_jit_stats(q); fprintf(stderr, "i960: %lu pieces, %lu instructions, %lu KB\n", q[0], q[1], q[2] >> 10); }
        fprintf(stderr, "%.0f ms\n", ms() - t0);
    } catch (const std::exception &e) { fprintf(stderr, "jit_check: %s\n", e.what()); return 1; }
}
