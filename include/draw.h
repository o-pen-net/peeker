// The elf's house, part 1: pictures and how they are drawn (the room, sprites, things seen through the window glass)
// and the tables packs add pictures to. See house.h for how the parts fit together.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "assets.h"
#ifdef ARDUINO
#include "miniz.h"                         // the decompressor in the chip's ROM
#include <esp_heap_caps.h>
#else
#include <zlib.h>
#endif

namespace house {
#ifdef ELF_XL
const int S = 240, C = 120;                // Waveshare ESP32-S3-Touch-LCD-1.28: a 240-pixel circle
#else
const int S = 160, C = 80;
#endif
static uint8_t hw[S];                      // half-width of the round screen on each row
static uint16_t pal[256], spal[256], cpal[256], ppal[256];     // room, elf, cat and props colours as shown this frame
static const uint16_t *propSrc = nullptr;  // props share the elf's colour table but never wear his outfit colour (look.h)
static uint8_t rowA[368], rowB[368], segTmp[256];
// unpacked pictures. dec holds a face picture, or the elf's frames two at a time: a frame is packed using the one
// before it as a dictionary, so it is unpacked right behind it and then moved to the front
static uint8_t dec[S * S];
static uint8_t catDec[2 * CAT_MAXF];
static_assert(2 * ELF_MAXF <= S * S, "the elf's largest frame does not fit twice in the unpack buffer");
static const void *decOf = nullptr;        // the face picture in dec, if any
// have: the frame whose colour numbers are at buf[0..). cap 0: buf has room for two frames (the one before and the new
// one, side by side: what unpacking needs). cap n: buf holds one frame of up to n bytes, and unpacking borrows dec for
// the moment (a guest's frames on a visit: half the memory; see framePx)
struct Unpacker { uint8_t *buf; const Frame *have; int cap = 0; };
static Unpacker elfU = { dec, nullptr }, catU = { catDec, nullptr };

// ---------------------------------------------------------------- what packs add (see loadExtras() and include/pack.h)
// Clips added by packs go into CLIPS after the house's own (CLIP_COUNT_ ...), their frames into XFRAMES. Clips with
// their own colours use a pack's palette, kept here with a copy shaded for the time of day like the others.
// These tables are made at start, as big as the packs that are there need (nothing at all without packs). On a board
// with PSRAM (the XL) the bigger ones go there, leaving the fast memory to the screen.
const int MAX_XPACKS = 6;
inline void *xalloc(size_t n, bool fast = false) {
#if defined(ARDUINO) && defined(BOARD_HAS_PSRAM)
  if (!fast) if (void *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)) return p;
#endif
  (void)fast; return malloc(n);
}
struct XPal { const uint16_t *src = nullptr; uint16_t n = 0; uint16_t ram[256]; };
static XPal *xpal[MAX_XPACKS]; static int nXPal = 0;          // colours used on every frame: kept in fast memory
static Frame *XFRAMES = nullptr; static int nXFrames = 0, capXFrames = 0;
static bool palDirty = true;                 // the shaded colour tables need making again (first frame, a new look)
static const uint16_t *guestSrc = nullptr; static uint16_t *guestShade = nullptr;   // a visiting elf's colours, and as shown (world.h)
#ifdef HAVE_PROP_TOY_PARTS
static uint16_t tpal[128];                   // the built toys' own colours as shown this frame (TOY_PAL)
#endif
static uint32_t nInflate = 0;                // frames unpacked so far (the simulator measures the cost of a second elf)
static uint32_t nOutside = 0;                // times the outside picture was unpacked (sweep.h; should be once per door)
static int nClips = CLIP_COUNT_;
static uint8_t *thingBuf = nullptr; static int thingMax = 0;      // where the frames of "things" are unpacked
static Unpacker thingU = { nullptr, nullptr };
static inline const uint16_t *clipPal(const Clip &cl);          // after the colour tables below

struct Rng { uint32_t s = 0x2545F491u; uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
             int range(int a, int b) { return a + (int)(next() % (uint32_t)(b - a + 1)); } };
struct Cam { int32_t x, y, zoom; };

