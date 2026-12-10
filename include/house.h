// The elf's house (double-size art, in parts: see below). Same code on the board and in the PC simulator
// (tools/sim.cpp). Whole numbers only in the drawing loops: this chip has no floating-point unit.
//
// House pixels: the picture is ROOM_W x ROOM_H (1552 x 336, two rooms). The screen is a 160-pixel circle.
// "Fixed" positions are house pixels * 256. Zoom 256 = one house pixel per screen pixel (close view);
// zoom 128 = the wide view, where each screen pixel is the average of four house pixels.
//
// What he does is written as short scripts (lists of steps: walk there, play this animation, cut the view to
// that spot ...), chosen by the time of day. See ACTS[] and House::pick().
//
// The parts, each including the one before:  draw.h (pictures, drawing)  world.h (lights, places, extras)
// script.h (steps, activities, the elf, the cat, things)  house.h (this: the house that runs it all, loading packs)
#pragma once
#include "script.h"
#include "font.h"                        // the letters of signs
#include "doorgeom.h"                    // the front door (visits): how far right the door spot may be

namespace house {
struct House : Cursor {                    // the Cursor (sc, pc, ...): his script and where it is up to
  int days = -1;                           // days to Christmas, -1 while the date is not known
  int month = 0, mday = 0;                 // today's date, 0 while it is not known (pack activities go by it)
  int minute = -1, dayNo = 0;              // minutes since midnight and a number that changes every day; -1 while the time is not known
  bool doorNext = false;                   // set to make him come to the door as soon as he can
  int forceAct = -1;                       // set to an ActId to make him do that next (tests, demo videos)
  const uint8_t *queue = nullptr; uint8_t queueN = 0, queueI = 0;
  Rng rng; Lights lights; Extras extras; Elf elf; Cam cam = { 560 * 256, WIDE_Y * 256, WIDE }; uint32_t last = 0;
  // the script being played
  uint8_t act = 255, lastAct = 255;        // the activity playing (255: none yet; ACT_COUNT and up are pack activities)
  // camera orders
  bool follow = true; int32_t camUp = 0, fixX = 0, fixY = 0, camZ = WIDE; bool flags[FL_N] = {}; int8_t front = -1;
  uint8_t mealDone = 0; int mealDay = -1; bool asleep = false;
  int bedMin = 20 * 60 + 30, wakeMin = 7 * 60;      // his bedtime and getting-up time (minutes since midnight; set from the door's page)
  uint8_t doorList = 0; const Step *resumeSc = nullptr; int resumePc = 0;         // a door visit asked for by a script, and where the script goes on
  bool saidGoodNight = false; uint32_t lastDoorEnd = 0;
  Rng catRng;                              // the cat's own random numbers, so it does not change his
  Cat cat;
  Thing things[NTHINGS]; int8_t scPack = -1;   // things on show; the pack whose script is playing (-1: the house's own)
  struct Sign { bool on = false; uint8_t style = 0, len = 0; int16_t x = 0, y = 0; const char *txt = nullptr; } signs[2];
  // visits (show.h drives these; docs/VISITS.md section 3). The door spot: where he walks out to the glass and comes in
  // again, in the wide view (no further right than doorgeom.h allows, so the room seen through the open door is all house)
  static int32_t homeSpot() { return clampi(BX + 520, 170, doorgeom::VISIT_X_MAX) * 256; }      // by the round window
  int32_t visDoor = homeSpot();
  bool parkWanted = false, parkStarted = false, visHome = false;   // park at the next boundary; he just started to; coming home (not turning back)
  uint16_t kicksBehind = 0, catWoken = 0;  // for the tests: kicks at a ball lying behind the kicker (two playing); times a build got the cat up
  bool lifted = false, keepY = false;      // a PUT or LIFT took him off the floor line (stool, chair, sofa); the park cut: he keeps his height
  // away: the camera tours the empty house from tourT0 until tourUntil (0: no end); otherwise, and before, it stays at
  // the door spot. tourStop: the stop it is at (-1: the door spot), so a new far stop is cut to rather than whipped to
  uint32_t tourT0 = 0, tourUntil = 0; int8_t tourStop = -1;
  // hosting a visiting elf (docs/VISITS.md section 5 items 2, 3, 7): his own walk, script cursor, unpacked frames and
  // colours (made ready when the visit is agreed, freed as he leaves). on: he is in the house (drawn and moving).
  struct Guest { bool on = false; Elf e; Cursor k; Unpacker U = { nullptr, nullptr }; uint16_t *src = nullptr, *shade = nullptr;
                 Rng rng; };              // rng: what they do together is drawn from it, never from the house's (his own day stays as it was)
  Guest guest;
  const Frame *held = nullptr;             // the host's picture held in the guest's buffer during the recall's door (guestGone)
  bool hosting = false, seeOffWanted = false, seeOffStarted = false, watchNext = false;   // together; see him off at the next joint boundary
  int8_t wantAct = -1;                     // his next activity, chosen for him (after his friend left in a hurry, he waves)
  uint8_t jointN = 0;                      // joint activities so far (the first is the arrival wave)
  int8_t lastJoint = -1, jointForce = -1;  // the last thing they did together; tests: always this one (a JointId)
  uint32_t parkCutAt = 0, hostOutAt = 0, guestOutAt = 0;   // asked to host: his activity is cut short from then; seeing off: the walks out start then
  bool holdDoor = false;                   // the front door is swinging (show.h): the view stays on the door spot
  // is pack k's season on? (its XDATES; packs without dates always are)
  bool packOpen(int k) const {
    const uint8_t *d = xdates[k]; if (!d[0]) return true; if (!month) return false;
    const int t = month * 32 + mday, a = d[0] * 32 + d[1], b = d[2] * 32 + d[3]; return a <= b ? (t >= a && t <= b) : (t >= a || t <= b);
  }

