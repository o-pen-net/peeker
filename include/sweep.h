// The door swing (docs/VISITS.md section 4). The porthole is the window of his front door; for a visit the door opens
// outward on its hinges (on the left, seen from outside) and the glass turns with it. Each screen column is a ray from
// the glass: it sees his room through the doorway, the doorway's white frame (the reveal and the trim), the log wall of
// the house front, or the yard (the outside picture, at its place for the door open at REST_DEG). The geometry is in
// doorgeom.h (tools/doorview.py). Floats per column only (at most 240 a frame); per pixel it is whole numbers.
// render() first has the house draw his room for the columns that see it (shifted as the glass turns), then draws
// everything else over it, then falling snow and a glint crossing the glass.
#pragma once
#include <math.h>
#include "house.h"
#include "doorgeom.h"
static_assert(doorgeom::FOR_ROOM_W == ROOM_W, "the house picture's width changed: run python3 tools/doorview.py header");

namespace sweep {
using namespace house;
enum Kind : uint8_t { K_ROOM, K_REVEAL, K_TRIM, K_WALL, K_OUT };

struct Col { uint16_t t; uint8_t kind, deep; };   // what the column sees, at what depth (1/2048 door units), how deep in the doorway (0..255)
struct Hit { uint8_t kind; float t, z; };

static uint16_t rgb(int r, int g, int b) { r = clampi(r, 0, 255); g = clampi(g, 0, 255); b = clampi(b, 0, 255); return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)); }
static inline uint16_t mix(uint16_t c, int r, int g, int b, int k) {        // c toward (r,g,b) by k/256
  const int cr = (c >> 11) << 3, cg = ((c >> 5) & 63) << 2, cb = (c & 31) << 3;
  return rgb(cr + (r - cr) * k / 256, cg + (g - cg) * k / 256, cb + (b - cb) * k / 256);
}
// A float to the nearest whole number, with an answer for every input. A column that sees nothing carries a huge
// depth, a division by nearly nothing a huge quotient: the C library's lroundf and a plain (int) are free to answer
// those differently from one version or compiler to the next (and did). Out of range, and not-a-number, come out as
// the nearer limit; the callers clamp to the screen anyway.
static inline int32_t rnd(float v) {
  if (!(v > -1.0e9f)) return -1000000000; if (v > 1.0e9f) return 1000000000;
  return (int32_t)(v < 0 ? v - 0.5f : v + 0.5f);
}
static inline int32_t whole(float v) { return !(v > -1.0e9f) ? -1000000000 : v > 1.0e9f ? 1000000000 : (int32_t)v; }   // toward 0, the same way
static inline int32_t fix(float v) { return rnd(v * 65536); }    // 16.16
// Sine and cosine for angles from -pi to pi, by + - * / alone. The C library's sinf and cosf differ between versions
// in the last bit, and that moved a pixel of the swing on the 240 screen from one computer to the next (and the
// regression fingerprints with it). Single-precision + - * / give the same bits everywhere.
static inline float sinP(float x) {
  const float whole_ = 3.14159265f, half_ = 1.57079633f;                       // pi and pi/2 (Arduino.h has PI as a macro)
  if (x > half_) x = whole_ - x; else if (x < -half_) x = -whole_ - x;         // into -pi/2 .. pi/2
  const float q = x * x;
  return x * (1 + q * (-1.0f / 6 + q * (1.0f / 120 + q * (-1.0f / 5040 + q * (1.0f / 362880 + q * (-1.0f / 39916800))))));
}
static inline float cosP(float x) { float y = x + 1.57079633f; if (y > 3.14159265f) y -= 6.28318531f; return sinP(y); }

// the glass's position and the ray through column c, door open by deg degrees (a = tan of the column's angle)
struct Rays {
  float px, pz, fx, fz, rx, rz, F;
  Rays(float deg) {
    const float th = deg * 3.14159265f / 180; px = 0.5f * cosP(th); pz = 0.5f * sinP(th) + doorgeom::GLASS_Z;
    fx = sinP(th); fz = -cosP(th); rx = cosP(th); rz = sinP(th); F = (S / 2) / doorgeom::TAN_HALF;
  }
  float tanOf(int c) const { return (c + 0.5f - S / 2) / F; }
  void dir(int c, float &dx, float &dz) const { const float a = tanOf(c); dx = fx + a * rx; dz = fz + a * rz; }
};

