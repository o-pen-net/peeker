// The elf's house, part 2: the world around him. Colours that move (fire, candles, lights, TV, day and night), places
// and sizes in the picture, the furniture he hides behind, the calendar, and small moving extras (snow, steam, ball,
// toy car, his drawings, the counting numbers).
#pragma once
#include "draw.h"

namespace house {
// ---------------------------------------------------------------- colours that move: fire, candles, lights, TV, day and night
struct Lights {
  uint32_t fireT = 0, treeT = 0, tvT = 0, tvSceneT = 0; int fireLvl[4] = { 256, 256, 256, 256 }, candle = 256; uint8_t treePhase = 0, tvScene = 0; bool tvOn = false;
  int night = 0;                           // 0 = lamps on ... 256 = lights out (blue dark, fire and tree still glow)
  int kr = 256, kg = 256, kb = 256;
  uint16_t amb(uint16_t c) const { return night ? tint(c, kr, kg, kb) : c; }
  void step(uint32_t now, Rng &r, bool wantNight, uint32_t dt) {
    const int goal = wantNight ? 256 : 0, d = (int)dt / 6 + 1; const int before = night;
    night = night < goal ? (night + d > goal ? goal : night + d) : (night - d < goal ? goal : night - d);
    kr = 256 - night * 150 / 256; kg = 256 - night * 134 / 256; kb = 256 - night * 80 / 256;
    if (palDirty || night != before) { palDirty = false; for (int i = 0; i < ROOM_PAL_N; i++) pal[i] = amb(ROOM_PAL[i]); for (int i = 0; i < ELF_PAL_N; i++) { spal[i] = amb(ELF_PAL[i]); ppal[i] = propSrc ? amb(propSrc[i]) : spal[i]; }
                                     for (int i = 0; i < CAT_PAL_N; i++) cpal[i] = amb(CAT_PAL[i]);
                                     if (guestSrc && guestShade) for (int i = 0; i < ELF_PAL_N; i++) guestShade[i] = amb(guestSrc[i]);
#ifdef HAVE_PROP_TOY_PARTS
                                     for (int i = 0; i < 128; i++) tpal[i] = TOY_PAL && i < (int)TOY_PAL_N ? amb(TOY_PAL[i]) : 0;
#endif
                                     for (int k = 0; k < nXPal; k++) for (int i = 0; i < xpal[k]->n; i++) xpal[k]->ram[i] = amb(xpal[k]->src[i]); }
    if (now - fireT >= 90) { fireT = now; for (int g = 0; g < 4; g++) fireLvl[g] = 190 + r.range(0, 90); candle = 215 + r.range(0, 50); }
    if (now - treeT >= 600) { treeT = now; treePhase++; }
    const int low = 256 - night * 110 / 256;                       // the fire burns lower at night
    for (int i = 0; i < ZONE_FIRE_N; i++) pal[ZONE_FIRE_START + i] = shade(ZONE_FIRE_BASE[i], fireLvl[ZONE_FIRE_GROUP[i]] * low >> 8);
    // candles: group 1 is the one by the bed, which stays lit; the wall lamps go out at night
    for (int i = 0; i < ZONE_CANDLE_N; i++) pal[ZONE_CANDLE_START + i] = shade(ZONE_CANDLE_BASE[i], ZONE_CANDLE_GROUP[i] ? candle : candle * (256 - night * 200 / 256) >> 8);
    for (int i = 0; i < ZONE_TREE_N; i++) pal[ZONE_TREE_START + i] = shade(ZONE_TREE_BASE[i], ((ZONE_TREE_GROUP[i] + treePhase) & 3) == 0 ? 120 : 280);
    for (int i = 0; i < ZONE_GARLAND_N; i++) pal[ZONE_GARLAND_START + i] = shade(ZONE_GARLAND_BASE[i], ((ZONE_GARLAND_GROUP[i] + treePhase) & 1) ? 300 : 150);
    for (int i = 0; i < ZONE_GLASS_N; i++) pal[ZONE_GLASS_START + i] = ZONE_GLASS_BASE[i];
    if (!tvOn) { for (int i = 0; i < ZONE_TV_N; i++) pal[ZONE_TV_START + i] = amb(ZONE_TV_BASE[i]); return; }
    // TV: a tiny cartoon made of colour cells: sky, ground, a figure that wanders, a sun. It cuts to new colours now and then
    if (now - tvSceneT >= (uint32_t)(2500 + tvScene * 400)) { tvSceneT = now; tvScene = (uint8_t)r.range(0, 4); }
    if (now - tvT < 110) return;
    tvT = now;
    static const uint8_t SC[5][4][3] = {
      { { 110, 180, 240 }, { 80, 170, 90 }, { 230, 60, 50 }, { 250, 230, 120 } }, { { 30, 40, 90 }, { 200, 210, 235 }, { 240, 150, 60 }, { 235, 235, 220 } },
      { { 240, 170, 110 }, { 150, 90, 60 }, { 60, 50, 90 }, { 250, 240, 200 } }, { { 150, 220, 220 }, { 230, 200, 130 }, { 60, 120, 200 }, { 250, 250, 240 } },
      { { 190, 150, 220 }, { 90, 60, 120 }, { 250, 220, 90 }, { 240, 240, 250 } } };
    const int ph = (int)((now / 450) % 10), fx = ph < 5 ? ph : 9 - ph, bob = (int)((now / 220) & 1);
    for (int i = 0; i < ZONE_TV_N; i++) {
      const int cx = ZONE_TV_GROUP[i] & 7, cy = ZONE_TV_GROUP[i] >> 3; int k = cy >= 4 ? 1 : 0;
      if (cx == fx && (cy == 3 - bob || cy == 4 - bob)) k = 2; else if (cx == 5 && cy == 1) k = 3;
      const uint8_t *q = SC[tvScene][k]; const int f = 225 + r.range(0, 30) - (cy & 1) * 14;
      pal[ZONE_TV_START + i] = rgb(q[0] * f >> 8, q[1] * f >> 8, q[2] * f >> 8);
    }
  }
};

// ---------------------------------------------------------------- places and sizes in the picture (house pixels)
const int FLOOR_Y = 300;                   // the line he walks along
const int WALK_SPEED = 62, RUN_SPEED = 150;             // house pixels per second
const int WIDE = 128 * S / 160, MID = 170 * S / 160, NEAR = 256 * S / 160, TIGHT = 512 * S / 160;   // zoom levels: the same shots on any screen size
const int WIDE_Y = 174;                    // camera height in the wide view
const int BX = ROOM_BX;                    // house x of the second room's own x = 0 (760)
struct Rect { int16_t x0, y0, x1, y1; uint8_t more; const uint8_t *const *mask; };   // more: the next one belongs to the same set;
                                                                              // mask: only these pixels of the box are in front of him (see drawRoomT).
                                                                              // It points at the mask's pointer, which is filled from the art pack at
                                                                              // start (after this table is made), so it is read when drawing.
// the line his feet follow at house x: lower down (nearer to us) in front of the sofa, so he passes in front of it
static inline int floorAt(int x) {
  const int a = BX + 0, b = BX + 232, R = 40;
  if (x <= a - R || x >= b + R) return FLOOR_Y;
  if (x < a) return FLOOR_Y + 22 * (x - (a - R)) / R;
  if (x > b) return FLOOR_Y + 22 * ((b + R) - x) / R;
  return FLOOR_Y + 22;
}
// parts of the room that are drawn again over him, so that he is behind them. The table and the hiding places use the exact shape
// of the furniture (art/hd/fronts/*.png): a whole box would also draw the wall round it over him, and he looked as if
// he were behind a wall.
static const Rect FRONTS[] = {
  { 1376, 234, 1552, 324, 0, nullptr },    // 0: bed: the blanket and foot of the bed, over his chin
  { 0, 0, 0, 0, 0, nullptr },
  { MASK_TABLE_X0, MASK_TABLE_Y0, MASK_TABLE_X1, MASK_TABLE_Y1, 0, &MASK_TABLE },               // 2: the dining table: the top and everything under it (his knees, and the plate in his eating pictures)
  { MASK_CHEST_X0, MASK_CHEST_Y0, MASK_CHEST_X1, MASK_CHEST_Y1, 0, &MASK_CHEST },               // 3: hide and seek: the toy chest, and the rug just in front (hides his legs when he ducks)
  { MASK_ARMCHAIR_X0, MASK_ARMCHAIR_Y0, MASK_ARMCHAIR_X1, MASK_ARMCHAIR_Y1, 0, &MASK_ARMCHAIR },  // 4: hide and seek: the armchair, and the floor just in front
  { MASK_ARMCHAIR_X0, MASK_ARMCHAIR_Y0, MASK_ARMCHAIR_X1, MASK_ARMCHAIR_Y1, 1, &MASK_ARMCHAIR },  // 5: hide and seek: the armchair and (next line) the tree, while he goes
  { MASK_TREE_X0, MASK_TREE_Y0, MASK_TREE_X1, MASK_TREE_Y1, 0, &MASK_TREE },                     //    along the wall behind the chair; 6: the tree alone, while he peeks out
};
// where his drawings get pinned on the wall, above the toy chest (bottom middle of each picture)
static const int16_t PIN_X[3] = { 1046, 1098, 1150 };
const int PIN_Y = 190;
static const uint8_t DIGIT[10][7] = { { 14, 17, 19, 21, 25, 17, 14 }, { 4, 12, 4, 4, 4, 4, 14 }, { 14, 17, 1, 2, 4, 8, 31 }, { 30, 1, 1, 14, 1, 1, 30 }, { 2, 6, 10, 18, 31, 2, 2 },
                                      { 31, 16, 30, 1, 1, 17, 14 }, { 6, 8, 16, 30, 17, 17, 14 }, { 31, 1, 2, 4, 8, 8, 8 }, { 14, 17, 17, 14, 17, 17, 14 }, { 14, 17, 17, 15, 1, 2, 12 } };
// the wall calendar's picture (234..263 x 131..148) becomes a red strip and the days left until Christmas
inline void drawCalendar(uint16_t *buf, const Cam &c, int days, const Lights &L) {
  if (days < 0 || days > 99) return;
  fillRoomRect(buf, c, 234, 131, 264, 149, L.amb(rgb(0xea, 0xc8, 0xa3))); fillRoomRect(buf, c, 234, 131, 264, 134, L.amb(rgb(0xa0, 0x21, 0x24)));
  const int n = days >= 10 ? 2 : 1, x0 = n == 2 ? 238 : 244; const uint16_t ink = L.amb(rgb(0x34, 0x13, 0x0f));
  for (int k = 0; k < n; k++) { const uint8_t *g = DIGIT[n == 2 ? (k == 0 ? days / 10 : days % 10) : days];
    for (int y = 0; y < 7; y++) for (int x = 0; x < 5; x++) if (g[y] & (16 >> x)) fillRoomRect(buf, c, x0 + k * 12 + x * 2, 135 + y * 2, x0 + k * 12 + x * 2 + 2, 137 + y * 2, ink); }
}
// the date that is `days` before Christmas (for the simulator, which is told days to Christmas)
inline void dateBeforeChristmas(int days, int &month, int &day) {
  static const int ML[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 }; month = 12; day = 25;
  while (days-- > 0) { if (--day < 1) { month = month == 1 ? 12 : month - 1; day = ML[month - 1]; } }
}
inline int daysToChristmas(int year, int month, int day) {
  auto dn = [](int y, int m, int d) { if (m < 3) { y--; m += 12; } return 365 * y + y / 4 - y / 100 + y / 400 + (153 * (m - 3) + 2) / 5 + d; };
  int target = dn(year, 12, 25); const int today = dn(year, month, day); if (today > target) target = dn(year + 1, 12, 25);
  return target - today;
}

// ---------------------------------------------------------------- small moving extras: snow, steam, sleep z's, ball, toy train
struct Extras {
  static const int NS = 26, NP = 5;
  struct P { int32_t x, y; int16_t v; } snow[NS], puff[NP]; uint32_t last = 0; bool started = false, cooking = false, zzz = false, carWest = false;
  int32_t carX = (BX + 300) * 256, carVx = 0;        // the toy car stays where he leaves it (carVx: it rolls when nudged)
  int32_t bx = (BX + 440) * 256, by = (FLOOR_Y + 2) * 256, bvx = 0, bvy = 0; int32_t zx = 0, zy = 0; uint32_t now = 0;
  bool counting = false; uint32_t countT0 = 0; int32_t countX = 0, countY = 0;      // hide and seek: the numbers over his head
  int8_t pinned[3] = { -1, -1, -1 }; uint8_t nextDrawing = 0, nextSlot = 0, lastSlot = 0;          // his drawings on the wall (until the door restarts)
  // Toys two elves build together on a visit (script.h J_BUILD): the one being built (wip: which toy, -1 none; stage 0
  // its parts in a pile, 1 put together in bare wood, 2 carved and sanded, 3 painted: finished, 4 on its way to its
  // place), and up to three by the Christmas tree (until the door restarts). Train, teddy, rocking horse, nutcracker
  // soldier, drum in turn, each in the next place: the fourth takes the oldest one's place, and as there are more kinds
  // than places the three by the tree are always different (toyCount: how many were built, kind and place from it).
  static const int TOY_KINDS = 5, TOY_Y = 291, TOSS_MS = 800;
  int bLo = BX + 250, bHi = BX + 520;       // the ball's play area (house.h narrows it while two play)
  int8_t toys[3] = { -1, -1, -1 }, wip = -1; uint8_t toyCount = 0, toyLast = 0, wipStage = 0; uint32_t wipT0 = 0; int32_t wipX = 0, wipY = 0;
  static int toySlotX(int i) { static const int16_t X[3] = { 602, 642, 676 }; return X[i]; }      // in front of the armchair and the tree's left side
  void buildStart(int32_t x, uint32_t t) { wip = (int8_t)(toyCount % TOY_KINDS); wipStage = 0; wipT0 = t; wipX = x; wipY = (FLOOR_Y + 6) * 256; }
  void buildStage(int stage, uint32_t t) { if (wip >= 0 && stage >= 1 && stage <= 4 && wipStage < 4) { wipStage = (uint8_t)stage; wipT0 = t; if (stage == 4) toyLast = (uint8_t)(toyCount % 3); } }
  void buildLand() { if (wip < 0) return; toyLast = (uint8_t)(toyCount % 3); toys[toyLast] = wip; toyCount = (uint8_t)((toyCount + 1) % (3 * TOY_KINDS)); wip = -1; }     // it is in its place
  // the visit was cut short: a finished toy still goes to its place, a half-built one is put away
  void buildEnd() { if (wip >= 0 && wipStage >= 3) buildLand(); else wip = -1; }
#ifdef HAVE_PROP_TOY_PARTS
  static const Frame &toyPic(int kind) { return kind == 0 ? PROP_TOY_TRAIN : kind == 1 ? PROP_TOY_TEDDY : kind == 2 ? PROP_TOY_HORSE : kind == 3 ? PROP_TOY_SOLDIER : PROP_TOY_DRUM; }
  static bool toysOk() { return TOY_PAL && PROP_TOY_PARTS.z && PROP_TOY_TRAIN.z && PROP_TOY_TEDDY.z && PROP_TOY_HORSE.z && PROP_TOY_SOLDIER.z && PROP_TOY_DRUM.z; }      // (a house from before them has none)
  // the toys by the tree (behind him as he walks past; drawn again over the furniture he hides behind)
  void drawBuilt(uint16_t *buf, const Cam &c) const {
    if (!toysOk()) return;
    for (int i = 0; i < 3; i++) if (toys[i] >= 0) drawSprite(buf, c, toyPic(toys[i]), toySlotX(i) * 256, TOY_Y * 256, false, 256, tpal);
  }
  // the toy being built: the pile of parts; then the toy itself in bare wood, first flat (just put together), then
  // shaded (carved and sanded); then in its colours, with a few stars round it; then it hops in an arc to its place
  void drawWip(uint16_t *buf, const Cam &c, const Lights &L) const {
    if (wip < 0 || !toysOk()) return;
    const Frame &f = toyPic(wip); const uint32_t t = now - wipT0;
    if (wipStage == 4) {
      const int32_t u = t >= (uint32_t)TOSS_MS ? 1024 : (int32_t)(t * 1024 / TOSS_MS), tx = toySlotX(toyLast) * 256, ty = TOY_Y * 256;
      const int32_t x = wipX + (int32_t)((int64_t)(tx - wipX) * u / 1024), y = wipY + (int32_t)((int64_t)(ty - wipY) * u / 1024) - 56 * 256 * u / 1024 * (1024 - u) / 256;
      drawSprite(buf, c, f, x, y, false, 256, tpal); return;
    }
    if (wipStage == 0) { drawSprite(buf, c, PROP_TOY_PARTS, wipX, wipY, false, 256, tpal); return; }
    if (wipStage == 3) drawSprite(buf, c, f, wipX, wipY, false, 256, tpal);
    else {                                                       // bare wood: each colour by how light it is (dark lines stay)
      uint16_t wood[128] = {};
      static const uint8_t W[4][3] = { { 122, 76, 44 }, { 160, 108, 66 }, { 192, 140, 90 }, { 222, 174, 118 } };
      for (int i = 0; i < (int)TOY_PAL_N && i < 128; i++) { const uint16_t q = TOY_PAL[i];
        const int y = (77 * (((q >> 11) & 31) * 255 / 31) + 150 * (((q >> 5) & 63) * 255 / 63) + 29 * ((q & 31) * 255 / 31)) >> 8;
        const uint8_t *w = W[wipStage == 1 ? 2 : y < 90 ? 0 : y < 140 ? 1 : y < 190 ? 2 : 3];
        wood[i] = L.amb(y < 40 ? q : rgb(w[0], w[1], w[2])); }
      drawSprite(buf, c, f, wipX, wipY, false, 256, wood);
    }
    if (wipStage == 3 && t < 1600) for (int k = 0; k < 6; k++) {           // finished: little stars twinkle round it
      const int ph = (int)((t / 100 + k * 3) % 8), x = (wipX >> 8) - 30 + k * 12, y = (wipY >> 8) - 18 - ((k * 37) % 30) - ph, r = ph < 4 ? 2 : 1;
      const uint16_t col = (k & 1) ? 0xFFFF : 0xFEA0;
      fillRoomRect(buf, c, x - r, y, x + r + 1, y + 1, col); fillRoomRect(buf, c, x, y - r, x + 1, y + r + 1, col);
    }
  }
#else
  static bool toysOk() { return false; }
  void drawBuilt(uint16_t *, const Cam &) const {}
  void drawWip(uint16_t *, const Cam &, const Lights &) const {}
#endif
  static void newFlake(P &s, Rng &r, bool anywhere) {
    s.x = r.range(BX + 472, BX + 590) * 256; s.y = (anywhere ? r.range(110, 214) : 110) * 256; s.v = (int16_t)r.range(10, 20);          // the round window
  }
  void step(uint32_t t, Rng &r) {
    now = t;
    if (!started) { started = true; last = t; for (auto &s : snow) newFlake(s, r, true); for (int i = 0; i < NP; i++) puff[i] = { r.range(52, 76) * 256, (176 - i * 7) * 256, (int16_t)r.range(8, 12) }; }
    const int32_t dt = (int32_t)(t - last > 200 ? 200 : t - last); last = t;
    for (auto &s : snow) { s.y += s.v * 256 * dt / 1000; s.x -= 4 * 256 * dt / 1000; if (s.y > 218 * 256) newFlake(s, r, false); }
    for (auto &q : puff) { q.y -= q.v * (cooking ? 512 : 256) * dt / 1000; if (q.y < 140 * 256) q = { r.range(52, 76) * 256, 178 * 256, (int16_t)r.range(8, 12) }; }
    if (wip >= 0 && wipStage == 4 && t - wipT0 >= (uint32_t)TOSS_MS) buildLand();      // the built toy lands in its place by the tree
    if (carVx) { carX += carVx * dt / 1000; carVx = carVx * 90 / 100; if (carVx > -3 * 256 && carVx < 3 * 256) carVx = 0;
                 if (carX < (BX + 230) * 256) { carX = (BX + 230) * 256; carVx = 0; } }
    // the ball: gravity, bounces on the floor and off the ends of the play area, slows down
    if (bvx || bvy || by < (FLOOR_Y + 2) * 256) {
      bvy += 900 * 256 / 1000 * dt; bx += bvx * dt / 1000 * 1; by += bvy * dt / 1000;
      if (by >= (FLOOR_Y + 2) * 256) { by = (FLOOR_Y + 2) * 256; bvy = bvy > 60 * 256 ? -bvy * 55 / 100 : 0; bvx = bvx * 86 / 100; if (bvx > -6 * 256 && bvx < 6 * 256) bvx = 0; }
      // (the play area's ends; closer in while two play, so each can get behind the ball: then a ball lying outside is not moved, it bounces only on its way out)
      const bool two = bLo != BX + 250;
      if (bx < bLo * 256 && (!two || bvx < 0)) { bx = bLo * 256; bvx = -bvx * 7 / 10; }
      if (bx > bHi * 256 && (!two || bvx > 0)) { bx = bHi * 256; bvx = -bvx * 7 / 10; }
    }
  }
  void drawBack(uint16_t *buf, const Cam &c, const Lights &L, bool built = true) const {      // built false: the toys' row is drawn by the caller, among the actors
    for (const auto &s : snow) { const int x = s.x >> 8, y = s.y >> 8; if (x < 0 || x >= ROOM_W || y < 0 || y >= ROOM_H) continue;
      uint8_t i; roomSpan(y, x, 1, &i); if (i >= ZONE_GLASS_START && i < ZONE_GLASS_START + ZONE_GLASS_N) fillRoomRect(buf, c, x, y, x + 2, y + 2, 0xE75D); }
#ifdef HAVE_PROP_STOOL
    drawSprite(buf, c, PROP_STOOL, 126 * 256, 298 * 256, false, 256, ppal);        // the step he stands on to reach the pot
#endif
#ifdef HAVE_PROP_DRAWING_SANTA
    static const Frame *const DRAWINGS[3] = { &PROP_DRAWING_SANTA, &PROP_DRAWING_TREE, &PROP_DRAWING_CAT };
    for (int i = 0; i < 3; i++) if (pinned[i] >= 0) {
      const Frame &d = *DRAWINGS[pinned[i]]; drawSprite(buf, c, d, PIN_X[i] * 256, PIN_Y * 256, false, 256, ppal);
      fillRoomRect(buf, c, PIN_X[i] - 1, PIN_Y - d.h - 1, PIN_X[i] + 2, PIN_Y - d.h + 2, L.amb(rgb(200, 30, 30)));      // the pin
    }
#endif
    if (built) drawBuilt(buf, c);
    static const uint16_t STEAM[4] = { 0xBD34, 0xA3EE, 0x8B0A, 0x7247 };
    for (const auto &q : puff) { const int x = q.x >> 8, y = q.y >> 8, age = clampi((178 - y) / 9, 0, 3); fillRoomRect(buf, c, x, y, x + (cooking ? 5 : 3), y + (cooking ? 5 : 3), L.amb(STEAM[age])); }
  }
  // with a visiting elf (house.h): the ball and the toy car whose place on the floor (house y * 256) is in [lo, hi)
  void drawToys(uint16_t *buf, const Cam &c, int32_t lo, int32_t hi, const Lights &L) const {
    const auto in = [&](int32_t y) { return y >= lo && y < hi; };
#ifdef HAVE_PROP_BALL
    if (in((FLOOR_Y + 2) * 256)) drawSprite(buf, c, PROP_BALL, bx, by, false, 256, ppal);
#else
    if (in((FLOOR_Y + 2) * 256)) fillRoomRect(buf, c, (bx >> 8) - 6, (by >> 8) - 12, (bx >> 8) + 6, by >> 8, rgb(220, 40, 40));
#endif
#ifdef HAVE_PROP_CAR
    if (in((FLOOR_Y + 10) * 256)) drawSprite(buf, c, PROP_CAR, carX, (FLOOR_Y + 10) * 256, carWest, 256, ppal);
#endif
    if (wip >= 0 && in(wipStage == 4 ? INT32_MAX - 1 : wipY)) drawWip(buf, c, L);   // the toy they are building (flying: in front of all)
  }
  // which: 0 everything (drawn over him); on a walk to the door, 1 the toys he is already in front of (drawn before him,
  // ey = his place on the floor) and 2 the rest (after him)
  void drawFront(uint16_t *buf, const Cam &c, int which = 0, int32_t ey = 0) const {
    const auto here = [&](int32_t floorY) { return which == 0 || (which == 1) == (floorY < ey); };
#ifdef HAVE_PROP_BALL
    if (here((FLOOR_Y + 2) * 256)) drawSprite(buf, c, PROP_BALL, bx, by, false, 256, ppal);
#else
    if (here((FLOOR_Y + 2) * 256)) fillRoomRect(buf, c, (bx >> 8) - 6, (by >> 8) - 12, (bx >> 8) + 6, by >> 8, rgb(220, 40, 40));
#endif
#ifdef HAVE_PROP_CAR
    if (here((FLOOR_Y + 10) * 256)) drawSprite(buf, c, PROP_CAR, carX, (FLOOR_Y + 10) * 256, carWest, 256, ppal);
#endif
    if (counting && which != 1) {                                              // 1 .. 10, one number every 0.8 s, each rising a little
      const uint32_t t = now - countT0; const int n = 1 + (int)(t / 800) > 10 ? 10 : 1 + (int)(t / 800), rise = (int)(t % 800) / 100;
      const int nd = n >= 10 ? 2 : 1, cx = countX >> 8, top = (countY >> 8) - rise, w = nd * 18 - 3;
      for (int pass = 0; pass < 2; pass++) for (int k = 0; k < nd; k++) { const uint8_t *g = DIGIT[nd == 2 ? (k == 0 ? 1 : 0) : n];
        for (int y = 0; y < 7; y++) for (int x = 0; x < 5; x++) if (g[y] & (16 >> x)) {
          const int px = cx - w / 2 + k * 18 + x * 3, py = top + y * 3;
          if (pass == 0) fillRoomRect(buf, c, px - 1, py - 1, px + 4, py + 4, rgb(40, 16, 12)); else fillRoomRect(buf, c, px, py, px + 3, py + 3, 0xFFFF); } }
    }
    if (zzz) for (int k = 0; k < 3; k++) {                       // three z's drifting up from his head
      const int ph = (int)((now / 30 + k * 40) % 120), x = (zx >> 8) + 8 + ph / 6 + k * 3, y = (zy >> 8) - 6 - ph / 2, sz = 2 + ph / 40; const uint16_t col = 0xFFFF;
      fillRoomRect(buf, c, x, y, x + 3 * sz, y + 1, col); fillRoomRect(buf, c, x, y + 2 * sz, x + 3 * sz, y + 2 * sz + 1, col);
      for (int i = 0; i < 2 * sz; i++) fillRoomRect(buf, c, x + 3 * sz - 1 - i * 3 / 2, y + i, x + 3 * sz - i * 3 / 2 + 1, y + i + 1, col);
    }
  }
};

}  // namespace house
