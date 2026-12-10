// The door's own screens outside the house: the start-up animation and the set-up screens with QR codes.
// Shared by the board (src/main.cpp) and the PC simulator (tools/sim.cpp "ui"), so every screen can be looked at
// before it is flashed. Colours from the door: night sky, brass porthole ring, snow white.
#pragma once
#include <stdint.h>
#include <string.h>
#include "house.h"
#include "text.h"
extern "C" {
#include "pkqr.h"                                 // Nayuki's QR Code generator (MIT, lib/qrcodegen), functions renamed pkqr_
}

namespace ui {
using house::S; using house::C;
const uint16_t SKY = 0x10E6, DEEP = 0x0865, BRASS = 0xE583, BRASS_DARK = 0x8B41, SNOW = 0xF77C, DIM = 0x9D17, WHITE = 0xFFFF, INK = 0x0000;

// the round screen's width on each row (normally measured when the house starts; these screens can come first)
inline void circle() { if (house::hw[C]) return; for (int y = 0; y < S; y++) { const int d = 2 * y - (S - 1); house::hw[y] = (uint8_t)(house::isqrt(S * S - d * d) / 2); } }
inline void clear(uint16_t *buf, uint16_t c) { circle(); for (int i = 0; i < S * S; i++) buf[i] = c; }
// a line of text with a dark edge, so it reads on any background
inline void say(uint16_t *buf, int y, const char *s, uint16_t fg, bool big, bool edge = false) {
  if (edge) for (int d = 0; d < 4; d++) text::draw(buf, C + (d == 0) - (d == 1), y + (d == 2) - (d == 3), s, INK, big);
  text::draw(buf, C, y, s, fg, big);
}

// The brass porthole ring round the edge of the screen. sweep 0..1024: how much of it is drawn (it draws itself in)
inline void ring(uint16_t *buf, int sweep = 1024) {
  const int w = S / 18, r2o = C * C, r2i = (C - w) * (C - w), r2e = (C - w + 2) * (C - w + 2);
  for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
    const int dx = 2 * x - S + 1, dy = 2 * y - S + 1, d2 = (dx * dx + dy * dy) / 4;
    if (d2 > r2o || d2 < r2i) continue;
    if (sweep < 1024) {                                           // the part drawn so far, clockwise from the top
      int a = 0; const int ax = dx, ay = -dy;                     // a cheap angle, 0..1023
      if (ax >= 0 && ay >= 0) a = 256 * ax / (ax + ay + 1); else if (ax >= 0) a = 256 + 256 * -ay / (ax - ay + 1);
      else if (ay < 0) a = 512 + 256 * -ax / (-ax - ay + 1); else a = 768 + 256 * ay / (-ax + ay + 1);
      if (a > sweep) continue;
    }
    buf[y * S + x] = d2 < r2e ? BRASS_DARK : (d2 > r2o - C ? BRASS_DARK : BRASS);
  }
}

// The start-up animation, t in ms (about 3.3 s): the brass ring draws itself round the screen, the elf pops up from
// below the rim and peeks in, ducks away again, and the name appears in the empty porthole: his own name if he has
// one, else "Peeker". Returns false when over.
inline bool splash(uint16_t *buf, uint32_t t, const char *version, const char *name = nullptr, bool elf = true) {      // elf false: he is away on a visit
  clear(buf, SKY);
  for (int y = 0; y < S; y++) { const int h = house::hw[y]; for (int x = 0; x < S; x++) if (x < C - h || x >= C + h) buf[y * S + x] = 0; }
  int off = S;                                                    // where the top of his picture is (S: below the rim)
  if (t >= 500 && t < 1300) { const int k = (int)((t - 500) * 1024 / 800), e = 1024 - (1024 - k) * (1024 - k) / 1024; off = S - S * e / 1024; }   // up, slowing
  else if (t >= 1300 && t < 2150) off = (int)((t / 260) & 1);                                                            // looking, a little bob
  else if (t >= 2150 && t < 2550) { const int k = (int)((t - 2150) * 1024 / 400); off = S * k / 1024 * k / 1024; }        // and down again, quicker
  if (elf && off < S && FACE_PEEK_N > 0) {
    const FacePic &f = FACES[FACE_PEEK_START];
    if (house::decOf != &f) { house::inflateTo(f.z, f.zlen, house::dec, 160 * 160); house::decOf = &f; house::elfU.have = nullptr; }
    for (int y = off < 0 ? 0 : off; y < S; y++) { const int h = house::hw[y]; const uint8_t *src = house::dec + house::clampi((y - off) * 160 / S, 0, 159) * 160;
      for (int x = C - h; x < C + h; x++) buf[y * S + x] = f.pal[src[house::clampi(x * 160 / S, 0, 159)]]; }
  }
  ring(buf, t >= 600 ? 1024 : (int)(t * 1024 / 600));
  if (t >= 2500) { const char *nm = name && *name ? name : "Peeker"; const bool big = (int)strlen(nm) * 12 <= S - 2 * (S / 18) - 12;   // inside the ring
                   say(buf, big ? C - 16 : C - 12, nm, BRASS, big); if (t >= 2800) say(buf, C + 10, version, DIM, false); }
  return t < 3400;
}

