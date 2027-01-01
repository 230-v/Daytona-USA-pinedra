// limiter.h: a sound chip's voices added up can go over its 16 bits (Daytona: up to six times, when the game starts one effect on many voices). The emulators cut that off, which is heard as a crackle. Here it is turned down
// for the moment instead: the gain goes down in the 1.4 ms before the peak (so long everything is held back) and comes back in about 60 ms. Below the limit nothing changes, to the bit. Knows no game
#pragma once
#include <algorithm>
#include <cmath>
namespace rt {
class Limiter {
    static constexpr int N = 64; float l_[N] = {}, r_[N] = {}, g_ = 1, to_ = 1, step_ = 0; int at_ = 0, hold_ = 0;
public:
    unsigned long turned = 0;      // samples made quieter
    void run(float *l, float *r, int n) {      // full scale is 1
        for (int i = 0; i < n; i++) {
            const float a = std::max(std::fabs(l[i]), std::fabs(r[i]));
            if (a > 1) { const float need = 1 / a; if (need < to_) to_ = need, step_ = std::max(step_, (g_ - to_) / N); hold_ = N + 1; }      // (it comes out N samples from now: the gain is there by then)
            if (hold_ > 0) { hold_--; g_ = std::max(to_, g_ - step_); } else if (g_ < 1) { g_ += (1.0005f - g_) * (1 / 1000.0f); to_ = g_, step_ = 0; if (g_ >= 1) g_ = to_ = 1; }
            const float x = l_[at_], y = r_[at_]; l_[at_] = l[i], r_[at_] = r[i]; at_ = (at_ + 1) % N; if (g_ < 1) { l[i] = std::clamp(x * g_, -1.0f, 1.0f), r[i] = std::clamp(y * g_, -1.0f, 1.0f); turned++; } else l[i] = x, r[i] = y;
        }
    }
};
}