static inline int isqrt(int v) { int r = 0; while ((r + 1) * (r + 1) <= v) r++; return r; }
static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline uint16_t rgb(int r, int g, int b) { return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)); }
static inline uint16_t tint(uint16_t c, int kr, int kg, int kb) {          // 256 = unchanged
  int r = ((c >> 11) & 31) * kr >> 8, g = ((c >> 5) & 63) * kg >> 8, b = (c & 31) * kb >> 8;
  r = r > 31 ? 31 : r; g = g > 63 ? 63 : g; b = b > 31 ? 31 : b; return (uint16_t)((r << 11) | (g << 5) | b);
}
static inline uint16_t shade(uint16_t c, int k) { return tint(c, k, k, k); }
static inline uint16_t avg4(uint16_t a, uint16_t b, uint16_t c, uint16_t d) {
  const uint32_t rb = (a & 0xF81F) + (b & 0xF81F) + (c & 0xF81F) + (d & 0xF81F), g = (a & 0x07E0) + (b & 0x07E0) + (c & 0x07E0) + (d & 0x07E0);
  return (uint16_t)(((rb >> 2) & 0xF81F) | ((g >> 2) & 0x07E0));
}

#ifdef ARDUINO
static tinfl_decompressor tinflState;      // about 11 kB, so one shared by every unpack
#endif
inline bool inflateTo(const uint8_t *z, int zlen, uint8_t *dst, int n) {      // zlib stream (face pictures)
#ifdef ARDUINO
  tinfl_init(&tinflState); size_t inb = (size_t)zlen, outb = (size_t)n;
  return tinfl_decompress(&tinflState, z, &inb, dst, dst, &outb, TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF) == TINFL_STATUS_DONE;
#else
  uLongf o = (uLongf)n; return uncompress(dst, &o, z, (uLong)zlen) == Z_OK;
#endif
}
// raw deflate stream into buf + prev; buf[0..prev) (the frame before) is what it may refer back to
inline bool inflateRaw(const uint8_t *z, int zlen, uint8_t *buf, int prev, int n) {
#ifdef ARDUINO
  tinfl_init(&tinflState); size_t inb = (size_t)zlen, outb = (size_t)n;
  return tinfl_decompress(&tinflState, z, &inb, buf, buf + prev, &outb, TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF) == TINFL_STATUS_DONE;
#else
  z_stream st; memset(&st, 0, sizeof st); if (inflateInit2(&st, -15) != Z_OK) return false;
  if (prev && inflateSetDictionary(&st, buf, (uInt)prev) != Z_OK) { inflateEnd(&st); return false; }
  st.next_in = (Bytef *)z; st.avail_in = (uInt)zlen; st.next_out = buf + prev; st.avail_out = (uInt)n;
  const int r = inflate(&st, Z_FINISH); inflateEnd(&st); return r == Z_STREAM_END;
#endif
}
static inline void unpack(const uint8_t *src, uint8_t *dst, int n) {      // run-length rows of the room
  uint8_t *end = dst + n;
  while (dst < end) { const uint8_t c = *src++; if (c < 128) { memcpy(dst, src, c + 1); dst += c + 1; src += c + 1; } else { memset(dst, *src++, c - 126); dst += c - 126; } }
}
// n colour numbers of room row y starting at x0
inline void roomSpan(int y, int x0, int n, uint8_t *dst) {
  y = clampi(y, 0, ROOM_H - 1); int s = x0 >> 8, x = x0;
  while (n > 0) {
    const int start = s << 8, len = ROOM_W - start < 256 ? ROOM_W - start : 256;
    unpack(ROOM_DATA + ROOM_OFF[y * ROOM_NSEG + s], segTmp, len);
    const int o = x - start, k = n < len - o ? n : len - o; memcpy(dst, segTmp + o, k); dst += k; n -= k; x += k; s++;
  }
}
static inline void clampCam(Cam &c) {
  const int32_t half = C * 65536 / c.zoom, mx = ROOM_W * 256 - half, my = ROOM_H * 256 - half;
  c.x = c.x < half ? half : c.x > mx ? mx : c.x; c.y = c.y < half ? half : c.y > my ? my : c.y;
}
static inline int sx(const Cam &c, int32_t wx) { return C + (int)(((int64_t)(wx - c.x) * c.zoom) >> 16); }
static inline int sy(const Cam &c, int32_t wy) { return C + (int)(((int64_t)(wy - c.y) * c.zoom) >> 16); }