  bool night() const { return minute >= 0 && (bedMin > wakeMin ? (minute >= bedMin || minute < wakeMin) : (minute >= bedMin && minute < wakeMin)); }
  bool atDoor() const { return elf.st == Elf::DOOR_AT; }
  void leaveDoor(uint32_t now) { if (elf.st == Elf::DOOR_AT) { elf.face = F_NORTH; setClip(CLIP_WALK_N, now, false); elf.st = Elf::DOOR_GO; elf.stT0 = now; } }
  // ---- visits: going out through the front door and coming back in (show.h has the door and the timing)
  bool parked() const { return elf.st == Elf::SCRIPT && sc == A_PARK; }      // waiting at the window (or on his way there)
  bool atWindow() const { return parked() && sc[pc].op == CLIP; }              // there, facing it (since stepT0)
  bool away() const { return elf.st == Elf::AWAY; }
  void endScript(uint32_t now) { if (sc) { while (sc[pc].op != END) pc++; stepT0 = now; entered = false; } }
  // e (his elf or the guest's) walks from where it stands to the glass at x, growing to life size, then goes down out of view
  void walkOut(Elf &e, int32_t x, uint32_t now) {
    e.visX0 = e.x; e.visY0 = e.y; e.visX1 = x; e.scale = 256;
    e.face = F_SOUTH; setClip(e, CLIP_WALK_S, now, false); e.st = Elf::VISIT_COME; e.stT0 = now;
  }
  // he goes out, from the window or wherever he stands between steps: his script ends; the door spot is where he is
  void visitOut(uint32_t now) {
    sc = nullptr; front = -1; for (bool &f : flags) f = false;
    visDoor = clampi(elf.x >> 8, 170, doorgeom::VISIT_X_MAX) * 256; walkOut(elf, visDoor, now);
  }
  // e walks back into the room from the glass (shrinking as it goes, its back to us), to x
  void walkIn(Elf &e, uint32_t now, int32_t x) {
    e.visX0 = e.x; e.visX1 = x; e.visY0 = e.y; e.visS0 = e.scale;
    e.visMs = visitLife > 256 ? (uint32_t)INWALK_MS * (uint32_t)clampi(e.scale - 256, 0, visitLife - 256) / (uint32_t)(visitLife - 256) : 0;   // as far as it came
    e.face = F_NORTH; setClip(e, CLIP_WALK_N, now, false); e.st = Elf::VISIT_IN; e.stT0 = now;
  }
  // e comes up from below the glass (at the door spot if it is away, else from where it sank to), then walks in to x
  void comeUp(Elf &e, uint32_t now, int32_t x) {
    if (e.st == Elf::AWAY) { e.x = visDoor; e.y = VISIT_Y_OUT * 256; e.scale = visitLife; }
    e.visY0 = e.y; e.visX1 = x; e.face = F_NORTH; setClip(e, CLIP_WALK_N, now, false); e.st = Elf::VISIT_UP; e.stT0 = now;
  }
  // he comes up and walks in (to the door spot, or where he sank; to dx beside it when he brings a guest); home: glad
  // to be back at the end, and the cat comes to him
  void visitUp(uint32_t now, bool home, int32_t dx = 0) {
    sc = nullptr; front = -1; visHome = home; comeUp(elf, now, (elf.st == Elf::AWAY ? visDoor : elf.x) + dx);
  }
  // the visit is off before the door opened: he turns back into the room, or comes back up if he had started down
  void visitBack(uint32_t now) {
    if (elf.st == Elf::VISIT_COME) { visHome = false; walkIn(elf, now, elf.x); }
    else if (elf.st == Elf::VISIT_DOWN || elf.st == Elf::AWAY) visitUp(now, false);
  }
  // ---- hosting
  // his colours (outfitTable, look.h) and room for his frames, kept until he has gone; false: no memory for them
  bool guestPrepare(const uint16_t *colours, uint32_t seed = 1) {
    guestRelease();
    int maxf = 0;                         // his frames come from the house pack, which can be newer than this firmware
    for (int c = 0; c < CLIP_COUNT_; c++) for (int i = 0; i < CLIPS[c].n; i++) maxf = CLIPS[c].f[i].w * CLIPS[c].f[i].h > maxf ? CLIPS[c].f[i].w * CLIPS[c].f[i].h : maxf;
    // one frame's room (his frames are unpacked in the house's own buffer, which has room for two: draw.h framePx)
    if (2 * maxf > (int)sizeof dec) return false;
    uint8_t *b = (uint8_t *)xalloc((size_t)maxf); uint16_t *p = (uint16_t *)xalloc(2 * 256 * sizeof(uint16_t), true);
    if (!b || !p) { free(b); free(p); return false; }
    guest.U = Unpacker{ b, nullptr, maxf }; guest.src = p; guest.shade = p + 256; memcpy(guest.src, colours, 256 * sizeof(uint16_t));
    guestSrc = guest.src; guestShade = guest.shade; palDirty = true; watchNext = false; wantAct = -1;
    guest.rng.s = seed ? seed : 1; lastJoint = -1; return true;
  }
  void guestRelease() {
    if (guest.src && guestSrc == guest.src) { guestSrc = nullptr; guestShade = nullptr; }      // (only if they are this house's: the PC runs two houses)
    free(guest.U.buf); free(guest.src); guest = Guest{}; held = nullptr; extras.buildEnd();
    hosting = seeOffWanted = seeOffStarted = false; hostOutAt = guestOutAt = 0;      // (watchNext is his: kept)
  }
  // the guest has left by the recall's door, where the host stays in the room. While a door shows, the shared unpack
  // buffer holds the yard's picture; with the host unpacked there too, both would be unpacked again on every frame.
  // So the host's picture of this moment is copied into the guest's buffer (kept until that door has shut) and he is
  // drawn from it, standing still, while the door swings
  void guestGone(uint32_t now) {
    uint8_t *b = guest.U.buf; uint16_t *p = guest.src, *q = guest.shade; const int cap = guest.U.cap;
    guest = Guest{}; guest.U = Unpacker{ b, nullptr, cap }; guest.src = p; guest.shade = q; held = nullptr;
    const Frame &f = CLIPS[elf.clip].f[frameOf(now)];
    if (b && f.zlen && f.w * f.h <= cap) { memcpy(b, framePx(f, elfU), (size_t)f.w * f.h); guest.U.have = &f; held = &f; }
    extras.buildEnd(); hosting = seeOffWanted = seeOffStarted = false; hostOutAt = guestOutAt = 0;
  }
  bool guestReady() const { return guest.U.buf != nullptr; }
  // the guest comes up from below the glass at the door spot and walks in to the host's right; then they are together
  void guestUp(uint32_t now) {
    guest.e = Elf{}; guest.k = Cursor{}; guest.e.st = Elf::AWAY; guest.on = true;
    hosting = true; jointN = 0; seeOffStarted = false;            // (a see-off asked for already stands)
    comeUp(guest.e, now, visDoor + ARRIVE_SIDE * 256);
  }
  // seeing him off, at a joint boundary: both turn to the glass a moment while the view widens, then walk out to it
  // side by side (the door spot between them), the guest first, the host HOST_LAG_MS after (step() and guestStep())
  void seeOff(uint32_t now) {
    hosting = false; seeOffStarted = true; follow = true; camZ = WIDE; camUp = 0;
    visDoor = clampi(((elf.x + guest.e.x) / 2) >> 8, 170, doorgeom::VISIT_X_MAX) * 256;
    guest.k = Cursor{}; guest.e.face = F_SOUTH; setClip(guest.e, CLIP_IDLE_S, now, false); guestOutAt = (now + SEEOFF_BEAT_MS) | 1;
    elf.face = F_SOUTH; setClip(CLIP_IDLE_S, now, false); sc = A_JWAIT; pc = 0; stepT0 = now; entered = false; scPack = -1;
    hostOutAt = (now + SEEOFF_BEAT_MS + HOST_LAG_MS) | 1;
  }
  // called home in a hurry: the guest walks out now from where he is (or goes back down if still coming in); the host
  // stops what they were doing and watches him go
  void recall(uint32_t now) {
    hosting = false; seeOffWanted = false; watchNext = true; endScript(now);
    Elf &g = guest.e; guest.k = Cursor{};
    if (g.st == Elf::VISIT_UP) { g.visY0 = g.y; setClip(g, CLIP_CROUCH_S, now, true); g.st = Elf::VISIT_DOWN; g.stT0 = now; }     // still at the glass: back down
    else if (g.st == Elf::VISIT_IN) {             // part-way in: his walk in played backwards, to the glass (the same curve), then down
      const uint32_t t = now - g.stT0; const int32_t u = 1024 - (t >= g.visMs ? 1024 : (int32_t)((uint64_t)t * 1024 / (g.visMs ? g.visMs : 1)));
      const int32_t in = g.visX1, door = g.visX0;
      g.visX0 = in; g.visY0 = floorAt(in >> 8) * 256; g.visX1 = door; g.face = F_SOUTH; setClip(g, CLIP_WALK_S, now, false);
      g.st = Elf::VISIT_COME; g.stT0 = now - (uint32_t)u * VISIT_COME_MS / 1024; }
    else if (g.st == Elf::SCRIPT) {               // no time for the view to widen as he goes (he must be gone within 3.5 s): it cuts
      guestOutAt = 0; visDoor = clampi(g.x >> 8, 170, doorgeom::VISIT_X_MAX) * 256; walkOut(g, visDoor, now);
      cam.x = visDoor; cam.y = WIDE_Y * 256; cam.zoom = WIDE; }
  }
  // seeing him off, during the beat before they walk: called home in a hurry instead, the guest sets off now (the view
  // cuts wide: he must be gone within 3.5 s), the host HOST_LAG_MS after him
  void seeOffNow(uint32_t now) {
    if (!guestOutAt) return;
    guestOutAt = 0; walkOut(guest.e, visDoor + SEEOFF_SIDE * 256, now); hostOutAt = (now + HOST_LAG_MS) | 1;
    cam.x = visDoor; cam.y = WIDE_Y * 256; cam.zoom = WIDE;
  }
  // can they do this together in this house? (building needs the hammering clip and the toys' pictures)
  bool jointOk(int j) const {
    if (j != JT_BUILD) return true;
#ifdef HAVE_PROP_TOY_PARTS
    return CLIP_HAMMER_E >= CLIP_HOUSE_MIN && CLIPS[CLIP_HAMMER_E].n && Extras::toysOk();
#else
    return false;
#endif
  }
  // what they do next together: by weight, from the guest's random numbers, never the same twice running
  uint8_t pickTogether() {
    if (jointForce >= 0 && jointForce < JT_COUNT && jointOk(jointForce)) return (uint8_t)(lastJoint = jointForce);
    int total = 0; for (int j = 0; j < JT_COUNT; j++) if (j != lastJoint && jointOk(j)) total += JOINT_WEIGHT[j];
    int r = guest.rng.range(0, total - 1), pick = JT_DANCE;
    for (int j = 0; j < JT_COUNT; j++) if (j != lastJoint && jointOk(j)) { if (r < JOINT_WEIGHT[j]) { pick = j; break; } r -= JOINT_WEIGHT[j]; }
    return (uint8_t)(lastJoint = (int8_t)pick);
  }
  // his script ended (with a guest, or after one): what next, chosen for him or together with the guest (both cursors
  // start at once when the guest has finished his part too; until then he waits where he is). true: handled (else he
  // picks something of his own)
  bool hostBoundary(uint32_t now) {
    const auto wait = [&](const Step *w) { setClip(idleClip(), now, false); sc = w; pc = 0; stepT0 = now; entered = false; scPack = -1; return true; };
    if (wantAct >= 0) { const uint8_t a = (uint8_t)wantAct; wantAct = -1; start(a, now); return true; }
    if (watchNext) { watchNext = false; return wait(A_WATCH); }
    if (!guest.on) return false;
    if (!hosting) return hostOutAt ? wait(A_JWAIT) : false;
    const bool guestFree = guest.e.st == Elf::SCRIPT && (!guest.k.sc || guest.k.sc[guest.k.pc].op == END);
    if (!guestFree) return wait(A_JWAIT);
    if (seeOffWanted) { seeOffWanted = false; seeOff(now); return true; }
    // the arrival wave (a house from before the side-on wave: facing us); then in turn something to do and a moment's talk
    const Joint &j = jointN == 0 ? (CLIP_WAVE_E >= CLIP_HOUSE_MIN && CLIPS[CLIP_WAVE_E].n ? J_ARRIVE : J_ARRIVE_S) : (jointN & 1) ? JOINTS[pickTogether()] : J_TALK;
    if (jointN < 255) jointN++;
    sc = j.host; pc = 0; stepT0 = now; entered = false; scPack = -1; sync = 0;
    guest.k = Cursor{}; guest.k.sc = j.guest; guest.k.stepT0 = now;
    return true;
  }
  void guestStep(uint32_t now, uint32_t dt) {
    if (!guest.on) return;
    Elf &g = guest.e; Cursor &k = guest.k;
    if (g.st == Elf::SCRIPT && guestOutAt && (int32_t)(now - guestOutAt) >= 0) { guestOutAt = 0; walkOut(g, visDoor + SEEOFF_SIDE * 256, now); }
    if (g.st != Elf::SCRIPT) { visitWalk(g, false, now, now - g.stT0); return; }
    if (k.sc && k.sc[k.pc].op == END) { k.sc = nullptr; setClip(g, idleClip(g), now, false); }     // his part done: he waits for the host
    if (k.sc) for (int guard = 0; guard < 12 && k.sc[k.pc].op != END && runStep(k, g, true, now, dt); guard++) {}
  }
  // the door started (after a restart) with him away: the empty house, the cat by the fire
  void awayBoot(uint32_t now) {
    Elf &e = elf; sc = nullptr; front = -1; for (bool &f : flags) f = false; asleep = false; doorNext = false;
    visDoor = homeSpot(); e.x = visDoor; e.y = VISIT_Y_OUT * 256; e.scale = visitLife; e.st = Elf::AWAY; e.stT0 = now;
    tourT0 = now | 1; tourUntil = 0; tourStop = -1;
  }
  // the walks (docs/VISITS.md section 3). u runs 0 .. 1024 over the walk; k = u * u / 1024, so his size changes as it
  // would coming nearer: slowly while far, fast close to the glass (and the other way round going in)
  void visitWalk(Elf &e, bool his, uint32_t now, uint32_t t) {
    const auto lerp = [](int32_t a, int32_t b, int32_t k) { return a + (int32_t)((int64_t)(b - a) * k / 1024); };
    const auto upTo = [&](uint32_t D) { return t >= D ? (int32_t)1024 : (int32_t)((uint64_t)t * 1024 / D); };
    switch (e.st) {
      case Elf::VISIT_COME: { const int32_t u = upTo(VISIT_COME_MS), k = u * u / 1024;
        e.scale = lerp(256, visitLife, k); e.y = lerp(e.visY0, VISIT_Y_AT * 256, k); e.x = lerp(e.visX0, e.visX1, u);
        if (u == 1024) { e.visY0 = e.y; setClip(e, CLIP_CROUCH_S, now, true); e.st = Elf::VISIT_DOWN; e.stT0 = now; }
        break; }
      case Elf::VISIT_DOWN: { const int32_t u = upTo(VISIT_DOWN_MS), k = u * u / 1024;      // crouches, and drops faster and faster
        e.y = lerp(e.visY0, VISIT_Y_OUT * 256, k);
        if (u == 1024) { e.st = Elf::AWAY; e.stT0 = now; }
        break; }
      case Elf::VISIT_UP: { const int32_t u = upTo(UP_MS), k = 1024 - (1024 - u) * (1024 - u) / 1024;   // quick from below, settling at the glass
        e.y = lerp(e.visY0, VISIT_Y_AT * 256, k);
        if (u == 1024) walkIn(e, now, e.visX1);
        break; }
      case Elf::VISIT_IN: { const int32_t u = 1024 - upTo(e.visMs), k = u * u / 1024, fy = floorAt(e.visX1 >> 8) * 256;
        e.scale = lerp(256, e.visS0, k); e.y = lerp(fy, e.visY0, k); e.x = lerp(e.visX1, e.visX0, u);
        if (u == 0) {
          e.scale = 256; e.x = e.visX1; e.y = fy; e.face = F_SOUTH; setClip(e, CLIP_IDLE_S, now, false); e.st = Elf::SCRIPT;
          if (!his) { guest.k = Cursor{}; break; }                  // the guest: waits for the host to start what they do
          sc = visHome ? A_HOME : nullptr; pc = 0; stepT0 = now; entered = false; scPack = -1;
          if (visHome) { cat.st = Cat::FOLLOW; cat.stT0 = now; cat.stLen = (uint32_t)catRng.range(20000, 40000); }     // the cat comes to him
          visHome = false;
        }
        break; }
      default: break;
    }
  }
  // the empty house while he is away: the camera goes round by itself, the same tour every time (no random numbers).
  // Between far stops the view cuts, as the night's tour does; near ones it glides to; the cat's stop follows the cat
  void tourAim(uint32_t now, int32_t &tx, int32_t &ty, int32_t &tz) {
    struct Stop { int16_t x, y; uint8_t zoom, secs; };           // x -1: the cat, wherever it is (y: how far above it)
    static const Stop STOPS[] = { { -1, 50, 1, 18 }, { 690, 190, 1, 14 }, { BX + 520, 164, 2, 12 }, { 1450, 236, 1, 16 } };
    const int n = sizeof STOPS / sizeof STOPS[0]; uint32_t all = 0; for (const Stop &s : STOPS) all += s.secs;
    int i = -1;
    if (tourT0 && (int32_t)(now - tourT0) >= 0 && (!tourUntil || (int32_t)(now - tourUntil) < 0)) {
      uint32_t t = (now - tourT0) / 1000 % all; i = 0; while (i < n - 1 && t >= STOPS[i].secs) { t -= STOPS[i].secs; i++; } }
    if (i < 0) { tx = visDoor; ty = WIDE_Y * 256; tz = WIDE; }
    else { const Stop &s = STOPS[i]; tz = s.zoom == 0 ? WIDE : s.zoom == 1 ? MID : NEAR;
           if (s.x < 0) { tx = cat.x; ty = cat.y - s.y * 256; } else { tx = s.x * 256; ty = s.y * 256; } }
    if (i != tourStop) {
      tourStop = (int8_t)i; const int32_t dx = tx - cam.x, dy = ty - cam.y, far = 200 * 256;
      if (dx > far || dx < -far || dy > far || dy < -far) { cam.x = tx; cam.y = ty; cam.zoom = tz; }
    }
  }
  void begin(uint32_t seed, uint32_t now) {
    for (int y = 0; y < S; y++) { const int d = 2 * y - (S - 1); hw[y] = (uint8_t)(isqrt(S * S - d * d) / 2); }
    if (seed) { rng.s = seed; catRng.s = seed * 2654435761u | 1; }
    last = now; elf.clipT0 = now; lights.step(now, rng, false, 0);
  }
  // his animation (or a guest's, e): which clip, from when, once or looping
  static void setClip(Elf &e, uint8_t c, uint32_t now, bool once) { if (e.clip != c || e.once != once || once) { e.clip = c; e.clipT0 = now; e.once = once; } }
  void setClip(uint8_t c, uint32_t now, bool once) { setClip(elf, c, now, once); }
  static uint8_t idleClip(const Elf &e) { return e.face == F_SOUTH ? CLIP_IDLE_S : e.face == F_NORTH ? CLIP_IDLE_N : CLIP_IDLE_E; }
  uint8_t idleClip() const { return idleClip(elf); }
  static int frameOf(const Elf &e, uint32_t now) { const Clip &cl = CLIPS[e.clip]; if (cl.n <= 1) return 0; const int f = (int)((now - e.clipT0) * cl.fps / 1000);
    return f < cl.n ? f : e.once ? cl.n - 1 : cl.loop + (f - cl.loop) % (cl.n - cl.loop); }
  int frameOf(uint32_t now) const { return frameOf(elf, now); }
  uint32_t clipMs(uint8_t c) const { return (uint32_t)CLIPS[c].n * 1000 / CLIPS[c].fps; }

