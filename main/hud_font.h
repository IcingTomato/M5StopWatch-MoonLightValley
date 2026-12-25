#pragma once

#include <cstdint>

namespace hud {

// Tiny 5x7 fallback font (also used for compact badges/popups)
void drawTextInStrip(uint16_t* dst, int sx, int sy, int sw, int sh,
                     int tx, int ty, int scale, const char* text,
                     uint16_t fg_be, bool shadow = true, uint16_t shadow_be = 0);

// Authentic Stardew Valley bitmap font (ASCII 32..126, proportional kerning, falls back to 5x7)
int measureStardewText(const char* text, int scale = 1);
void drawStardewTextInStrip(uint16_t* dst, int sx, int sy, int sw, int sh,
                            int tx, int ty, int scale, const char* text,
                            uint16_t fg_be, bool shadow = true, uint16_t shadow_be = 0);

void fillRectInStrip(uint16_t* dst, int sx, int sy, int sw, int sh,
                     int rx, int ry, int rw, int rh, uint16_t color_be, bool darken_50 = false);

// Crisp nearest-neighbor fractional scaled blit with color-key transparency into a strip
void blitScaledInStrip(uint16_t* dst, int sx, int sy, int sw, int sh,
                       int dx, int dy, int dw, int dh,
                       const uint16_t* src, int src_w, int src_h, uint16_t transparent_be);

} // namespace hud