// the room, inside the screen box [cx0, cx1) x [cy0, cy1) (the whole screen by default).
// MASKED: only the screen pixels whose house pixel is set in the mask mb (1 bit per pixel, rows of the box
// [mx0, mx1) x [my0, my1), first pixel in the top bit) are drawn: the furniture he hides behind, not the wall round it.
template <bool MASKED>
inline void drawRoomT(uint16_t *buf, const Cam &c, int cx0, int cy0, int cx1, int cy1, const uint8_t *mb = nullptr, int mx0 = 0, int my0 = 0, int mx1 = 0, int my1 = 0) {
  const int32_t step = 65536 / c.zoom, q = step / 4; const bool box = c.zoom <= 200, whole = cx0 <= 0 && cx1 >= S;
  cx0 = clampi(cx0, 0, S); cx1 = clampi(cx1, 0, S); cy0 = clampi(cy0, 0, S); cy1 = clampi(cy1, 0, S);
  const int mw = mx1 - mx0, mstride = (mw + 7) >> 3;
  for (int y = cy0; y < cy1; y++) {
    uint16_t *row = buf + y * S; const int h = hw[y];
    if (whole && h < C) { memset(row, 0, (C - h) * 2); memset(row + C + h, 0, (C - h) * 2); }
    const int xa = cx0 > C - h ? cx0 : C - h, xb = cx1 < C + h ? cx1 : C + h; if (xa >= xb) continue;
    const int32_t fy = c.y + (y - C) * step + step / 2, fx0 = c.x + (xa - C) * step + step / 2;
    const uint8_t *mr = nullptr;
    if (MASKED) { const int my = (fy >> 8) - my0; if (my < 0 || my >= my1 - my0) continue; mr = mb + my * mstride; }
    const auto in = [&](int32_t fx) { const int u = (fx >> 8) - mx0; return (unsigned)u < (unsigned)mw && ((mr[u >> 3] >> (7 - (u & 7))) & 1); };
    const int X0 = clampi(((fx0 - q) >> 8) - 1, 0, ROOM_W - 1), X1 = clampi(((fx0 + (xb - xa) * step + q) >> 8) + 2, X0 + 1, ROOM_W), n = X1 - X0;
    int32_t fx = fx0;
    if (box) {
      roomSpan((fy - q) >> 8, X0, n, rowA); roomSpan((fy + q) >> 8, X0, n, rowB);
      for (int x = xa; x < xb; x++, fx += step) { if (MASKED && !in(fx)) continue;
        const int a = clampi(((fx - q) >> 8) - X0, 0, n - 1), b = clampi(((fx + q) >> 8) - X0, 0, n - 1);
        row[x] = avg4(pal[rowA[a]], pal[rowA[b]], pal[rowB[a]], pal[rowB[b]]); }
    } else {
      roomSpan(fy >> 8, X0, n, rowA);
      for (int x = xa; x < xb; x++, fx += step) { if (MASKED && !in(fx)) continue; row[x] = pal[rowA[clampi((fx >> 8) - X0, 0, n - 1)]]; }
    }
  }
}
inline void drawRoom(uint16_t *buf, const Cam &c, int cx0 = 0, int cy0 = 0, int cx1 = S, int cy1 = S) { drawRoomT<false>(buf, c, cx0, cy0, cx1, cy1); }