// what column c sees (the nearest of: the doorway's sides, the frame's face and sides, the house front)
static Hit classify(const Rays &R, int c) {
  using namespace doorgeom;
  float dx, dz; R.dir(c, dx, dz); Hit o = { K_OUT, 1e9f, 0 };
  auto hitX = [&](float x, float z0, float z1, uint8_t k) {          // a vertical plane x = const, z in [z0, z1]
    if (fabsf(dx) < 1e-6f) return;
    const float t = (x - R.px) / dx; if (t <= 1e-4f || t >= o.t) return;
    const float z = R.pz + dz * t; if (z < z0 || z > z1) return; o = { k, t, z };
  };
  auto hitZ = [&](float z, float x0, float x1, uint8_t k) {          // a plane z = const, x in [x0, x1]
    if (fabsf(dz) < 1e-6f) return;
    const float t = (z - R.pz) / dz; if (t <= 1e-4f || t >= o.t) return;
    const float x = R.px + dx * t; if (x < x0 || x > x1) return; o = { k, t, z };
  };
  hitX(0, -REVEAL, TRIM, K_REVEAL); hitX(1, -REVEAL, TRIM, K_REVEAL);                       // the doorway's sides
  hitZ(TRIM, -FRAME, 0, K_TRIM); hitZ(TRIM, 1, 1 + FRAME, K_TRIM);                          // the frame's face
  hitX(-FRAME, 0, TRIM, K_TRIM); hitX(1 + FRAME, 0, TRIM, K_TRIM);                          // the frame's outer sides
  hitZ(0, -1e6f, -FRAME, K_WALL); hitZ(0, 1 + FRAME, 1e6f, K_WALL);                          // the house front
  if (o.kind == K_OUT && dz < 0) {                                                            // through the doorway: the room
    const float t = (-REVEAL - R.pz) / dz, x = R.px + dx * t; if (x >= 0 && x <= 1) o = { K_ROOM, t, -REVEAL };
  }
  return o;
}

// how far the room has moved on the screen (pixels, positive: it went left), for the room seen at column c
static int roomShift(const Rays &R, int c) {
  using namespace doorgeom;
  float dx, dz; R.dir(c, dx, dz); if (dz > -1e-4f) return 0;
  const float zr = -(REVEAL + ROOM), t = (zr - R.pz) / dz, xr = R.px + dx * t;
  const float d0 = GLASS_Z - zr, c0 = (xr - 0.5f) / d0 * R.F + S / 2 - 0.5f;          // the column that saw it with the door shut
  return (int)rnd(c0 - c);
}

// one log course of the house front, top to bottom in 128 steps: round (lighter in the middle), a dark gap at each edge
struct LogTab { uint8_t c[128][3]; constexpr LogTab() : c{} {
  for (int i = 0; i < 128; i++) { const float f = (i + 0.5f) / 128; const int r = (int)(255 * (1 - (2 * f - 1) * (2 * f - 1)));
    if (f < 0.07f || f > 0.95f) { c[i][0] = 34; c[i][1] = 16; c[i][2] = 8; }
    else { c[i][0] = (uint8_t)(70 + r * 70 / 255); c[i][1] = (uint8_t)(36 + r * 36 / 255); c[i][2] = (uint8_t)(18 + r * 20 / 255); } } } };
static constexpr LogTab logTab{};                                          // (in flash)
// q: the height above the snow in log courses (16.16); shade: 255 near, darker far along the wall
static inline uint16_t logAt(int32_t q, int shade) {
  const uint8_t *c = logTab.c[(q >> 9) & 127];
  return rgb(c[0] * shade >> 8, c[1] * shade >> 8, c[2] * shade >> 8);
}