  // what next: by the clock when it is known, otherwise (and in between) something at random
  // is pack activity i's time now? (its dates, which may run over New Year, and its hours)
  bool xactOpen(int i) const {
    const XAct &x = XACTS[i];
    if (x.m0) { if (!month) return false; const int t = month * 32 + mday, a = x.m0 * 32 + x.d0, b = x.m1 * 32 + x.d1;
                if (a <= b ? (t < a || t > b) : (t < a && t > b)) return false; }
    if (x.h0 || x.h1 < 24) { if (minute < 0) return false; const int h = minute / 60; if (h < x.h0 || h >= x.h1) return false; }
    return true;
  }
  uint8_t pick() {
    if (forceAct >= 0 && forceAct < actCount()) { const uint8_t a = (uint8_t)forceAct; forceAct = -1; return a; }
    if (queue && queueI < queueN) return queue[queueI++];
    if (night()) return ACT_BED;
    if (minute >= 0) {
      if (mealDay != dayNo) { mealDay = dayNo; mealDone = 0; }
      const int m = minute, w = (m >= 7 * 60 + 20 && m < 9 * 60) ? 1 : (m >= 12 * 60 && m < 13 * 60 + 30) ? 2 : (m >= 18 * 60 && m < 19 * 60 + 30) ? 4 : 0;
      if (w && !(mealDone & w)) { mealDone |= (uint8_t)w; return ACT_MEAL; }
    }
    // a pack's "once a day" activity whose time has come (Santa on Christmas Eve, fireworks on New Year's Eve)
    for (int i = 0; i < nXActs; i++) if ((XACTS[i].flags & pk::AF_DUE) && XACTS[i].doneDay != dayNo && xactOpen(i)) { XACTS[i].doneDay = dayNo; return (uint8_t)(ACT_COUNT + i); }
    // otherwise at random, by weight; pack activities whose time it is join in (with none, exactly as before)
    int extra = 0; for (int i = 0; i < nXActs; i++) if (XACTS[i].replaces == 255 && ACT_COUNT + i != lastAct && xactOpen(i)) extra += XACTS[i].weight;
    int total = extra; for (int i = 0; i < ACT_COUNT; i++) if (i != lastAct) total += ACT_WEIGHT[i];
    int r = rng.range(0, total - 1); uint8_t a = ACT_WAVE;
    for (int i = 0; i < ACT_COUNT; i++) if (i != lastAct) { if (r < ACT_WEIGHT[i]) { a = (uint8_t)i; r = -1; break; } r -= ACT_WEIGHT[i]; }
    if (r >= 0) for (int i = 0; i < nXActs; i++) if (XACTS[i].replaces == 255 && ACT_COUNT + i != lastAct && xactOpen(i)) { if (r < XACTS[i].weight) { a = (uint8_t)(ACT_COUNT + i); break; } r -= XACTS[i].weight; }
    for (int i = 0; i < nXActs; i++) if (XACTS[i].replaces == a && xactOpen(i)) return (uint8_t)(ACT_COUNT + i);     // a pack's version of it, in its season
    return a;
  }
  int hideAt = -1;                         // tests: always hide in this place (0 chest, 1 armchair, 2 tree)
  void start(uint8_t a, uint32_t now) {
    act = a; scPack = a >= ACT_COUNT ? (int8_t)XACTS[a - ACT_COUNT].pack : -1;
    sc = a >= ACT_COUNT ? XACTS[a - ACT_COUNT].sc : a == ACT_HIDE ? HIDES[hideAt >= 0 ? hideAt % 3 : rng.range(0, 2)] : ACTS[a]; pc = 0; stepT0 = now; entered = false;
  }
  // in pack scripts: clips 128 + i are the pack's own; zooms are given for the 160-pixel screen
  uint8_t cid(int v) const { return scPack >= 0 && v >= 128 ? (uint8_t)(xclipBase[scPack] + v - 128) : (uint8_t)v; }
  int zm(int v) const { return scPack >= 0 ? v * S / 160 : v; }
  static void next(Cursor &k, uint32_t now) { k.pc++; k.stepT0 = now; k.entered = false; }
  void next(uint32_t now) { next(*this, now); }

