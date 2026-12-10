// For the bench only (built with -DPEEKER_BENCH, /cmd?bench=1): the door swing as first written, with floats per pixel
// and trig per column, to compare on the chips with include/sweep.h (whole numbers per pixel). Kept only for the timing: it is the same
// scene without the falling snow and the glint, rows rounded a little differently, and it draws the whole room where
// sweep.h now draws only the columns that show it, so numbers taken again are not like for like with the table in
// docs/VISITS.md section 10.
#pragma once
#include "sweep.h"

namespace sweepf {
using namespace house; using sweep::Rays; using sweep::Hit; using sweep::rgb; using sweep::mix;

static inline uint16_t logAt(float h, float t) {
  const float f = h / doorgeom::LOG - floorf(h / doorgeom::LOG);
  const int round = (int)(255 * (1 - (2 * f - 1) * (2 * f - 1))), shade = 255 - clampi((int)(t * 18), 0, 120);
  if (f < 0.07f || f > 0.95f) return rgb(34 * shade / 255, 16 * shade / 255, 8 * shade / 255);
  return rgb((70 + round * 70 / 255) * shade / 255, (36 + round * 36 / 255) * shade / 255, (18 + round * 20 / 255) * shade / 255);
}

inline void render(uint16_t *buf, House &hs, float deg, uint32_t now) {
  using namespace doorgeom;
  const Rays R(deg);
  static Hit cols[240]; int nRoom = 0, sumC = 0;
  for (int c = 0; c < S; c++) { cols[c] = sweep::classify(R, c); if (cols[c].kind == sweep::K_ROOM) { nRoom++; sumC += c; } }
  if (nRoom) hs.render(buf, now, sweep::roomShift(R, sumC / nRoom)); else for (int i = 0; i < S * S; i++) buf[i] = 0;
  const bool outside = OUTSIDE_PIC.z != nullptr;
  if (outside && decOf != &OUTSIDE_PIC) { inflateTo(OUTSIDE_PIC.z, OUTSIDE_PIC.zlen, dec, 160 * 160); decOf = &OUTSIDE_PIC; elfU.have = nullptr; }
  const float th = deg * 3.14159265f / 180, F160 = 80 / TAN_HALF;
  for (int c = 0; c < S; c++) {
    const Hit &k = cols[c]; const float t = k.t;
    auto rowOf = [&](float y, float tt) { return (int)lroundf(C - R.F * y / tt); };
    if (k.kind == sweep::K_ROOM) {
      float dx, dz; R.dir(c, dx, dz); const float t0 = (0 - R.pz) / (dz < -1e-6f ? dz : -1e-6f);
      const int top = rowOf(LINTEL, t0), bot = rowOf(-GLASS_Y, t0);
      for (int y = 0; y < S && y < top; y++) buf[y * S + c] = rgb(236, 230, 214);
      for (int y = bot > 0 ? bot : 0; y < S; y++) buf[y * S + c] = rgb(120, 70, 38);
      continue;
    }
    if (k.kind == sweep::K_REVEAL || k.kind == sweep::K_TRIM) {
      const int top = rowOf(LINTEL, t), lint = rowOf(LINTEL + FRAME, t), bot = rowOf(-GLASS_Y, t);
      const float deep = k.kind == sweep::K_TRIM ? 0 : clampi((int)(-k.z * 1000), 0, 300) / 300.0f;
      const int lite = k.kind == sweep::K_TRIM ? 240 : 228 - (int)(deep * 70) - clampi((int)(t * 14), 0, 40);
      const bool corner = c > 0 && cols[c - 1].kind != k.kind;
      for (int y = 0; y < S; y++) {
        uint16_t col;
        if (y < lint) col = logAt((C - y) * t / R.F + SNOW, t);
        else if (y < top) col = rgb(238, 233, 220);
        else if (y > bot) col = y > bot + 2 ? rgb(104, 62, 34) : rgb(150, 96, 56);
        else { const float h = (C - y) * t / R.F + SNOW; const bool grain = h * 8 - floorf(h * 8) < 0.07f;
               const int l = lite - (grain ? 14 : 0); col = rgb(l + (int)(deep * 18), l - 6, l - 22 - (int)(deep * 10)); }
        buf[y * S + c] = corner ? mix(col, 40, 26, 20, 130) : col;
      }
      continue;
    }
    const float az = atanf((c + 0.5f - S / 2) / R.F), yaw = th + az - (float)REST_DEG * 3.14159265f / 180;
    const int sc = clampi((int)lroundf(80 + F160 * tanf(yaw) - 0.5f), 0, 159);
    const float vs = (160.0f / S) * cosf(az) / cosf(yaw);
    if (k.kind == sweep::K_OUT) {
      for (int y = 0; y < S; y++) { const int sr = clampi((int)lroundf(80 + (y + 0.5f - C) * vs - 0.5f), 0, 159);
        buf[y * S + c] = outside ? OUTSIDE_PIC.pal[dec[sr * 160 + sc]] : rgb(40, 50, 90); }
      continue;
    }
    const int eave = rowOf(EAVE, t), foot = rowOf(-SNOW, t);
    for (int y = 0; y < S; y++) {
      uint16_t col;
      if (y < eave - 4) { const int sr = clampi((int)lroundf(80 + (y + 0.5f - C) * vs - 0.5f), 0, 159); col = outside ? OUTSIDE_PIC.pal[dec[sr * 160 + sc]] : rgb(40, 50, 90); }
      else if (y < eave - 2) col = rgb(232, 236, 248);
      else if (y < eave + 2) col = rgb(46, 24, 14);
      else if (y > foot) { const int sr = clampi((int)lroundf(80 + (y + 0.5f - C) * vs - 0.5f), 0, 159); col = outside ? OUTSIDE_PIC.pal[dec[sr * 160 + sc]] : rgb(210, 220, 245); }
      else col = logAt((C - y) * t / R.F + SNOW, t);
      buf[y * S + c] = col;
    }
  }
}
}  // namespace sweepf