// the frame, door open by deg (0 shut .. REST_DEG); the room is the house's own picture (hs.render); now: snow, glint.
// Floats per column (classify, the rows of the lintel, eave and snow, where the yard sits); per pixel only whole numbers
// (the C3 has no floating point unit)
inline void render(uint16_t *buf, House &hs, float deg, uint32_t now) {
  using namespace doorgeom;
  const Rays R(deg);
  Col cols[S]; int nRoom = 0, sumC = 0, xr = 0;             // (on the stack: the firmware's fast memory is short, the XL's most)
  for (int c = 0; c < S; c++) {
    const Hit h = classify(R, c);
    cols[c] = { (uint16_t)clampi(whole(h.t * 2048), 1, 65535), h.kind, (uint8_t)clampi(whole(-h.z / REVEAL * 255), 0, 255) };
    if (h.kind == K_ROOM) { nRoom++; sumC += c; xr = c + 1; }
  }
  // his room: the house draws it with the camera moved by the room's shift at the middle of the columns that see it,
  // in those columns only (they are the ones on the left, 0 .. xr)
  if (nRoom) hs.render(buf, now, roomShift(R, sumC / nRoom), xr); else for (int i = 0; i < S * S; i++) buf[i] = 0;
  // the outside picture is unpacked into the shared face buffer, once per door: no elf is drawn from that buffer while
  // a door is open (he is out of view, or, at the recall's door, drawn from the guest's buffer: house.h guestGone)
  const bool outside = OUTSIDE_PIC.z != nullptr;
  if (outside && decOf != &OUTSIDE_PIC) { inflateTo(OUTSIDE_PIC.z, OUTSIDE_PIC.zlen, dec, 160 * 160); decOf = &OUTSIDE_PIC; elfU.have = nullptr; nOutside++; }
  // the yard: column c looks at yaw phi + az(c), phi = how far the glass is from facing the way it does at rest
  const float phi = (deg - (float)REST_DEG) * 3.14159265f / 180, sp = sinP(phi), cp = cosP(phi), F160 = 80 / TAN_HALF;
  const uint16_t night = rgb(40, 50, 90), snowLow = rgb(210, 220, 245);
  for (int c = 0; c < S; c++) {
    const Col &k = cols[c]; const float t = k.t / 2048.0f;
    auto rowOf = [&](float y, float tt) { return (int)rnd(C - R.F * y / tt); };
    // q: the height above the snow, in log courses, at row 0 of this column and its step per row (16.16)
    const int32_t q0 = fix((C * t / R.F + SNOW) / LOG), dq = fix(t / (R.F * LOG));
    const int shade = 255 - clampi(whole(t * 18), 0, 120);
    if (k.kind == K_ROOM) {
      float dx, dz; R.dir(c, dx, dz); const float t0 = (0 - R.pz) / (dz < -1e-6f ? dz : -1e-6f);
      const int top = rowOf(LINTEL, t0), bot = rowOf(-GLASS_Y, t0); const uint16_t white = rgb(236, 230, 214), step = rgb(120, 70, 38);
      for (int y = 0; y < S && y < top; y++) buf[y * S + c] = white;
      for (int y = bot > 0 ? bot : 0; y < S; y++) buf[y * S + c] = step;         // the threshold
      continue;
    }
    if (k.kind == K_REVEAL || k.kind == K_TRIM) {
      // the white painted frame: its face bright; the doorway's sides warmer and darker toward the room, with the
      // faint lines of its boards; above the doorway the lintel, then the house front; below, the wooden step
      const int top = rowOf(LINTEL, t), lint = rowOf(LINTEL + FRAME, t), bot = rowOf(-GLASS_Y, t);
      const int deep = k.kind == K_TRIM ? 0 : k.deep;                                 // 0 at the front, 255 at the room
      const int lite = k.kind == K_TRIM ? 240 : 228 - deep * 70 / 255 - clampi(whole(t * 14), 0, 40);
      const uint16_t plain = rgb(lite + deep * 18 / 255, lite - 6, lite - 22 - deep * 10 / 255);
      const uint16_t grainC = rgb(lite - 14 + deep * 18 / 255, lite - 20, lite - 36 - deep * 10 / 255);
      const uint16_t lintC = rgb(238, 233, 220), stepHi = rgb(150, 96, 56), stepLo = rgb(104, 62, 34);
      const int32_t g0 = fix((C * t / R.F + SNOW) * 8), dg = fix(8 * t / R.F);         // the boards' lines: 8 a door width
      const bool corner = c > 0 && cols[c - 1].kind != k.kind;
      for (int y = 0; y < S; y++) {
        uint16_t col;
        if (y < lint) col = logAt(q0 - y * dq, shade);
        else if (y < top) col = lintC;
        else if (y > bot) col = y > bot + 2 ? stepLo : stepHi;
        else col = ((g0 - y * dg) & 0xFFFF) < 4588 ? grainC : plain;                 // a line 0.07 of a board
        buf[y * S + c] = corner ? mix(col, 40, 26, 20, 130) : col;
      }
      continue;
    }
    // where this column sits in the outside picture (exact for the door at rest): tan(phi + az) and cos az / cos(phi + az)
    const float a = R.tanOf(c), den = fmaxf(cp - sp * a, 0.05f);
    const int sc = clampi((int)rnd(80 + F160 * (sp + cp * a) / den - 0.5f), 0, 159);
    const float vs = (160.0f / S) / den;
    const int32_t r0 = fix(80 + (0.5f - C) * vs), dr = fix(vs);                       // its row in the picture, per screen row
    auto yard = [&](int y, uint16_t none) { const int sr = clampi((r0 + y * dr) >> 16, 0, 159); return outside ? OUTSIDE_PIC.pal[dec[sr * 160 + sc]] : none; };
    if (k.kind == K_OUT) { for (int y = 0; y < S; y++) buf[y * S + c] = yard(y, night); continue; }
    // the log wall: courses of LOG high; a soffit and a snowy edge above the eave; the snow at its foot
    const int eave = rowOf(EAVE, t), foot = rowOf(-SNOW, t);
    const uint16_t eaveSnow = rgb(232, 236, 248), soffit = rgb(46, 24, 14);
    for (int y = 0; y < S; y++) {
      uint16_t col;
      if (y < eave - 4) col = yard(y, night);
      else if (y < eave - 2) col = eaveSnow;                                    // snow on the eave
      else if (y < eave + 2) col = soffit;                                      // the soffit's shadow
      else if (y > foot) col = yard(y, snowLow);
      else col = logAt(q0 - y * dq, shade);                                     // a log course
      buf[y * S + c] = col;
    }
  }
  // falling snow over everything but the room; a glint crossing the glass while it turns (35 to 65 degrees)
  Rng flake; flake.s = 0x51A7E5u;                               // the same 24 flakes every frame, each falling at its own speed
  for (int i = 0; i < 24; i++) {
    const int fx = flake.range(0, S - 1), fy = flake.range(0, S - 1), v = flake.range(1, 3);
    const int x = (fx + (int)((now / 900 + fx) % 3) - 1 + S) % S, y = (int)((fy + now * v / 60) % S);
    if (cols[x].kind != K_ROOM) buf[y * S + x] = v > 1 ? rgb(240, 244, 255) : rgb(200, 210, 236);
  }
  if (deg > 35 && deg < 65) {
    const float u = (deg - 35) / 30, k = sinP(u * 3.14159265f);
    const int gx = (int)(S * 1.3f - u * S * 1.6f), w = S / 50 + 1, kk = (int)(70 * k);
    for (int y = 0; y < S; y++) { const int x0 = gx + (y - C) / 2; for (int x = x0 - w; x <= x0 + w; x++) if (x >= 0 && x < S) buf[y * S + x] = mix(buf[y * S + x], 255, 250, 236, kk); }
  }
}

// the column classes, for tests/doorgeom.txt: "deg: kind@first-column ..." and the room's shift
inline void classes(int deg, char *out, size_t n) {
  const Rays R((float)deg); int len = snprintf(out, n, "%d:", deg), last = -1, nRoom = 0, sumC = 0;
  for (int c = 0; c < S; c++) { const Hit h = classify(R, c);
    if (h.kind != last && len < (int)n) { len += snprintf(out + len, n - len, " %c@%d", "RVTWO"[h.kind], c); last = h.kind; }
    if (h.kind == K_ROOM) { nRoom++; sumC += c; } }
  if (len < (int)n) snprintf(out + len, n - len, " shift %d", nRoom ? roomShift(R, sumC / nRoom) : 0);
}
}  // namespace sweep