// A QR code in a white box centred at (C, cy), as big as fits in maxBox pixels. Returns the box size (0: no room).
inline int qr(uint16_t *buf, const char *msg, int cy, int maxBox) {
  static uint8_t code[pkqr_BUFFER_LEN_FOR_VERSION(8)], tmp[pkqr_BUFFER_LEN_FOR_VERSION(8)];
  if (!pkqr_encodeText(msg, tmp, code, pkqr_Ecc_LOW, 1, 8, pkqr_Mask_AUTO, true)) return 0;
  const int n = pkqr_getSize(code), m = maxBox / (n + 4); if (m < 2) return 0;
  const int box = (n + 4) * m, x0 = C - box / 2, y0 = cy - box / 2;
  for (int y = 0; y < box; y++) for (int x = 0; x < box; x++) {
    const int mx = x / m - 2, my = y / m - 2; const bool dark = mx >= 0 && my >= 0 && mx < n && my < n && pkqr_getModule(code, mx, my);
    const int px = x0 + x, py = y0 + y; if (px >= 0 && py >= 0 && px < S && py < S) buf[py * S + px] = dark ? INK : WHITE;
  }
  return box;
}

// Set-up: scan this to join the door's hotspot (the phone then opens the set-up page by itself). The XL has room for
// the code and the words together; the small screen shows them in turn (page 0: the code alone, big enough to scan
// from its little screen; page 1: the hotspot's name and password, to join by hand).
inline void setupScreen(uint16_t *buf, const char *ap, const char *pass, int page = 0) {
  clear(buf, SKY); ring(buf);
  static char wifi[96]; snprintf(wifi, sizeof wifi, "WIFI:T:WPA;S:%s;P:%s;;", ap, pass);
  if (S >= 240) { say(buf, 30, "Scan with your", SNOW, false); say(buf, 46, "phone camera", SNOW, false);
                  qr(buf, wifi, 116, 116); static char pw[40]; snprintf(pw, sizeof pw, "password %s", pass);
                  say(buf, 176, ap, BRASS, false); say(buf, 192, pw, DIM, false); }
  else if (page == 0) qr(buf, wifi, C, 100);
  else { say(buf, 34, "or join", DIM, false); say(buf, 54, ap, BRASS, true); say(buf, 84, "password", DIM, false); say(buf, 102, pass, SNOW, true); }
}

// Set-up done: he is on the home Wi-Fi; scan this for his page
inline void doneScreen(uint16_t *buf, const char *url, const char *title = "All set!") {
  clear(buf, SKY); ring(buf);
  if (S >= 240) { say(buf, 28, title, BRASS, true); qr(buf, url, 122, 116); say(buf, 186, "Scan to open", SNOW, false); say(buf, 202, "my page", SNOW, false); }
  else { say(buf, 20, title, BRASS, false); qr(buf, url, C, 88); say(buf, 126, "my page", DIM, false); }
}
}  // namespace ui