// the colour numbers of a frame. Frames of one clip share one box size; a frame marked dict needs the frame before
// it, so unpacking starts from the nearest frame that stands alone (or from the one already unpacked)
static inline const uint8_t *framePx(const Frame &f, Unpacker &u) {
  if (!f.zlen) return f.z;
  if (u.have == &f) return u.buf;
  const int n = f.w * f.h; const Frame *k = &f;
  // a buffer that holds one frame only: the unpacking is done in dec. Its first cap bytes (the house's own elf's
  // unpacked frame, if any) change places with this buffer's while that goes on, and change back after: so dec holds
  // what it held, as far as his frame goes. A face or the yard's picture in dec (they fill it) does not survive
  uint8_t *w = u.buf;
  if (u.cap) {
    if (n > u.cap || 2 * n > (int)sizeof dec) return u.buf;      // (a frame bigger than the room made for it: not drawn right, never written past the end)
    decOf = nullptr; w = dec;
    for (int i = 0; i < u.cap; i += 256) { uint8_t t[256]; const int m = u.cap - i < 256 ? u.cap - i : 256; memcpy(t, dec + i, m); memcpy(dec + i, u.buf + i, m); memcpy(u.buf + i, t, m); }
  } else if (u.buf == dec) decOf = nullptr;       // dec is also where face pictures go: that one is gone now
  while (k->dict && k - 1 != u.have) k--;
  bool ok = true;
  for (const Frame *g = k; g <= &f && ok; g++) {
    const bool chain = g->dict && u.have == g - 1;
    nInflate++;
    if (!inflateRaw(g->z, g->zlen, w, chain ? n : 0, n)) { u.have = nullptr; ok = false; break; }
    if (chain) memmove(w, w + n, n);
    u.have = g;
  }
  if (u.cap) for (int i = 0; i < u.cap; i += 256) { uint8_t t[256]; const int m = u.cap - i < 256 ? u.cap - i : 256; memcpy(t, dec + i, m); memcpy(dec + i, u.buf + i, m); memcpy(u.buf + i, t, m); }
  return u.buf;
}
// a sprite frame with its anchor at (wx, wy), fixed units. scale 256 = same size as the room's pixels.
// Only the frame's own drawn part (ox, oy, tw, th inside its clip's box) is sampled, so the picture lands on exactly
// the same screen pixels as when every frame was stored in its own box.
// GLASS: only where the room shows the window glass (things outside: snow, a sleigh, fireworks)
template <bool GLASS>
inline void drawSpriteT(uint16_t *buf, const Cam &c, const Frame &f, int32_t wx, int32_t wy, bool flip, int32_t scale, const uint16_t *P, Unpacker &U) {
  const int32_t z = (int32_t)(((int64_t)c.zoom * scale) >> 8); if (z < 8) return;
  const int fw = f.tw, fh = f.th, fax = f.ax - f.ox, fay = f.ay - f.oy;
  const int32_t left = wx - (flip ? fw - fax : fax) * scale, top = wy - fay * scale;
  const int x0 = sx(c, left), y0 = sy(c, top), sw = (fw * z) >> 8, sh = (fh * z) >> 8;
  if (x0 >= S || y0 >= S || x0 + sw <= 0 || y0 + sh <= 0) return;
  const uint8_t *px = framePx(f, U) + f.oy * f.w + f.ox; const int stride = f.w; const int32_t st = 65536 / z, q = st / 4; const bool box = z <= 200;
  for (int dy = y0 < 0 ? -y0 : 0; dy < sh && y0 + dy < S; dy++) {
    const int y = y0 + dy; uint16_t *row = buf + y * S; const int lo = C - hw[y], hi = C + hw[y]; const int32_t fv = dy * st + st / 2;
    const uint8_t *r0 = px + clampi((box ? fv - q : fv) >> 8, 0, fh - 1) * stride, *r1 = px + clampi((fv + q) >> 8, 0, fh - 1) * stride;
    const int dxa = x0 < lo ? lo - x0 : 0, dxb = (sw < hi - x0 ? sw : hi - x0);
    int32_t gstep = 0, gx0 = 0; int gX0 = 0, gn = 0;              // GLASS: this row of the room under the sprite
    if (GLASS) { if (dxa >= dxb) continue; gstep = 65536 / c.zoom; const int32_t gy = c.y + (y - C) * gstep + gstep / 2; gx0 = c.x + (x0 + dxa - C) * gstep + gstep / 2;
      gX0 = clampi((gx0 >> 8) - 1, 0, ROOM_W - 1); gn = clampi(((gx0 + (dxb - dxa) * gstep) >> 8) + 2, gX0 + 1, ROOM_W) - gX0; if (gn > 360) gn = 360;
      roomSpan(gy >> 8, gX0, gn, rowA); }
    for (int dx = dxa; dx < sw && x0 + dx < hi; dx++) {
      if (GLASS) { const int k = clampi(((gx0 + (dx - dxa) * gstep) >> 8) - gX0, 0, gn - 1); if (rowA[k] < ZONE_GLASS_START || rowA[k] >= ZONE_GLASS_START + ZONE_GLASS_N) continue; }
      const int32_t fu = dx * st + st / 2;
      if (box) {
        int u0 = clampi((fu - q) >> 8, 0, fw - 1), u1 = clampi((fu + q) >> 8, 0, fw - 1); if (flip) { u0 = fw - 1 - u0; u1 = fw - 1 - u1; }
        const uint8_t i[4] = { r0[u0], r0[u1], r1[u0], r1[u1] }; int n = 0; uint32_t rb = 0, g = 0;
        for (int k = 0; k < 4; k++) if (i[k]) { const uint16_t col = P[i[k]]; rb += col & 0xF81F; g += col & 0x07E0; n++; }
        if (n < 2) continue;
        if (n == 4) row[x0 + dx] = (uint16_t)(((rb >> 2) & 0xF81F) | ((g >> 2) & 0x07E0));
        else { const int r = (int)((rb >> 11) / n), b = (int)((rb & 0x7FF) / n), gg = (int)((g >> 5) / n); row[x0 + dx] = (uint16_t)((r << 11) | (gg << 5) | b); }
      } else {
        int u = clampi(fu >> 8, 0, fw - 1); if (flip) u = fw - 1 - u;
        const uint8_t i = r0[u]; if (i) row[x0 + dx] = P[i];
      }
    }
  }
}
inline void drawSprite(uint16_t *buf, const Cam &c, const Frame &f, int32_t wx, int32_t wy, bool flip, int32_t scale = 256, const uint16_t *P = spal, Unpacker &U = elfU) {
  drawSpriteT<false>(buf, c, f, wx, wy, flip, scale, P, U);
}
// a filled box given in house pixels (small extras: steam, snow, calendar digits)
inline void fillRoomRect(uint16_t *buf, const Cam &c, int x0, int y0, int x1, int y1, uint16_t col) {
  const int a = sx(c, x0 * 256), b = sx(c, x1 * 256), t = sy(c, y0 * 256), u = sy(c, y1 * 256);
  for (int y = t < 0 ? 0 : t; y < (u > t ? u : t + 1) && y < S; y++) { const int lo = C - hw[y], hi = C + hw[y]; uint16_t *row = buf + y * S;
    for (int x = a < lo ? lo : a; x < (b > a ? b : a + 1) && x < hi; x++) row[x] = col; }
}

