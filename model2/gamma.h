/* gamma.h: from the board's colour values to the screen's, chosen in the menu as in the Model 2 FPGA core: 0 "MAME" (black up to 64; its guess at how the cabinets' monitors were set), 1 off
   (the values as they are), 2 "Mild" (black up to 32). A course's colour table (.vr2) is made for one of them: NAME.vr2, NAME_off.vr2, NAME_mild.vr2 */
#pragma once
#include <algorithm>
#include <cstdint>
namespace rt {
inline void gamma_curve(uint8_t *t, int kind) { const double b = kind == 1 ? 0 : kind == 2 ? 32 : 64; for (int i = 0; i < 256; i++) t[i] = uint8_t(std::max((i - b) * 255 / (255 - b), 0.0)); }
inline const char *gamma_name(int kind) { return kind == 1 ? "_off" : kind == 2 ? "_mild" : ""; }
}