  // one script step of cursor k, moving e (his own: k is the house's Cursor, e is elf); returns true when it finished
  // within this frame and the next can start at once. A guest's cursor (visits) moves only its elf: steps that act on
  // the house (the view, lights, furniture, things, signs, the cat, the door) are passed over.
  bool runStep(Cursor &k, Elf &e, bool guest, uint32_t now, uint32_t dt) {
    const Step &s = k.sc[k.pc]; const uint32_t t = now - k.stepT0; const bool first = !k.entered; k.entered = true;
    if (!guest) {
      // asked to host: no porthole visit, no going behind furniture, and no climbing onto the stool, a chair or the
      // sofa (he would be there too long to be at the window in time): his activity ends here instead
      const auto off = [](int x, int y) { const int d = y - floorAt(x); return d <= -16 || d >= 16; };
      const bool up = (s.op == PUT && off(s.a, s.b)) || (s.op == LIFT && off(e.x >> 8, s.a));
      if (parkWanted && parkCutAt && (s.op == DOOR || (s.op == FRONT && s.a >= 0) || (up && !lifted))) {
        doorNext = false; while (k.sc[k.pc].op != END) k.pc++; k.stepT0 = now; k.entered = false; return false; }
      if (s.op == PUT || s.op == LIFT) lifted = up; else if (s.op == GO || s.op == RUN || s.op == PINGO || s.op == TOCAR) lifted = false;
    }
    if (guest) switch (s.op) { case GO: case RUN: case FACE: case PUT: case CLIP: case ONCE: case WAIT: case KICK: case CHASE: case SLIDE: case LIFT: case SYNC: case TOYGO: case END: break;
                               default: next(k, now); return true; }
    const auto clipId = [&](int v) { return guest ? (uint8_t)v : cid(v); };
    if ((s.op == CLIP || s.op == ONCE) && !CLIPS[clipId(s.a)].n) { next(k, now); return true; }      // a later clip this house lacks: passed over
    switch (s.op) {
      case GO: case RUN: case PINGO: case TOYGO: {               // (TOYGO dx: run to dx beside the toy just built, at its place)
        const bool run = s.op == RUN || s.op == TOYGO;
        const int tgx = s.op == PINGO ? PIN_X[s.b ? extras.lastSlot : extras.nextSlot] + s.a : s.op == TOYGO ? Extras::toySlotX(extras.toyLast) + s.a : s.a;
        const int tgy = s.op == PINGO ? 296 : s.b;                   // (TOYGO: just behind the toys' row, so the toys stand in front of their feet)
        if (first) { k.goX0 = e.x; k.goY0 = e.y; }
        // (a guest keeps a few pixels nearer to us than the host's line: where they cross, one passes in front of the other)
        const int32_t tx = tgx * 256, ty = s.op == TOYGO ? (Extras::TOY_Y - 5) * 256 : tgy * 256 + (guest ? GUEST_LANE * 256 : 0), sp = (run ? RUN_SPEED : WALK_SPEED) * 256 * (int32_t)dt / 1000;
        if (tx == e.x) { e.y = ty; next(k, now); return true; }
        e.face = tx > e.x ? F_EAST : F_WEST; setClip(e, run ? CLIP_RUN_E : CLIP_WALK_E, now, false);
        if (tx - e.x > sp) e.x += sp; else if (e.x - tx > sp) e.x -= sp; else e.x = tx;
        { const int32_t path = floorAt(e.x >> 8) * 256 + (guest ? GUEST_LANE * 256 : 0), R = 40 * 256, dS = e.x > k.goX0 ? e.x - k.goX0 : k.goX0 - e.x, dE = tx > e.x ? tx - e.x : e.x - tx;
          int32_t y = path; if (dS < R) y = k.goY0 + (int32_t)((int64_t)(path - k.goY0) * dS / R); if (dE < R) y = ty + (int32_t)((int64_t)(y - ty) * dE / R); e.y = y; }
        if (e.x == tx) { setClip(e, idleClip(e), now, false); next(k, now); }
        return false; }
      case FACE: e.face = (uint8_t)s.a; setClip(e, idleClip(e), now, false); next(k, now); return true;
      case PUT: e.x = s.a * 256; e.y = s.b * 256; next(k, now); return true;
      case TOCAR: {                                              // to the end of the car that leaves room to push it across the rug
        const bool west = extras.carX > (BX + 330) * 256; const int32_t tx = extras.carX + (west ? 62 : -62) * 256, sp = WALK_SPEED * 256 * (int32_t)dt / 1000;
        if (tx == e.x) { e.face = west ? F_WEST : F_EAST; setClip(e, idleClip(e), now, false); next(k, now); return false; }
        e.face = tx > e.x ? F_EAST : F_WEST; setClip(e, CLIP_WALK_E, now, false);
        if (tx - e.x > sp) e.x += sp; else if (e.x - tx > sp) e.x -= sp; else e.x = tx;
        { const int32_t path = floorAt(e.x >> 8) * 256, dEnd = tx > e.x ? tx - e.x : e.x - tx, R = 40 * 256, ty = (FLOOR_Y + 6) * 256; e.y = dEnd < R ? ty + (int32_t)((int64_t)(path - ty) * dEnd / R) : path; }
        return false; }
      case PUSH: {
        if (first) { k.slideX0 = e.x; setClip(e, CLIP_PUSH_E, now, false); }
        const int32_t dir = e.face == F_WEST ? -1 : 1, sp = 30 * 256 * (int32_t)dt / 1000; e.x += dir * sp; extras.carX = e.x + dir * 62 * 256; extras.carWest = dir < 0;
        const int32_t gone = (e.x - k.slideX0) * dir;
        if (gone >= s.a * 256 || extras.carX < (BX + 230) * 256 || extras.carX > (BX + 470) * 256) { setClip(e, idleClip(e), now, false); next(k, now); }
        return false; }
      case CLIP: if (first) setClip(e, clipId(s.a), now, false); if (t >= (uint32_t)s.b * 100) { next(k, now); return s.b == 0; } return false;
      case ONCE: if (first) setClip(e, clipId(s.a), now, true); if (t >= clipMs(clipId(s.a)) + (uint32_t)s.b * 100) next(k, now); return false;
      case WAIT: if (t >= (uint32_t)s.a * 100) next(k, now); return false;
      case SHOT: follow = true; camZ = zm(s.a); camUp = s.b; next(k, now); return true;
      case CUT: case PAN: follow = false; camZ = zm(s.a); fixX = s.b * 256; fixY = s.c * 256; if (s.op == CUT) { cam.x = fixX; cam.y = fixY; cam.zoom = camZ; } next(k, now); return true;
      case SET: flags[s.a] = s.b != 0; if (s.a == FL_COUNT && s.b) { extras.countT0 = now; } next(k, now); return true;
      case LIFT: { if (first) k.goY0 = e.y; const uint32_t D = (uint32_t)s.b * 100 + 1; e.y = k.goY0 + (int32_t)((int64_t)(s.a * 256 - k.goY0) * (t > D ? D : t) / D); if (t >= D) next(k, now); return false; }
      case DOOR:
        if (s.a == 2 && saidGoodNight) { next(k, now); return true; }                          // good night only once a night
        if (s.a == 2 && !doorNext && lastDoorEnd && now - lastDoorEnd < 30000) { if (first) setClip(e, idleClip(e), now, false); return false; }     // just back from the door: wait a little first
        if (first) { doorNext = true; doorList = (uint8_t)s.a; } return false;       // step() takes him to the door and comes back to the next step
      case PIN: { const uint8_t slot = extras.nextSlot; extras.pinned[slot] = (int8_t)extras.nextDrawing; extras.lastSlot = slot;
        extras.nextDrawing = (uint8_t)((extras.nextDrawing + 1) % 3); extras.nextSlot = (uint8_t)((slot + 1) % 3); next(k, now); return true; }
      case NUDGE:
        if (extras.bx > s.a * 256 && extras.bx < s.b * 256) { extras.bvx = -170 * 256; extras.bvy = -60 * 256; extras.by -= 256; }
        if (extras.carX > (s.a - 26) * 256 && extras.carX < (s.b + 26) * 256) { extras.carVx = -150 * 256; extras.carWest = true; }
        next(k, now); return true;
      case PINSHOT: follow = false; camZ = zm(s.a); fixX = PIN_X[extras.lastSlot] * 256; fixY = (PIN_Y - 20) * 256; cam.x = fixX; cam.y = fixY; cam.zoom = camZ; next(k, now); return true;
      case FRONT: front = (int8_t)s.a; next(k, now); return true;
      case KICK: if (this->guest.on && (e.face == F_WEST ? extras.bx > e.x : extras.bx < e.x)) kicksBehind++;      // (tests: the ball must lie the way he kicks)
        extras.bvx = (e.face == F_WEST ? -s.a : s.a) * 256; extras.bvy = s.b * 256; extras.by -= 256; next(k, now); return true;
      case CHASE: {                                              // run to just behind the ball
        // CHASE lo, hi, side (all 0: anywhere in the play area, on the side he is on; visits: his own half, 1 west of it, 2 east)
        const int32_t bx = extras.bx; const int lo = s.a ? s.a : BX + 240, hi = s.b ? s.b : BX + 530;
        const int32_t tx = clampi(bx + (s.c == 1 ? -22 : s.c == 2 ? 22 : e.x < bx ? -22 : 22) * 256, lo * 256, hi * 256), sp = RUN_SPEED * 256 * (int32_t)dt / 1000;
        const bool still = extras.bvx > -40 * 256 && extras.bvx < 40 * 256;
        if ((e.x - tx < 4 * 256 && tx - e.x < 4 * 256 && still) || t > 7000) { setClip(e, idleClip(e), now, false); next(k, now); return false; }
        e.face = tx > e.x ? F_EAST : F_WEST; setClip(e, CLIP_RUN_E, now, false);
        if (tx - e.x > sp) e.x += sp; else if (e.x - tx > sp) e.x -= sp; else e.x = tx;
        return false; }
      case SLIDE: { if (first) k.slideX0 = e.x; const uint32_t D = (uint32_t)s.b * 100; e.x = k.slideX0 + (int32_t)((int64_t)(s.a * 256 - k.slideX0) * (t > D ? D : t) / D); if (t >= D) next(k, now); return false; }
      case SLEEP: asleep = true;
        { const uint32_t ph = (t / 1000) % 64;                    // through the night the view moves round: bed, his face, the fire and tree, the snow, bed again
          if (ph < 22) { follow = false; camZ = MID; fixX = 1450 * 256; fixY = 236 * 256; } else if (ph < 32) { follow = false; camZ = NEAR; fixX = 1424 * 256; fixY = 222 * 256; }
          else if (ph < 44) { follow = false; camZ = WIDE; fixX = 600 * 256; fixY = WIDE_Y * 256; } else if (ph < 54) { follow = false; camZ = NEAR; fixX = (BX + 520) * 256; fixY = 164 * 256; }
          else { follow = true; camZ = WIDE; camUp = 0; }
          const uint32_t edge = (t / 1000) % 64; if ((edge == 22 || edge == 32 || edge == 44 || edge == 54 || edge == 0) && t % 1000 < dt) { cam.x = follow ? e.x : fixX; cam.y = follow ? (camUp ? e.y - camUp * 256 : WIDE_Y * 256) : fixY; cam.zoom = camZ; } } if (!night() && t > 4000) { asleep = false; next(k, now); } else if ((doorNext || forceAct >= 0) && t > 4000) { asleep = false; next(k, now); } return false;
      case THING: { Thing &h = things[s.a & 15]; h.on = true; h.layer = (uint8_t)((s.a >> 4) & 3); h.west = (s.a & 128) != 0; h.clip = cid(s.b); h.once = false; h.clipT0 = now;
        h.x = h.x1 = s.c * 256; h.y = h.y1 = s.d * 256; h.mvD = 0; next(k, now); return true; }
      case THINGCLIP: { Thing &h = things[s.a & 15]; h.clip = cid(s.b); h.west = s.c != 0; h.once = s.d != 0; h.clipT0 = now; next(k, now); return true; }
      case MOVE: { Thing &h = things[s.a & 15]; h.x0 = h.x; h.y0 = h.y; h.x1 = s.b * 256; h.y1 = s.c * 256; h.mvT0 = now; h.mvD = (uint32_t)s.d * 100 + 1; next(k, now); return true; }
      case GONE: for (int i = 0; i < NTHINGS; i++) if (s.a < 0 || s.a == i) things[i].on = false; next(k, now); return true;
      case SIGN: { Sign &g = signs[s.a & 1]; const pk::View &v = xview[scPack]; const pk::Ent &e = v.ents()[s.d];
        g.on = true; g.style = (uint8_t)((s.a >> 4) & 1); g.x = s.b; g.y = s.c; g.txt = (const char *)(v.base + e.off); g.len = (uint8_t)e.len; next(k, now); return true; }
      case UNSIGN: for (int i = 0; i < 2; i++) if (s.a < 0 || s.a == i) signs[i].on = false; next(k, now); return true;
      case CATDO: cat.xclip = cid(s.a); cat.xT0 = now; cat.xUntil = now + (uint32_t)s.b * 100; if (s.c >= 0) { cat.x = s.c * 256; cat.y = (floorAt(s.c) + 8) * 256; } next(k, now); return true;
      case SYNC: {                                               // visits: wait for the other elf's script to get as far
        k.sync = s.a; const Cursor &o = guest ? (const Cursor &)*this : guest_().k;
        const bool gone = guest ? (!o.sc || o.sc[o.pc].op == END) : (!this->guest.on || !o.sc || o.sc[o.pc].op == END);
        if (first) setClip(e, idleClip(e), now, false);
        // (the host steps first: the guest goes on in the very frame the host does, not the one before)
        const bool hostStillThere = guest && o.sc && o.sc[o.pc].op == SYNC && o.sc[o.pc].a == s.a;
        if ((o.sync >= s.a && !hostStillThere) || gone || t > 20000) { next(k, now); return true; }
        return false; }
      case BUILD:                                                // visits: the toy they are building (world.h)
        if (s.a == 0) { extras.buildStart((e.x + (this->guest.on ? this->guest.e.x : e.x + 84 * 256)) / 2, now);
          if (cat.st == Cat::NAP || cat.st == Cat::GO_NAP) { cat.st = Cat::FOLLOW; cat.stT0 = now; cat.stLen = 90000; catWoken++; } }      // the cat gets up to watch
        else if (s.a == 5) { follow = false; camZ = NEAR; fixX = Extras::toySlotX(extras.toyLast) * 256; fixY = (Extras::TOY_Y - 46) * 256; cam.x = fixX; cam.y = fixY; cam.zoom = camZ; }   // a close look at it in its place
        else extras.buildStage(s.a, now);
        next(k, now); return true;
      default: return false;
    }
  }
  const Guest &guest_() const { return guest; }

