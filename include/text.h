// Status text for the round 160x160 screen: start-up and setup screens, and the PC preview.
#pragma once
#include <stdint.h>
#include <string.h>
#include "font.h"

namespace text {
#ifdef ELF_XL
const int TS = 240;                       // screen size in pixels
#else
const int TS = 160;
#endif
inline void put(uint16_t *buf, int x, int y, uint16_t c) { if (x >= 0 && x < TS && y >= 0 && y < TS) buf[y * TS + x] = c; }
// one line centred on cx. big: 12 x 20 cells; small: 8 x 16 cells
inline void draw(uint16_t *buf, int cx, int y, const char *s, uint16_t fg, bool big) {
  const int n = (int)strlen(s), cw = big ? 12 : 8, ch = big ? 20 : 16, x0 = cx - n * cw / 2;
  for (int i = 0; i < n; i++) {
    const uint8_t c = (uint8_t)s[i]; if (c < 32 || c > 126) continue;
    for (int r = 0; r < ch; r++) { const uint16_t bits = big ? FONT_BIG[c - 32][r] : FONT_SMALL[c - 32][r];
      for (int b = 0; b < cw; b++) if (bits & (1 << (cw - 1 - b))) put(buf, x0 + i * cw + b, y + r, fg); }
  }
}
// a few lines centred as a block; lines of 10 characters or fewer are drawn big
inline void lines(uint16_t *buf, const char *const *ls, int n, uint16_t bg, uint16_t fg) {
  for (int i = 0; i < TS * TS; i++) buf[i] = bg;
  int h = 0; for (int i = 0; i < n; i++) h += strlen(ls[i]) <= 10 ? 24 : 18;
  int y = TS / 2 - h / 2 + 1;
  for (int i = 0; i < n; i++) { const bool big = strlen(ls[i]) <= 10; draw(buf, TS / 2, y, ls[i], fg, big); y += big ? 24 : 18; }
}
}
