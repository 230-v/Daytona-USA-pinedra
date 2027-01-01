// panel.h: arcade Daytona's controls from a pad, and the sound board's sound to the device (both by game/port/arm/sdl_shim.c). Daytona's own
// stick or d-pad left/right: wheel; R2 or A: accelerator; L2 or B: brake; R1, L1: a gear up, down; X Y, d-pad up, down: the four view buttons (red, blue, yellow, green); Start; Select: a coin
#pragma once
#include "runtime/game_loop.h"
extern "C" {
#include <SDL3/SDL.h>
}
#include <algorithm>
#include <cmath>
#include <vector>
namespace daytona {
struct Panel {
    SDL_Gamepad *g = nullptr; float wheel = 0; int gear = 0; bool up = false, down = false, stick = false; int line = 0;      /* line: how often the right stick was pressed (the racing line on or off) */
    bool read(rt::Inputs &in) {
        if (!g) { int n = 0; SDL_JoystickID *id = SDL_GetGamepads(&n); if (n) g = SDL_OpenGamepad(id[0]); SDL_free(id); if (!g) return false; }
        auto b = [&](SDL_GamepadButton k) { return SDL_GetGamepadButton(g, k); }; auto press = [](bool on, uint8_t &port, uint8_t bit) { if (on) port &= uint8_t(~bit); };
        const float x = SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f, a = std::fabs(x) < 0.08f ? 0 : (std::fabs(x) - 0.08f) / 0.92f; float to = std::copysign(a * (0.55f + 0.45f * a), x);      // finer near the middle
        const int d = int(b(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) - int(b(SDL_GAMEPAD_BUTTON_DPAD_LEFT)); if (d) { to = float(d); wheel += std::clamp(to - wheel, -0.06f, 0.06f); } else if (a > 0) wheel = to; else wheel += std::clamp(-wheel, -0.12f, 0.12f);
        in.steer = uint8_t(std::clamp(128 + int(std::lround(wheel * 96)), 0x20, 0xe0));
        auto pedal = [&](SDL_GamepadAxis t, SDL_GamepadButton k) { const float p = (SDL_GetGamepadAxis(g, t) / 32767.0f - 0.08f) / 0.84f; return uint8_t(b(k) ? 0xe0 : 0x20 + int(std::clamp(p, 0.0f, 1.0f) * 0xc0)); };      // (the triggers by how far they are pressed, the buttons all the way)
        in.accel = pedal(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_GAMEPAD_BUTTON_SOUTH); in.brake = pedal(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_BUTTON_EAST);
        const bool u = b(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER), w = b(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER); if (u && !up) gear = std::min(gear + 1, 4); if (w && !down) gear = std::max(gear - 1, 1); up = u, down = w; { const bool k = b(SDL_GAMEPAD_BUTTON_RIGHT_STICK); line += k && !stick, stick = k; }
        static const uint8_t V[5] = {0, 2, 1, 6, 5}; in.in1 = uint8_t((in.in1 & ~0x70) | V[gear] << 4);
        press(b(SDL_GAMEPAD_BUTTON_BACK), in.in0, 0x01); press(b(SDL_GAMEPAD_BUTTON_START), in.in0, 0x10); press(b(SDL_GAMEPAD_BUTTON_WEST), in.in0, 0x20); press(b(SDL_GAMEPAD_BUTTON_NORTH), in.in0, 0x40);
        press(b(SDL_GAMEPAD_BUTTON_DPAD_UP), in.in0, 0x80); press(b(SDL_GAMEPAD_BUTTON_DPAD_DOWN), in.in1, 0x01); return true;
    }
};
// the two chips' sound, each at its own rate, as one stream of 16 bits at the samples' rate
struct Speaker {
    SDL_AudioStream *s = nullptr; double at = 0, step = 1; float last[2] = {}; std::vector<int16_t> out; double peak = 0; unsigned long clipped = 0, frames = 0;
    bool open(double fm, double pcm) { step = fm / pcm; const SDL_AudioSpec a{SDL_AUDIO_S16, 2, int(pcm + 0.5)}; s = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &a, nullptr, nullptr); if (s) SDL_ResumeAudioStreamDevice(s); return s; }
    void play(const std::vector<float> &fm, const std::vector<float> &pcm) {
        const size_t n = pcm.size() / 2, k = fm.size() / 2; out.resize(2 * n);
        for (size_t i = 0; i < n; i++) {                       // at: the place in fm, 0 the last one of the picture before
            const size_t j = size_t(at); const float f = float(at - double(j)); for (int c = 0; c < 2; c++) { const float a = j ? (k ? fm[2 * std::min(j - 1, k - 1) + size_t(c)] : 0) : last[c], b = k ? fm[2 * std::min(j, k - 1) + size_t(c)] : 0, v = (a + (b - a) * f + pcm[2 * i + size_t(c)]) * 32767.0f;
                peak = std::max(peak, double(std::fabs(v))); clipped += std::fabs(v) > 32767; out[2 * i + size_t(c)] = int16_t(std::clamp(v, -32768.0f, 32767.0f)); }
            at += step;
        }
        at -= double(k); if (at < 0 || at > 8) at = 0; if (k) last[0] = fm[2 * k - 2], last[1] = fm[2 * k - 1]; frames += n; if (s && n) SDL_PutAudioStreamData(s, out.data(), int(4 * n));
    }
};
}