  // the cat: naps by the fire most of the time, now and then follows him about, chases the ball when he plays,
  // curls up next to him when he reads, and sleeps on his bed at night
  void catStep(uint32_t now, uint32_t dt) {
    Cat &k = cat;
    if (k.xclip != 255) { if ((int32_t)(now - k.xUntil) < 0) return; k.xclip = 255; }      // a pack's animation playing: it holds still for it
    const uint32_t t = now - k.stT0; const Elf &e = elf;
    auto become = [&](Cat::St s, uint32_t len) { k.st = s; k.stT0 = now; k.stLen = len; };
    if (e.st == Elf::AWAY) {               // he is out visiting: it naps by the fire, and now and then goes and waits by the door for him
      if (k.st != Cat::NAP && k.st != Cat::GO_NAP && k.st != Cat::DOORGO && k.st != Cat::DOORSIT) { k.napX = 520 * 256; become(Cat::GO_NAP, 0); }
      switch (k.st) {
        case Cat::NAP: k.setClip(CLIP_CAT_SLEEP_E, now); if (t > k.stLen) become(Cat::DOORGO, 0); break;
        case Cat::GO_NAP: if (k.moveTo(k.napX, 48, dt, now)) { k.west = catRng.range(0, 1); become(Cat::NAP, (uint32_t)catRng.range(40000, 90000)); k.setClip(CLIP_CAT_SLEEP_E, now); } break;
        case Cat::DOORGO: if (k.moveTo(clampi((visDoor >> 8) + 40, 40, ROOM_W - 40) * 256, 48, dt, now)) { become(Cat::DOORSIT, (uint32_t)catRng.range(8000, 15000)); k.west = true; } break;
        case Cat::DOORSIT: k.setClip(CLIP_CAT_SIT_S, now); if (t > k.stLen) { k.napX = 520 * 256; become(Cat::GO_NAP, 0); } break;
        default: break;
      }
      return;
    }
    if (k.st == Cat::DOORGO || k.st == Cat::DOORSIT) become(Cat::FOLLOW, (uint32_t)catRng.range(20000, 40000));      // he is back
    if (flags[FL_INBED] && k.st != Cat::BED) { become(Cat::BED, 0); k.x = 1496 * 256; k.y = 252 * 256; k.west = true; k.setClip(CLIP_CAT_SLEEP_E, now); k.clipT0 = now - 4000; }
    else if (!flags[FL_INBED] && k.st == Cat::BED && (e.x < 1330 * 256 || t > 600000)) { become(Cat::JUMPDOWN, 700); k.y0 = k.y; k.setClip(CLIP_CAT_POUNCE_E, now, true); }
    else if (flags[FL_BALL] && k.st != Cat::PLAY && k.st != Cat::BED && k.st != Cat::JUMPDOWN) become(Cat::PLAY, 0);
    else if (!flags[FL_BALL] && k.st == Cat::PLAY) become(Cat::FOLLOW, (uint32_t)catRng.range(15000, 30000));
    else if (flags[FL_READ] && (k.st == Cat::NAP || k.st == Cat::FOLLOW || k.st == Cat::GO_NAP)) become(Cat::READER, 0);
    else if (!flags[FL_READ] && k.st == Cat::READER) { k.napX = k.x; become(Cat::NAP, (uint32_t)catRng.range(30000, 70000)); }
    const uint32_t ts = now - k.stT0;      // since the (possibly just changed) state began
    switch (k.st) {
      case Cat::NAP: k.setClip(CLIP_CAT_SLEEP_E, now);
        if (ts > k.stLen && !night()) become(Cat::FOLLOW, (uint32_t)catRng.range(25000, 60000));
        break;
      case Cat::FOLLOW: {
        int want = (e.x >> 8) + (guest.on ? -64 : e.face == F_EAST ? -64 : 64);      // (with a guest in: on the host's outer side, not between them)
        const bool walking = sc && (sc[pc].op == GO || sc[pc].op == RUN || sc[pc].op == PINGO || sc[pc].op == TOCAR || sc[pc].op == PUSH || sc[pc].op == CHASE);
        if (!walking && want > ROOM_POST_X0 - 34 && want < ROOM_POST_X1 + 34)          // where he stops it doesn't sit inside the timber post between
          want = (k.x >> 8) < (ROOM_POST_X0 + ROOM_POST_X1) / 2 ? ROOM_POST_X0 - 34 : ROOM_POST_X1 + 34;   // the rooms: it waits at the post, on its own side
        const int32_t tx = clampi(want, 40, ROOM_W - 40) * 256, d = tx > k.x ? tx - k.x : k.x - tx;
        if (e.st == Elf::SCRIPT && d > 10 * 256) k.moveTo(tx, d > 220 * 256 ? 130 : 48, dt, now);
        else { k.setClip(CLIP_CAT_STAND_E, now); k.west = e.x < k.x; }
        if ((ts > k.stLen || night()) && extras.wip < 0) { k.napX = 520 * 256; become(Cat::GO_NAP, 0); } break; }      // (not back to the fire while they build there)
      case Cat::GO_NAP: if (k.moveTo(k.napX, 48, dt, now)) { k.west = catRng.range(0, 1); become(Cat::NAP, (uint32_t)catRng.range(40000, 120000)); k.setClip(CLIP_CAT_SLEEP_E, now); } break;
      case Cat::PLAY: {
        if (k.clip == CLIP_CAT_POUNCE_E && now - k.pounceT0 < 800) { k.x += (k.west ? -50 : 50) * 256 * (int32_t)dt / 1000; break; }
        const int32_t bx = extras.bx, tx = clampi((bx >> 8) + (k.x < bx ? -30 : 30), BX + 220, BX + 540) * 256, d = tx > k.x ? tx - k.x : k.x - tx;
        const bool rolling = extras.bvx > 20 * 256 || extras.bvx < -20 * 256;
        if (d > 8 * 256) k.moveTo(tx, 130, dt, now);
        else if (rolling && now - k.pounceT0 > 2500) { k.west = bx < k.x; k.setClip(CLIP_CAT_POUNCE_E, now, true); k.pounceT0 = now; }      // pounces at it, but never moves the ball: his game plays as before
        else { k.setClip(CLIP_CAT_STAND_E, now); k.west = bx < k.x; }
        break; }
      case Cat::READER: {
        const int32_t tx = (e.x >> 8) + 62, ttx = clampi(tx, 40, ROOM_W - 40) * 256;
        if (k.moveTo(ttx, 48, dt, now)) { k.west = true; k.setClip(CLIP_CAT_SLEEP_E, now); } break; }
      case Cat::BED: k.setClip(CLIP_CAT_SLEEP_E, now); break;
      case Cat::JUMPDOWN: { const int32_t fy = (floorAt(k.x >> 8) + 8) * 256, D = 700; const int32_t u = ts > (uint32_t)D ? D : (int32_t)ts;
        k.x -= 60 * 256 * (int32_t)dt / 1000; k.y = k.y0 + (fy - k.y0) * u / D - (int32_t)(u * (D - u) / 4) * 256 / 2048;
        if (ts >= (uint32_t)D) { k.y = fy; become(Cat::FOLLOW, (uint32_t)catRng.range(20000, 40000)); } break; }
      default: break;                      // (waiting by the door: only while he is away, above)
    }
  }