// every elf and cat frame unpacked in play order, hashed (FNV-1a); the board and the PC must agree
inline uint32_t selfTest() {
  uint32_t h = 2166136261u;
  for (int c = 0; c < CLIP_HOUSE_MIN; c++) for (int i = 0; i < CLIPS[c].n; i++) { const Frame &f = CLIPS[c].f[i]; const uint8_t *p = framePx(f, elfU); for (int k = 0; k < f.w * f.h; k++) h = (h ^ p[k]) * 16777619u; }
  for (int c = 0; c < CLIP_CAT_COUNT_; c++) for (int i = 0; i < CAT_CLIPS[c].n; i++) { const Frame &f = CAT_CLIPS[c].f[i]; const uint8_t *p = framePx(f, catU); for (int k = 0; k < f.w * f.h; k++) h = (h ^ p[k]) * 16777619u; }
  return h;
}

// the same for the elf clips added later (CLIP_HOUSE_MIN and up: the side-on wave); a house without them gives 811c9dc5
inline uint32_t selfTest2() {
  uint32_t h = 2166136261u;
  for (int c = CLIP_HOUSE_MIN; c < CLIP_COUNT_; c++) for (int i = 0; i < CLIPS[c].n; i++) { const Frame &f = CLIPS[c].f[i]; const uint8_t *p = framePx(f, elfU); for (int k = 0; k < f.w * f.h; k++) h = (h ^ p[k]) * 16777619u; }
  return h;
}

}  // namespace house