  void step(uint32_t now) {
    const uint32_t dt = now - last > 200 ? 200 : now - last; last = now;
    Elf &e = elf; const uint32_t t = now - e.stT0;
    if (e.st == Elf::SCRIPT && hostOutAt && (int32_t)(now - hostOutAt) >= 0) {   // seeing his friend off: he follows him out
      hostOutAt = 0; sc = nullptr; front = -1; for (bool &f : flags) f = false; walkOut(elf, visDoor - SEEOFF_SIDE * 256, now);
    }
    if (e.st == Elf::SCRIPT && parkWanted && parkCutAt && sc && sc[pc].op != END && (int32_t)(now - parkCutAt) >= 0 && front < 0) {
      // asked to host: after PARK_CUT_MS his activity is cut short as soon as he is not up on the stool, a chair or the
      // sofa; he runs to the window from where he stands (keepY: not put on the floor line first)
      if (!lifted) { keepY = true; endScript(now); }
    }
    if (e.st == Elf::SCRIPT) {
      // wanted at the door: only between scripts or while walking, never from the sofa or the bed
      if (doorNext && (!sc || sc[pc].op == END || sc[pc].op == DOOR) && front < 0) {
        const bool fromScript = sc && sc[pc].op == DOOR; resumeSc = fromScript ? sc : nullptr; resumePc = pc + 1; doorList = fromScript ? (uint8_t)sc[pc].a : 0;
        if (!fromScript && night() && !saidGoodNight && !asleep) doorList = 2;          // the first visit after bedtime is the good-night one
        if (doorList == 2) saidGoodNight = true;
        doorNext = false; sc = nullptr; e.face = F_SOUTH; setClip(CLIP_WALK_S, now, false); e.doorX0 = e.x; e.doorY0 = e.y; e.doorX1 = clampi(e.x, 170 * 256, (ROOM_W - 170) * 256);
        follow = true; camZ = WIDE; camUp = 0; e.st = Elf::DOOR_COME; e.stT0 = now;
      } else {
        if (!sc || sc[pc].op == END) { if (sc) lastAct = act; if (!night()) saidGoodNight = false;
          if (!(guest.on && hosting)) { follow = true; camZ = WIDE; camUp = 0; }      // (together, the shot holds from one joint activity to the next)
          for (bool &f : flags) f = false;
          front = -1;
          for (Thing &h : things) h.on = false;
          for (Sign &g : signs) g.on = false;
          cat.xclip = 255;
          if (extras.wip >= 0 && extras.wipStage != 4) extras.buildEnd();    // a toy still on the floor (the visit was cut short): finished, to its place; else put away
          if (keepY) keepY = false; else e.y = floorAt(e.x >> 8) * 256;
          lifted = false;
          if (parkWanted) { parkWanted = false; parkCutAt = 0; parkStarted = true; sc = A_PARK; pc = 0; stepT0 = now; entered = false; scPack = -1; }     // a visit: to the window
          else if (!hostBoundary(now)) start(pick(), now); }
        for (int guard = 0; guard < 12 && sc[pc].op != END && runStep(*this, elf, false, now, dt); guard++) {}
      }
    } else if (e.st == Elf::DOOR_COME || e.st == Elf::DOOR_GO) {   // toward the porthole until his face fills it, or back again
      const bool come = e.st == Elf::DOOR_COME; const int32_t D = come ? DOOR_COME_MS : DOOR_GO_MS;
      int32_t u = t >= (uint32_t)D ? 1024 : (int32_t)t * 1024 / D; if (!come) u = 1024 - u;
      const int32_t k = u * u / 1024; const Frame &f = CLIPS[CLIP_STAND_S].f[0];
      const int32_t yEnd = WIDE_Y * 256 + f.ay * 184 * (DOOR_SCALE / 4) / 64;
      e.scale = 256 + (DOOR_SCALE - 256) * k / 1024; e.y = e.doorY0 + (yEnd - e.doorY0) / 16 * k / 64; e.x = e.doorX0 + (e.doorX1 - e.doorX0) / 16 * u / 64;
      if (t >= (uint32_t)D) { if (come) e.st = Elf::DOOR_AT;
        else { e.scale = 256; e.x = e.doorX1; e.y = floorAt(e.x >> 8) * 256; e.face = F_SOUTH; setClip(CLIP_IDLE_S, now, false); e.st = Elf::SCRIPT; lastDoorEnd = now ? now : 1;
               if (resumeSc) { sc = resumeSc; pc = resumePc; stepT0 = now; entered = false; resumeSc = nullptr; } else sc = nullptr; } }
    } else visitWalk(e, true, now, now - e.stT0);                // visits: out to the glass and down, away, up and back in (a walk may just have begun)
    guestStep(now, dt);
    for (Thing &h : things) if (h.on && h.mvD) { const uint32_t u = now - h.mvT0 > h.mvD ? h.mvD : now - h.mvT0;
      h.x = h.x0 + (int32_t)((int64_t)(h.x1 - h.x0) * u / h.mvD); h.y = h.y0 + (int32_t)((int64_t)(h.y1 - h.y0) * u / h.mvD); if (u >= h.mvD) h.mvD = 0; }
    lights.tvOn = flags[FL_TV]; extras.cooking = flags[FL_COOK]; extras.zzz = flags[FL_ZZZ]; extras.zx = 1436 * 256; extras.zy = 196 * 256;
    extras.counting = flags[FL_COUNT]; extras.countX = e.x; extras.countY = e.y - 150 * 256;
    catStep(now, dt);
    extras.bLo = BX + (guest.on ? 312 : 250); extras.bHi = BX + (guest.on ? 468 : 520);      // two playing ball: a smaller field (script.h J_BALL)
    lights.step(now, rng, flags[FL_NIGHT], dt); extras.step(now, rng);
    // the view
    int32_t tx, ty, tz = camZ;
    const bool visitView = holdDoor || e.st >= Elf::VISIT_COME || (guest.on && guest.e.st >= Elf::VISIT_COME);
    if (visitView) {                                              // visits: the door spot in the wide view; away, the tour
      if (e.st == Elf::AWAY && !guest.on && !holdDoor) tourAim(now, tx, ty, tz); else { tx = visDoor; ty = WIDE_Y * 256; tz = WIDE; tourStop = -1; } }
    else if (follow && guest.on) {                                // the two of them: between them; not too close while they are apart
      const int32_t dx = e.x > guest.e.x ? e.x - guest.e.x : guest.e.x - e.x;
      tx = (e.x + guest.e.x) / 2; ty = camUp ? (e.y + guest.e.y) / 2 - camUp * 256 : WIDE_Y * 256; if (dx > 120 * 256 && tz > MID) tz = MID; }
    else if (e.st != Elf::SCRIPT) { tx = e.x; ty = WIDE_Y * 256; tz = WIDE; }
    else if (follow) { const bool moving = sc && (sc[pc].op == GO || sc[pc].op == RUN); tx = e.x + (moving ? (e.face == F_EAST ? 26 : -26) * 256 : 0); ty = camUp ? e.y - camUp * 256 : WIDE_Y * 256; }
    else { tx = fixX; ty = fixY; }
    const int k = (int)dt * 4;
    cam.x += (tx - cam.x) * k / 1024; cam.y += (ty - cam.y) * k / 1024;
    { const int32_t dz = (tz - cam.zoom) * (k * 3 / 2 > 1024 ? 1024 : k * 3 / 2) / 1024;
      // in visits the zoom always arrives (at 20-30 fps the step rounds to 0 a few units short of it, and the door
      // swing is worked out for the exact wide view)
      cam.zoom += dz ? dz : visitView ? (tz > cam.zoom) - (tz < cam.zoom) : 0; }
    if (cam.zoom - tz < 3 && tz - cam.zoom < 3) cam.zoom = tz;      // settle exactly, so the picture is sharp
    if (cam.zoom < WIDE) cam.zoom = WIDE;
  }

  // the signs on the wall: the screen's 8 x 16 letters, one house pixel per letter pixel, on a board or edged in dark
  void drawSigns(uint16_t *buf, const Cam &c) const {
    for (const Sign &g : signs) if (g.on && g.len) {
      const int w = g.len * 8, x0 = g.x - w / 2, y0 = g.y; const uint16_t ink = lights.amb(rgb(0xf1, 0xed, 0xe3)), dark = lights.amb(rgb(0x2a, 0x16, 0x10));
      if (g.style == 0) { fillRoomRect(buf, c, x0 - 7, y0 - 5, x0 + w + 7, y0 + 21, lights.amb(rgb(0xe3, 0xb2, 0x1c)));          // brass edge
                          fillRoomRect(buf, c, x0 - 5, y0 - 3, x0 + w + 5, y0 + 19, lights.amb(rgb(0x5a, 0x1a, 0x14))); }       // red-brown board
      for (int pass = g.style == 1 ? 0 : 1; pass < 2; pass++)
        for (int i = 0; i < g.len; i++) { const char ch = g.txt[i]; if (ch < 32 || ch > 126) continue; const uint8_t *gl = FONT_SMALL[ch - 32];
          for (int yy = 0; yy < 16; yy++) for (int xx = 0; xx < 8; xx++) if (gl[yy] & (0x80 >> xx)) {
            const int px = x0 + i * 8 + xx, py = y0 + yy;
            if (pass == 0) fillRoomRect(buf, c, px - 1, py - 1, px + 2, py + 2, dark); else fillRoomRect(buf, c, px, py, px + 1, py + 1, ink); } }
    }
  }
  // with a guest (docs/VISITS.md section 5 item 7): both elves and the cat drawn farthest first. On the floor by where
  // their feet are (the host hiding: where he stands behind the furniture; his hiding mask right after him), then things
  // in front, the wall end between the rooms over those near it; then an elf on a visit walk (near the glass: nearest
  // of all, the nearer the bigger), the toys going in between by their own place on the floor
  template <class Things>
  void renderPair(uint16_t *buf, const Cam &c, uint32_t now, const Things &drawThings) {
    const Elf &g = guest.e; const bool hostOn = elf.st != Elf::AWAY, guestOn = g.st != Elf::AWAY;
    const auto glass = [](const Elf &q) { return q.st >= Elf::VISIT_COME; };
    const auto depth = [](const Elf &q) { return q.y + (q.scale - 256) * 192; };
    const auto nearPost = [](int32_t x) { return x > (ROOM_POST_X0 - 70) * 256 && x < (ROOM_POST_X1 + 70) * 256; };
    const auto drawHost = [&]() {
      const Clip &hc = CLIPS[elf.clip]; int32_t up = 0;
      if (flags[FL_HOP]) { const int ph = (int)((now / 4) % 128); up = (ph * (128 - ph)) * 30 / 4096 * 256; }
      drawSprite(buf, c, hc.f[frameOf(now)], elf.x, elf.y - up, elf.face == F_WEST, elf.scale, clipPal(hc));
      for (int i = front; i >= 0; i = FRONTS[i].more ? i + 1 : -1) { const Rect &r = FRONTS[i];
        if (r.mask) drawRoomT<true>(buf, c, sx(c, r.x0 * 256) - 1, sy(c, r.y0 * 256) - 1, sx(c, r.x1 * 256) + 1, sy(c, r.y1 * 256) + 1, *r.mask, r.x0, r.y0, r.x1, r.y1);
        else drawRoom(buf, c, sx(c, r.x0 * 256), sy(c, r.y0 * 256), sx(c, r.x1 * 256), sy(c, r.y1 * 256)); }
      if (front >= 0) extras.drawBuilt(buf, c); };
    const auto drawGuest = [&]() { const Clip &gc = CLIPS[g.clip]; drawSpriteT<false>(buf, c, gc.f[frameOf(g, now)], g.x, g.y, g.face == F_WEST, g.scale, guestShade ? guestShade : spal, guest.U); };
    const auto drawCat = [&]() { drawSprite(buf, c, cat.frame(now), cat.x, cat.y, cat.west, 256, cpal, catU); };
    struct It { int32_t d; uint8_t who; } fl[4]; int n = 0;       // who: 0 host, 1 guest, 2 cat, 3 the row of toys by the tree
    fl[n++] = { Extras::TOY_Y * 256, 3 };
    if (cat.st == Cat::BED || cat.st == Cat::JUMPDOWN) drawCat(); else fl[n++] = { cat.y, 2 };
    if (hostOn && !glass(elf)) fl[n++] = { front >= 0 ? floorAt(elf.x >> 8) * 256 : elf.y, 0 };
    if (guestOn && !glass(g)) fl[n++] = { g.y, 1 };
    for (int i = 1; i < n; i++) for (int j = i; j > 0 && (fl[j].d < fl[j - 1].d || (fl[j].d == fl[j - 1].d && fl[j - 1].who == 2)); j--) { const It t = fl[j]; fl[j] = fl[j - 1]; fl[j - 1] = t; }
    bool post = false;
    for (int i = 0; i < n; i++) {
      if (fl[i].who == 0) { drawHost(); post |= nearPost(elf.x); } else if (fl[i].who == 1) { drawGuest(); post |= nearPost(g.x); } else if (fl[i].who == 3) extras.drawBuilt(buf, c); else { drawCat(); post |= nearPost(cat.x); }
    }
    drawThings(1);
    if (post) drawRoom(buf, c, sx(c, ROOM_POST_X0 * 256), 0, sx(c, ROOM_POST_X1 * 256), S);
    It gl[2]; int m = 0;
    if (hostOn && glass(elf)) gl[m++] = { depth(elf), 0 };
    if (guestOn && glass(g)) gl[m++] = { depth(g), 1 };
    if (m == 2 && gl[1].d < gl[0].d) { const It t = gl[0]; gl[0] = gl[1]; gl[1] = t; }
    int32_t lo = INT32_MIN;
    for (int i = 0; i < m; i++) { extras.drawToys(buf, c, lo, gl[i].d, lights); lo = gl[i].d; if (gl[i].who == 0) drawHost(); else drawGuest(); }
    extras.drawToys(buf, c, lo, INT32_MAX, lights);
    extras.drawFront(buf, c, 2, INT32_MAX);                         // (that is: only the counting numbers and the z's)
  }
  // The door swing (sweep.h) has the room drawn moved sideways by shift screen pixels, in the screen columns 0 .. colEnd
  // only (the rest it draws itself). No clamping after the shift: the door spot (doorgeom.h VISIT_X_MAX) keeps those
  // columns inside the picture. Everything else: shift 0, colEnd S.
  void render(uint16_t *buf, uint32_t now, int shift = 0, int colEnd = S) {
    Cam c = cam; clampCam(c);
    if (shift) c.x += (int32_t)shift * 65536 / c.zoom;
    const auto drawThings = [&](int layer) { for (const Thing &h : things) if (h.on && h.layer == layer) { const Clip &tc = CLIPS[h.clip]; const Frame &tf = tc.f[h.frameOf(now)];
        if (layer == 2) drawSpriteT<true>(buf, c, tf, h.x, h.y, h.west, 256, clipPal(tc), thingU); else drawSpriteT<false>(buf, c, tf, h.x, h.y, h.west, 256, clipPal(tc), thingU); } };
    drawRoom(buf, c, 0, 0, colEnd, S);
    if (colEnd < S) for (int y = 0; y < S; y++) {                   // outside the round screen
      uint16_t *row = buf + y * S; const int a = C - hw[y], b = C + hw[y];
      for (int x = 0; x < colEnd && x < a; x++) row[x] = 0;
      for (int x = b; x < colEnd; x++) row[x] = 0;
    }
    drawThings(2); extras.drawBack(buf, c, lights, !guest.on); drawCalendar(buf, c, days, lights); drawSigns(buf, c); drawThings(0);
    if (guest.on) { renderPair(buf, c, now, drawThings); return; }
    const Clip &cl = CLIPS[elf.clip]; const Frame &f = cl.f[frameOf(now)];
    const bool door = elf.st != Elf::SCRIPT;
    int32_t up = 0;
    if (flags[FL_HOP]) { const int ph = (int)((now / 4) % 128); up = (ph * (128 - ph)) * 30 / 4096 * 256; }      // bouncing on the sofa
    if (door && cl.n == 1 && elf.st != Elf::DOOR_AT && ((now / 170) & 1)) up = elf.scale;
    const auto nearPost = [](int32_t x) { return x > (ROOM_POST_X0 - 70) * 256 && x < (ROOM_POST_X1 + 70) * 256; };
    const auto drawPost = [&]() { drawRoom(buf, c, sx(c, ROOM_POST_X0 * 256), 0, sx(c, ROOM_POST_X1 * 256), S); };
    const int32_t elfDepth = front >= 0 ? floorAt(elf.x >> 8) * 256 : elf.y;      // behind furniture his feet are moved for hiding; his place on the floor is what counts
    const bool catFirst = door || (cat.st != Cat::BED && cat.st != Cat::JUMPDOWN && cat.y < elfDepth);      // nearer things are drawn last; at the glass he is nearest
    // the toys go behind him as he grows on a visit walk (his feet barely move down the floor then; on the walk to the
    // porthole they do, and that sorts them)
    const int32_t toyY = elf.st >= Elf::VISIT_COME ? elf.y + (elf.scale - 256) * 192 : elf.y;
    const Frame &cf = cat.frame(now);
    if (catFirst) { drawSprite(buf, c, cf, cat.x, cat.y, cat.west, 256, cpal, catU); if (door && nearPost(cat.x)) drawPost(); }
    if (door) extras.drawFront(buf, c, 1, toyY);                       // walking to the glass: toys he is now in front of go behind him
#ifdef HAVE_PROP_SLEEPHEAD
    if (flags[FL_INBED]) drawSprite(buf, c, PROP_SLEEPHEAD, 1423 * 256, (241 + (int)((now / 1600) & 1)) * 256, false);      // asleep: just his head on the pillow, rising and falling a little
    else
#endif
    if (elf.st == Elf::AWAY) {}                                        // away: out visiting
    else if (holdDoor && !guest.on && held) drawSprite(buf, c, *held, elf.x, elf.y - up, elf.face == F_WEST, elf.scale, clipPal(cl), guest.U);      // (the recall's door: see guestGone)
    else drawSprite(buf, c, f, elf.x, elf.y - up, elf.face == F_WEST, elf.scale, clipPal(cl));
    for (int i = front; i >= 0; i = FRONTS[i].more ? i + 1 : -1) { const Rect &r = FRONTS[i];
      if (r.mask) drawRoomT<true>(buf, c, sx(c, r.x0 * 256) - 1, sy(c, r.y0 * 256) - 1, sx(c, r.x1 * 256) + 1, sy(c, r.y1 * 256) + 1, *r.mask, r.x0, r.y0, r.x1, r.y1);
      else drawRoom(buf, c, sx(c, r.x0 * 256), sy(c, r.y0 * 256), sx(c, r.x1 * 256), sy(c, r.y1 * 256)); }
    if (front >= 0) extras.drawBuilt(buf, c);                    // hiding behind the tree or the armchair: the toys are in front of that
    drawThings(1);
    if (!catFirst) drawSprite(buf, c, cf, cat.x, cat.y, cat.west, 256, cpal, catU);
    if (!door && (nearPost(elf.x) || nearPost(cat.x))) drawPost();          // the wall end between the rooms: they pass behind it
    extras.drawFront(buf, c, door ? 2 : 0, toyY);
  }
};
// Reads what packs add: their own clips (XCLIPS, with frames and colours) and activities (XACTS, with their scripts).
// Call once at start, after bindAssets(), with the same packs. Every script is checked first: a broken pack is left
// out (whatever it had added is taken back) and the door goes on without it; skipped says which and why.
static char skipped[96];
inline const char *loadExtrasOne(const pk::View &v, int k);
inline const char *loadExtras(const pk::View *packs, int n) {
  skipped[0] = 0;
  // first, how many frames the packs bring, for one table of the right size
  int need = 0;
  for (int k = 0; k < n && k < MAX_XPACKS; k++) if (const pk::Ent *ec = pk::findIn(packs[k], "XCLIPS", pk::CLIPS))
    for (uint32_t i = 0; i < ec->len / sizeof(pk::RClip); i++) need += ((const pk::RClip *)(packs[k].base + ec->off))[i].n;
  if (need) { XFRAMES = (Frame *)xalloc(need * sizeof(Frame)); if (!XFRAMES) return "no memory for the packs' pictures"; capXFrames = need; }
  for (int k = 0; k < n && k < MAX_XPACKS; k++) {
    const int c0 = nClips, f0 = nXFrames, a0 = nXActs, p0 = nXPal, x0 = nXFaces;
    if (const char *e = loadExtrasOne(packs[k], k)) {
      nClips = c0; nXFrames = f0; nXActs = a0; nXFaces = x0; while (nXPal > p0) free(xpal[--nXPal]);     // take back what it added
      memset(xdates[k], 0, 4);
      if (!skipped[0]) snprintf(skipped, sizeof skipped, "%s", e);
    }
  }
  if (thingMax) { thingBuf = (uint8_t *)xalloc(2 * thingMax); if (!thingBuf) return "no memory for the packs' pictures"; thingU.buf = thingBuf; }
  return nullptr;
}
inline const char *loadExtrasOne(const pk::View &v, int k) {
  static char why[64];
  const auto bad = [&](const char *what, const pk::View &v) { char nm[17]; memcpy(nm, v.head()->name, 16); nm[16] = 0; snprintf(why, sizeof why, "%.40s: %s", what, nm); return why; };
  {
    const pk::Ent *ents = v.ents(); const int ne = v.head()->n;
    const pk::Ent *ec = pk::findIn(v, "XCLIPS", pk::CLIPS), *ep = pk::findIn(v, "XPAL", pk::BYTES), *ea = pk::findIn(v, "XACTS", pk::ACTS);
    xview[k] = v;
    if (const pk::Ent *ed = pk::findIn(v, "XDATES", pk::BYTES)) { if (ed->len != 4) return bad("bad dates", v); memcpy(xdates[k], v.base + ed->off, 4); }
    if (const pk::Ent *ef = pk::findIn(v, "XFACES", pk::FACES)) {
      for (uint32_t i = 0; i < ef->len / sizeof(pk::RFace); i++) {
        const pk::RFace &r = ((const pk::RFace *)(v.base + ef->off))[i];
        if (nXFaces >= MAX_XFACES) return bad("too many faces", v);
        if (r.data >= ne || r.pal >= ne || ents[r.data].kind != pk::BYTES || ents[r.pal].len < 256) return bad("bad face", v);
        XFACES[nXFaces] = FacePic{ v.base + ents[r.data].off, r.zlen, (const uint16_t *)(v.base + ents[r.pal].off), r.tag && r.tag < ne ? v.base + ents[r.tag].off : nullptr, (uint16_t)(ents[r.pal].len / 2) };
        if (XFACES[nXFaces].tag && ents[r.tag].len < XFACES[nXFaces].npal) return bad("bad face tags", v);
        xfacePack[nXFaces++] = (uint8_t)k;
      }
    }
    if (!ec && !ea) return nullptr;                              // nothing else (or pack 0)
    const int pal = ep ? 2 + nXPal : -1;
    if (ep) { if (ep->esz != 2 || ep->len / 2 > 256) return bad("bad colours", v); XPal *x = (XPal *)xalloc(sizeof(XPal), true); if (!x) return bad("no memory", v);
              x->src = (const uint16_t *)(v.base + ep->off); x->n = (uint16_t)(ep->len / 2); xpal[nXPal++] = x; }
    xclipBase[k] = (uint8_t)nClips; const int nPackClips = ec ? (int)(ec->len / sizeof(pk::RClip)) : 0;
    for (int i = 0; i < nPackClips; i++) {
      const pk::RClip &r = ((const pk::RClip *)(v.base + ec->off))[i];
      if (r.frames >= ne || ents[r.frames].kind != pk::FRAMES || ents[r.frames].len != r.n * sizeof(pk::RFrame) || !r.n || !r.fps) return bad("bad clip", v);
      if (nClips >= MAX_CLIPS || nXFrames + r.n > capXFrames) return bad("too many clips", v);
      if (r.pal == 2 && pal < 0) return bad("clip without colours", v);
      const pk::RFrame *fr = (const pk::RFrame *)(v.base + ents[r.frames].off);
      for (int j = 0; j < r.n; j++) {
        if (fr[j].data >= ne || (uint32_t)fr[j].w * fr[j].h > (uint32_t)S * S / 2 || fr[j].ox + fr[j].tw > fr[j].w || fr[j].oy + fr[j].th > fr[j].h) return bad("bad frame", v);
        if (!fr[j].zlen && ents[fr[j].data].len < (uint32_t)fr[j].w * fr[j].h) return bad("frame too short", v);
        XFRAMES[nXFrames + j] = Frame{ fr[j].w, fr[j].h, fr[j].ax, fr[j].ay, v.base + ents[fr[j].data].off, fr[j].zlen, fr[j].dict, fr[j].ox, fr[j].oy, fr[j].tw, fr[j].th };
        if (fr[j].w * fr[j].h > thingMax) thingMax = fr[j].w * fr[j].h;
      }
      CLIPS[nClips++] = Clip{ &XFRAMES[nXFrames], r.n, r.fps, (uint8_t)(r.loop < r.n ? r.loop : 0), (uint8_t)(r.pal == 2 ? pal : r.pal == 1 ? 1 : 0) };
      nXFrames += r.n;
    }
    const int nActs = ea ? (int)(ea->len / sizeof(pk::RAct)) : 0;
    for (int i = 0; i < nActs; i++) {
      const pk::RAct &r = ((const pk::RAct *)(v.base + ea->off))[i];
      if (nXActs >= MAX_XACTS || ACT_COUNT + nXActs >= 255) return bad("too many activities", v);
      if (r.script >= ne || ents[r.script].kind != pk::SCRIPT) return bad("activity without a script", v);
      const Step *sc = (const Step *)(v.base + ents[r.script].off); const int ns = (int)(ents[r.script].len / sizeof(Step));
      bool ended = false;
      for (int j = 0; j < ns && !ended; j++) {                    // check every step before trusting it
        const Step &st = sc[j];
        const auto clipOk = [&](int c, bool thing) { return c >= 128 ? c - 128 < nPackClips : !thing && c >= 0 && c < CLIP_COUNT_ && CLIPS[c].n; };   // (a later clip this house lacks: no)
        const auto catClipOk = [&](int c) { if (c < 128 || c - 128 >= nPackClips) return false; const Clip &cl = CLIPS[xclipBase[k] + c - 128];
          if (cl.pal != 1) return false;
          for (int f = 0; f < cl.n; f++) if (cl.f[f].w * cl.f[f].h > CAT_MAXF) return false;
          return true; };
        switch (st.op) {
          case END: ended = true; break;
          case CLIP: case ONCE: if (!clipOk(st.a, false)) return bad("script: bad clip", v); break;
          case THING: if ((st.a & 15) >= NTHINGS || ((st.a >> 4) & 7) > 2 || !clipOk(st.b, true)) return bad("script: bad thing", v); break;
          case THINGCLIP: if ((st.a & 15) >= NTHINGS || !clipOk(st.b, true)) return bad("script: bad thing", v); break;
          case MOVE: if (st.a < 0 || st.a >= NTHINGS) return bad("script: bad thing", v); break;
          case GONE: if (st.a < -1 || st.a >= NTHINGS) return bad("script: bad thing", v); break;
          case SET: if (st.a < 0 || st.a >= FL_N) return bad("script: bad flag", v); break;
          case FRONT: if (st.a < -1 || st.a >= (int)(sizeof FRONTS / sizeof FRONTS[0])) return bad("script: bad front", v); break;
          case DOOR: if (st.a < 0 || st.a > 2) return bad("script: bad door list", v); break;
          case FACE: if (st.a < 0 || st.a > 3) return bad("script: bad direction", v); break;
          case SHOT: case CUT: case PAN: case PINSHOT: if (st.a < 64 || st.a > 1024) return bad("script: bad zoom", v); break;
          case SLEEP: return bad("script: SLEEP is the bedtime's", v);
          case SYNC: case BUILD: case TOYGO: return bad("script: a step for visits only", v);
          case SIGN: { if ((st.a & 15) > 1 || ((st.a >> 4) & 15) > 1 || st.d < 0 || st.d >= ne || ents[st.d].kind != pk::BYTES || ents[st.d].len == 0 || ents[st.d].len > 40) return bad("script: bad sign", v);
            const char *t = (const char *)(v.base + ents[st.d].off); for (uint32_t q = 0; q < ents[st.d].len; q++) if (t[q] < 32 || t[q] > 126) return bad("script: sign letters", v); break; }
          case UNSIGN: if (st.a < -1 || st.a > 1) return bad("script: bad sign", v); break;
          case CATDO: if (!catClipOk(st.a) || st.c < -1 || st.c >= ROOM_W) return bad("script: bad cat step", v); break;
          default: if (st.op >= OP_N) return bad("script: unknown step", v);
        }
      }
      if (!ended) return bad("script without END", v);
      XAct &x = XACTS[nXActs++]; x = XAct{ sc, (uint8_t)k, r.weight, r.replaces, r.m0, r.d0, r.m1, r.d1, r.h0, r.h1, r.flags, -1, {} };
      memcpy(x.name, r.name, sizeof x.name); x.name[sizeof x.name - 1] = 0;
      if (x.replaces != 255 && x.replaces >= ACT_COUNT) return bad("replaces an unknown activity", v);
    }
  }
  return nullptr;
}
}  // namespace house
