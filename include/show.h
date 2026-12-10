// What the porthole shows: the elf's house, and now and then his face pressed to the glass when he comes to the
// door and looks out (a few different faces in a row); and, for a visit, the front door opening (the porthole is its
// window: sweep.h). Shared by the board (src/main.cpp) and the PC simulator.
#pragma once
#include "sweep.h"
#include "look.h"                          // a visiting elf's colours (outfitTable)

struct Show {
  house::House hs;
  enum View : uint8_t { HOUSE, FACE, DOOR } view = HOUSE;
  uint32_t t0 = 0, nextDoor = 0, gapS = 240, faceMs = 0; bool stay = false; uint8_t face = 0, shown = 0, want = 4;      // gapS: seconds of house between looks out
  const uint8_t *list = nullptr;           // a fixed run of faces (hide and seek, good night, hello, goodbye) instead of random ones
  const uint16_t *listMs = nullptr;        // how long each of them shows (null: 2.4 s each)

  void begin(uint32_t seed, uint32_t now) { hs.begin(seed, now); nextDoor = now + gapS * 1000; clk = now; }
  // Time never goes backwards in here. An order can carry a clock reading a few ms newer than the one the next step()
  // was given (main.cpp reads the clock again for the visit engine); every "now - since" below would then wrap round
  // to 49 days and end a wait, a walk or a whole trip at once. So each order and each step takes the later of its
  // own time and the latest one seen.
  uint32_t clk = 0;
  uint32_t tick(uint32_t now) { if ((int32_t)(now - clk) < 0) return clk; clk = now; return now; }
  void peek() { if (trip == T_NONE) hs.doorNext = true; }                           // he comes to the door as soon as he can

  // ---------------------------------------------------------------- visits: his side (docs/VISITS.md sections 3 and 7)
  // The visit engine decides; main.cpp passes its orders on (trip...) and takes the events (event()). His trip:
  //   T_PARK      tripPark: at his next script boundary he runs to the round window and waits there (EV_PARKED then:
  //               the boundary). Refused while his script is at a porthole step (it would lose its turn): try again
  //   T_OUT       tripGo: to the glass, growing to his size at it, then down out of view (once he has stood at the
  //               window a moment; until then the go waits)
  //   T_DOOR_OUT  out of view: EV_COMMIT (with the moment the door will be shut); the front door opens and shuts
  //   T_AWAY      the empty house: the camera tours it, the cat waits for him
  //   T_HOME      tripHome: the camera goes back to the door spot; the door opens at the moment given
  //   T_DOOR_IN   the door opens and shuts; at the shut EV_HOME
  //   T_IN        he comes up from below the glass and walks in, glad to be home
  // tripAbort before the commit: he walks back in. Also once the door is going out, but then only for "no record was
  // written, no OUT was sent": in its first 300 ms he comes straight back up, later as soon as it shuts. true: he will
  // be back in the room; false: he is committed (bring him home with tripHome). tripHome: true if he is (or will be)
  // coming home. tripBoot: the door started with him away. While on a trip no porthole visits; greetings wait, or are
  // let go while he is out of the house. If the boundary never comes (2 minutes) or the wait at the window runs out (a
  // minute), the trip ends by itself (trip T_NONE again). tripHome with less than 1.5 s of notice: the view cuts to
  // the door spot at once (it could not glide there in time).
  //
  // Hosting his friend (the host's door; docs/VISITS.md sections 3 and 7, "Host door H"):
  //   H_OK      hostOk(outfit): the guest's colours and frames are made ready (false: no memory, or he is not free);
  //             at the end of his activity he sets off for the round window: EV_READY (H_READY). His activity is cut
  //             short for it: 12 s after the ask at the latest (house::PARK_CUT_MS), and at once where it would take
  //             him to the porthole, behind furniture or up onto the stool, a chair or the sofa
  //   H_OUT     hostArrive(door moment), in H_READY only: he walks out to the glass so as to be out of view then
  //   H_DOOR    the door opens and shuts (no one outside); at the shut EV_SHUT: answer hostUp(with the guest or not)
  //   H_IN      he comes up and walks in; the guest comes up 0.4 s after him in his own colours (EV_GUEST_UP) and
  //             walks in to his right
  //   H_HOST    together (house.h joint scripts). hostSeeOff: at the end of what they are doing both walk out to the
  //             glass, the guest first; the guest out of view: EV_RELEASED (at: when the door will have shut)
  //   H_SEEOFF  ... H_DOOR2 the door; H_BACK he comes back up alone and walks in, and goes on with his day
  //   H_RECALL  hostRecall: the guest walks out now, alone, from where he is; EV_RELEASED; H_DOOR3 the door; he waves
  // hostDrop: the guest is gone at once (a restart is coming). hostAbort: the visit is off before the guest came in.
  // If no boundary comes (2 minutes in H_OK) or no hostArrive comes while he waits at the window (a minute, H_READY),
  // the visit is off by itself: the guest's memory is given back, trip T_NONE again (a later hostArrive is refused).
  enum Trip : uint8_t { T_NONE, T_PARK, T_OUT, T_DOOR_OUT, T_AWAY, T_HOME, T_DOOR_IN, T_IN,
                        H_OK, H_READY, H_OUT, H_DOOR, H_SHUT, H_IN, H_HOST, H_SEEOFF, H_DOOR2, H_BACK, H_RECALL, H_DOOR3 };
  enum EvKind : uint8_t { EV_NONE, EV_PARKED, EV_COMMIT, EV_HOME, EV_READY, EV_SHUT, EV_GUEST_UP, EV_RELEASED };
  struct Ev { uint8_t kind; uint32_t at; };
  static const uint32_t PARK_WAIT_MS = 120000, WINDOW_BEAT_MS = 1000, TOUR_HOLD_MS = 2500;
  Trip trip = T_NONE; uint32_t tripT0 = 0, doorT0 = 0, doorAt = 0; bool homeNext = false, backAtShut = false, goPending = false;
  uint16_t doorCuts = 0;                   // door starts that had to move the camera there first (tests: should stay 0)
  uint32_t hostWalkAt = 0, guestUpAt = 0; bool hostWalking = false, hostAlone = false;
  Ev evq[4] = {}; uint8_t evN = 0;
  bool event(Ev &e) { if (!evN) return false; e = evq[0]; for (int i = 1; i < evN; i++) evq[i - 1] = evq[i]; evN--; return true; }
  bool outOfHouse() const { return trip >= T_DOOR_OUT && trip <= T_DOOR_IN; }
  bool tripPark(uint32_t now) {
    now = tick(now);
    if (trip != T_NONE || hs.asleep || hs.night() || hs.flags[house::FL_INBED]) return false;
    if (view != HOUSE || hs.elf.st != house::Elf::SCRIPT) return false;                                 // at the porthole, or on his way there or back: later
    if (hs.sc && hs.sc[hs.pc].op == house::DOOR) return false;                                          // his script's own porthole turn first
    trip = T_PARK; tripT0 = now; hs.parkWanted = true; hs.parkStarted = false; hs.doorNext = false; stay = false;
    homeNext = backAtShut = goPending = false; return true;
  }
  bool tripGo(uint32_t now) {
    (void)now; if (trip != T_PARK || view != HOUSE || !hs.parked()) return false;
    goPending = true; return true;                                                   // tripStep starts the walk once he is at the window
  }
  bool tripAbort(uint32_t now) {
    now = tick(now);
    switch (trip) {
      case T_NONE: case T_IN: return true;
      case T_PARK: hs.parkWanted = false; if (hs.parked()) hs.endScript(now); goPending = false; trip = T_NONE; nextDoor = now + gapS * 1000; return true;
      case T_OUT: hs.visitBack(now); trip = T_IN; return true;
      case T_DOOR_OUT: homeNext = false;
        if (now - doorT0 < (uint32_t)house::HANDLE_MS) { view = HOUSE; hs.holdDoor = false; hs.visitUp(now, false); trip = T_IN; } else backAtShut = true;
        return true;
      default: return false;
    }
  }
  bool tripHome(uint32_t now, uint32_t at) {
    now = tick(now);
    if (trip == T_DOOR_OUT) { if (!backAtShut) { homeNext = true; doorAt = at; } return true; }      // once this door has shut
    if (trip == T_HOME || trip == T_DOOR_IN || trip == T_IN) return true;
    if (trip != T_AWAY) return false;
    trip = T_HOME; tripT0 = now; doorAt = at;
    hs.tourUntil = (at - TOUR_HOLD_MS) | 1;                                          // the tour ends, then a moment at the door spot
    if ((int32_t)(at - now) < 1500) { hs.cam.x = hs.visDoor; hs.cam.y = house::WIDE_Y * 256; hs.cam.zoom = house::WIDE; hs.tourStop = -1; }   // short notice: cut there
    return true;
  }
  void tripBoot(uint32_t now) { now = tick(now); view = HOUSE; hs.holdDoor = false; list = nullptr; listMs = nullptr; stay = false; hs.awayBoot(now); trip = T_AWAY; tripT0 = now; }
  bool hosting() const { return trip >= H_OK; }
  bool hostOk(uint32_t now, uint8_t outfit, uint32_t seed = 0) {      // seed: for what they do together (the visit's number; 0: from the time)
    now = tick(now);
    if (trip != T_NONE || hs.asleep || hs.night() || hs.flags[house::FL_INBED] || hs.front >= 0) return false;
    if (view != HOUSE || hs.elf.st != house::Elf::SCRIPT) return false;                                 // at the porthole, or on his way there or back: later
    if (hs.sc && hs.sc[hs.pc].op == house::DOOR) return false;                                          // his script's own porthole turn first
    uint16_t colours[256]; house::outfitTable(outfit, colours);
    if (!hs.guestPrepare(colours, seed ? seed : (now * 2654435761u) ^ (outfit * 40503u + 1))) return false;
    trip = H_OK; tripT0 = now; hs.parkWanted = true; hs.parkStarted = false; hs.parkCutAt = (now + house::PARK_CUT_MS) | 1;
    hs.doorNext = false; stay = false; homeNext = backAtShut = goPending = hostWalking = hostAlone = false; guestUpAt = 0; return true;
  }
  bool hostArrive(uint32_t now, uint32_t doorAt) {
    now = tick(now);
    if (trip == H_OUT || trip == H_DOOR) return true;
    if (trip != H_READY) return false;                                               // (the friend sets off only after READY)
    hostWalkAt = doorAt - (uint32_t)(house::VISIT_COME_MS + house::VISIT_DOWN_MS);
    if ((int32_t)(hostWalkAt - now) < 0) hostWalkAt = now;
    trip = H_OUT; tripT0 = now; hostWalking = false; return true;
  }
  bool hostUp(uint32_t now, bool withGuest) {
    now = tick(now);
    if (trip != H_SHUT) return false;
    if (withGuest && hs.guestReady()) { hs.visitUp(now, false, -house::ARRIVE_SIDE * 256); guestUpAt = (now + house::GUEST_LAG_MS) | 1; trip = H_IN; }
    else { hs.guestRelease(); hs.visitUp(now, false); trip = H_BACK; }
    tripT0 = now; return true;
  }
  bool hostSeeOff(uint32_t now) {
    (void)now; if (trip != H_IN && trip != H_HOST) return trip == H_SEEOFF;
    hs.seeOffWanted = true; return true;
  }
  bool hostRecall(uint32_t now) {
    now = tick(now);
    if (trip == H_SEEOFF) { hs.seeOffNow(now); return true; }                        // in the beat before they walk: he goes now
    if (trip == H_RECALL) return true;
    if (trip != H_IN && trip != H_HOST) return false;
    if (guestUpAt) { guestUpAt = 0; hs.guestRelease(); emit(EV_RELEASED, now); trip = H_BACK; return true; }   // he had not come up yet: he never does
    hs.recall(now); trip = H_RECALL; tripT0 = now; return true;
  }
  void hostDrop(uint32_t now) {
    now = tick(now);
    if (!hosting()) return;
    if (trip <= H_SHUT) { hostAbort(now); return; }
    if (trip == H_DOOR3) { doorShut(now); return; }                                   // the guest has gone already: his door ends here (his memory with it)
    const bool wasRecall = trip == H_RECALL;
    hs.guestRelease(); guestUpAt = 0;
    if (trip == H_IN || trip == H_HOST) { if (hs.elf.st == house::Elf::SCRIPT) hs.endScript(now); trip = hs.elf.st == house::Elf::SCRIPT ? T_NONE : H_BACK; }   // (what they were doing ends)
    else if (wasRecall) { hs.watchNext = false; if (hs.elf.st == house::Elf::SCRIPT) hs.endScript(now); trip = hs.elf.st == house::Elf::SCRIPT ? T_NONE : H_BACK; }
    else if (trip == H_SEEOFF && hs.elf.st == house::Elf::SCRIPT) trip = T_NONE;    // he had not set off yet: he stays in
    if (trip == T_NONE) nextDoor = now + gapS * 1000;
  }
  bool hostAbort(uint32_t now) {
    now = tick(now);
    switch (trip) {
      case H_OK: case H_READY: hs.parkWanted = false; hs.parkCutAt = 0; if (hs.parked()) hs.endScript(now); hs.guestRelease(); trip = T_NONE; nextDoor = now + gapS * 1000; return true;
      case H_OUT: hs.guestRelease(); hs.parkWanted = false; hs.parkCutAt = 0;
        if (!hostWalking) { if (hs.parked()) hs.endScript(now); trip = T_NONE; nextDoor = now + gapS * 1000; }
        else { hs.visitBack(now); trip = H_BACK; }
        return true;
      case H_DOOR: hs.guestRelease(); hostAlone = true; return true;          // he comes back up alone when it shuts
      case H_SHUT: return hostUp(now, false);
      default: return false;
    }
  }
  void emit(uint8_t k, uint32_t at) { if (evN < 4) evq[evN++] = { k, at }; }
  void doorStart(uint32_t now) {
    view = DOOR; doorT0 = now; hs.tourT0 = 0; hs.tourUntil = 0; hs.holdDoor = true;
    // the room seen through the open door is the door spot in the wide view (what doorgeom.h was worked out for)
    house::Cam &c = hs.cam; const int32_t dx = c.x - hs.visDoor, dy = c.y - house::WIDE_Y * 256;
    if (c.zoom != house::WIDE || dx > 512 || dx < -512 || dy > 512 || dy < -512) { c.x = hs.visDoor; c.y = house::WIDE_Y * 256; c.zoom = house::WIDE; doorCuts++; }
  }
  void doorShut(uint32_t now) {
    view = HOUSE; hs.holdDoor = false;
    if (trip == T_DOOR_OUT) {
      if (backAtShut) { backAtShut = false; homeNext = false; hs.visitUp(now, false); trip = T_IN; }       // no record was written: straight back
      else if (homeNext) { homeNext = false; trip = T_HOME; tripT0 = now; if ((int32_t)(doorAt - (now + 1000)) < 0) doorAt = now + 1000; }
      else { trip = T_AWAY; hs.tourT0 = (now + TOUR_HOLD_MS) | 1; hs.tourUntil = 0; }                    // a moment on the empty spot, then the tour
    } else if (trip == T_DOOR_IN) { emit(EV_HOME, now); hs.visitUp(now, true); trip = T_IN; }
    else if (trip == H_DOOR) {
      if (hostAlone) { hostAlone = false; hs.visitUp(now, false); trip = H_BACK; }       // the visit is off: he comes back alone
      else { emit(EV_SHUT, now); trip = H_SHUT; }
    } else if (trip == H_DOOR2) { hs.visitUp(now, false); trip = H_BACK; }                // seen off: he comes back in alone
    else if (trip == H_DOOR3) { hs.guestRelease(); hs.wantAct = house::ACT_WAVE; hs.endScript(now); trip = T_NONE; nextDoor = now + gapS * 1000; }   // he waves after him
    tripT0 = now;
  }
  void tripStep(uint32_t now) {
    switch (trip) {
      case T_PARK:
        if (hs.parkStarted) { hs.parkStarted = false; emit(EV_PARKED, now); }
        if (goPending && hs.atWindow() && now - hs.stepT0 >= WINDOW_BEAT_MS) { goPending = false; hs.visitOut(now); trip = T_OUT; tripT0 = now; }
        else if ((!hs.parkWanted && !hs.parked()) || (hs.parkWanted && now - tripT0 > PARK_WAIT_MS)) {   // the wait ran out, or no boundary came
          hs.parkWanted = false; goPending = false; trip = T_NONE; nextDoor = now + gapS * 1000; }
        break;
      case T_OUT: if (hs.away()) { emit(EV_COMMIT, now + house::DOOR_SEQ_MS); doorStart(now); trip = T_DOOR_OUT; } break;
      case T_HOME: if ((int32_t)(now - doorAt) >= 0) { doorStart(now); trip = T_DOOR_IN; } break;
      case T_IN: if (hs.elf.st == house::Elf::SCRIPT) { trip = T_NONE; homeNext = backAtShut = goPending = false; nextDoor = now + gapS * 1000; } break;
      // hosting
      case H_OK:                                  // READY once he sets off for the window (his walk out comes 8 s or more later)
        if (hs.parkStarted) { hs.parkStarted = false; emit(EV_READY, now); trip = H_READY; tripT0 = now; }
        else if (now - tripT0 > PARK_WAIT_MS) hostAbort(now);                           // no boundary came
        break;
      case H_READY: if (hs.elf.st == house::Elf::SCRIPT && !hs.parked()) hostAbort(now); break;   // his wait at the window ran out
      case H_OUT:
        if (!hostWalking && (int32_t)(now - hostWalkAt) >= 0) { hostWalking = true; hs.parkWanted = false; hs.parkCutAt = 0; hs.visitOut(now); }
        if (hostWalking && hs.away()) { doorStart(now); trip = H_DOOR; }
        break;
      case H_SHUT: if (now - tripT0 > 1000) hostUp(now, false); break;                  // no answer: he comes back alone
      case H_IN:
        if (guestUpAt && (int32_t)(now - guestUpAt) >= 0) { guestUpAt = 0; hs.guestUp(now); emit(EV_GUEST_UP, now); }
        if (!guestUpAt && hs.hosting) trip = H_HOST;
        break;
      case H_HOST: if (hs.seeOffStarted) { hs.seeOffStarted = false; trip = H_SEEOFF; tripT0 = now; } break;
      case H_SEEOFF:
        if (hs.guest.on && hs.guest.e.st == house::Elf::AWAY) { emit(EV_RELEASED, now + house::HOST_LAG_MS + house::DOOR_SEQ_MS); hs.guestRelease(); }
        if (!hs.guest.on && hs.away()) { doorStart(now); trip = H_DOOR2; }
        else if (!hs.guest.on && hs.elf.st == house::Elf::SCRIPT && !hs.hostOutAt) { trip = T_NONE; nextDoor = now + gapS * 1000; }   // (no guest, he never set off)
        break;
      case H_BACK: if (hs.elf.st == house::Elf::SCRIPT) { trip = T_NONE; nextDoor = now + gapS * 1000; } break;
      case H_RECALL:
        if (hs.guest.on && hs.guest.e.st == house::Elf::AWAY) { emit(EV_RELEASED, now + house::DOOR_SEQ_MS); hs.guestGone(now); doorStart(now); trip = H_DOOR3; }   // (his memory: until this door has shut)
        break;
      default: break;
    }
  }
  // the door's angle t ms into its sequence: the latch, open (smoothly), held open, closed again, the thud
  static float doorDeg(uint32_t t) {
    using namespace house;
    const auto smooth = [](float u) { return u * u * (3 - 2 * u); };
    if (t < (uint32_t)HANDLE_MS) return 0;
    t -= HANDLE_MS; if (t < (uint32_t)OPEN_MS) return doorgeom::REST_DEG * smooth((float)t / OPEN_MS);
    t -= OPEN_MS; if (t < (uint32_t)HOLD_MS) return (float)doorgeom::REST_DEG;
    t -= HOLD_MS; if (t < (uint32_t)CLOSE_MS) return doorgeom::REST_DEG * smooth(1 - (float)t / CLOSE_MS);
    return 0;
  }
  void away(uint32_t now) { stay = false; if (view == FACE) { shown = want; t0 = now - faceMs; } }
  void newFace(uint32_t now) {
    t0 = now;
    if (list) { face = list[shown]; faceMs = listMs ? listMs[shown] : 2400; return; }
    // the same 14 faces as before (peek and main groups, which come first); the sleepy ones are only for good night
    // pack faces whose season is on join them (with none, the random numbers are drawn exactly as before)
    uint8_t open[house::MAX_XFACES]; int no = 0; for (int i = 0; i < house::nXFaces; i++) if (hs.packOpen(house::xfacePack[i])) open[no++] = (uint8_t)(FACE_N + i);
    const int base = FACE_PEEK_N + FACE_MAIN_N, n = base + no;
    uint8_t f = face; if (n > 1) while (f == face) { const int r = hs.rng.range(0, n - 1); f = r < base ? (uint8_t)(FACE_PEEK_START + r) : open[r - base]; } face = f; faceMs = (uint32_t)hs.rng.range(1500, 3200);
  }

  // Hello and goodbye (greet.h): a friend's door came near (3) or went (4). The view cuts straight to his face at the
  // glass, as if he ran to the window, and the house waits behind it; so both doors wave within a moment of the radio
  // agreeing. Not while he sleeps, is in bed or hides (false: the caller tries again a little later).
  bool greet(uint8_t kind, uint32_t now) {
    now = tick(now);
    if (trip != T_NONE) return outOfHouse();      // out of the house: nothing to show (let go); waiting, going or coming in: later
#if FACE_GREET_PICS >= 2
    // he waves (the two pictures in turn), then laughs; or waves, then leans on the glass
    static const uint8_t HELLO[] = { FACE_PEEK_A, FACE_WAVE_A, FACE_WAVE_B, FACE_WAVE_A, FACE_WAVE_B, FACE_WAVE_A, FACE_WAVE_B, FACE_LAUGH };
    static const uint16_t HELLO_MS[] = { 900, 380, 380, 380, 380, 380, 380, 1800 };
    static const uint8_t BYE[] = { FACE_WAVE_A, FACE_WAVE_B, FACE_WAVE_A, FACE_WAVE_B, FACE_WAVE_A, FACE_WAVE_B, FACE_CHEEK };
    static const uint16_t BYE_MS[] = { 450, 450, 450, 450, 450, 450, 2200 };
    static_assert(sizeof HELLO_MS / 2 == sizeof HELLO && sizeof BYE_MS / 2 == sizeof BYE, "one time per face");
    if (!FACES[FACE_WAVE_A].z || !FACES[FACE_WAVE_B].z) return true;          // a house from before the wave pictures: nothing to show
    if (hs.asleep || hs.night() || hs.flags[house::FL_INBED] || hs.flags[house::FL_COUNT] || hs.front >= 0) return false;
    if (view == FACE && list && listMs) return true;                          // already greeting someone
    const bool hello = kind == 3; list = hello ? HELLO : BYE; listMs = hello ? HELLO_MS : BYE_MS; want = hello ? sizeof HELLO : sizeof BYE;
    view = FACE; shown = 0; newFace(now); return true;
#else
    (void)kind; (void)now; return true;
#endif
  }

  void step(uint32_t now) {
    now = tick(now);
    if (view == DOOR) { hs.step(now); if (now - doorT0 >= (uint32_t)house::DOOR_SEQ_MS) doorShut(now); return; }
    if (view == HOUSE) {
      if ((int32_t)(now - nextDoor) >= 0) { nextDoor = now + gapS * 1000; if (!hs.asleep && trip == T_NONE) hs.doorNext = true; }
      hs.step(now);
      if (trip != T_NONE) tripStep(now);
      if (hs.atDoor()) {
        if (FACE_N == 0) { hs.leaveDoor(now); return; }
        static const uint8_t SEEK[] = { FACE_PEEK_B, FACE_SEARCH, FACE_WOW_A, FACE_NOSE_B, FACE_LAUGH };      // looking for you ... found you!
        static const uint8_t SLEEPY[] = { FACE_YAWN_A, FACE_YAWN_B };                                         // good night
        view = FACE; shown = 0; listMs = nullptr;
        if (hs.doorList == 1) { list = SEEK; want = sizeof SEEK; } else if (hs.doorList == 2) { list = SLEEPY; want = sizeof SLEEPY; }
        else { list = nullptr; want = (uint8_t)hs.rng.range(3, 5); }
        newFace(now);
        if (!list && FACE_PEEK_N > 0) face = (uint8_t)(FACE_PEEK_START + hs.rng.range(0, FACE_PEEK_N - 1));        // he first peeks over the edge
      }
      return;
    }
    if (now - t0 >= faceMs) {
      shown++;
      if (shown >= want && !stay) { view = HOUSE; list = nullptr; listMs = nullptr; hs.doorList = 0; hs.leaveDoor(now); nextDoor = now + gapS * 1000 + (uint32_t)hs.rng.range(0, (int)(gapS * 500)); hs.step(now); }
      else { if (list && shown >= want) shown = 0; newFace(now); }
    }
  }
  void render(uint16_t *buf, uint32_t now) {
    if ((int32_t)(now - clk) < 0) now = clk;
    if (view == HOUSE) { hs.render(buf, now); return; }
    if (view == DOOR) {
      const uint32_t t = now - doorT0; const float deg = doorDeg(t);
      if (deg > 0) { sweep::render(buf, hs, deg, now); return; }
      hs.render(buf, now);
      // the latch clicking as the handle turns, and the thud as the door shuts: the picture jolts one pixel
      if ((t >= 120 && t < 220) || t >= (uint32_t)(house::DOOR_SEQ_MS - house::THUD_MS)) memmove(buf + house::S, buf, (size_t)(house::S - 1) * house::S * 2);
      return;
    }
    const FacePic &f = face < FACE_N ? FACES[face] : house::XFACES[face - FACE_N];
    if (house::decOf != &f) { house::inflateTo(f.z, f.zlen, house::dec, 160 * 160); house::decOf = &f; house::elfU.have = nullptr; }
    // a small sway, so the picture is never quite still; a quick push toward the glass when a face first appears
    const uint32_t t = now - t0; const int ph = (int)((now / 24) % 160), ox = (ph < 80 ? ph : 159 - ph) / 20 - 2, oy = (int)((now / 700) & 1) + (t < 160 ? 4 - (int)t / 40 : 0);
    const int S = house::S, C = house::C;     // face pictures are 160 x 160; a bigger screen samples them (S = 160: one to one)
    for (int y = 0; y < S; y++) {
      uint16_t *row = buf + y * S; const int h = house::hw[y], sy = house::clampi(y * 160 / S + oy, 0, 159); const uint8_t *src = house::dec + sy * 160;
      if (h < C) { memset(row, 0, (C - h) * 2); memset(row + C + h, 0, (C - h) * 2); }
      for (int x = C - h; x < C + h; x++) row[x] = f.pal[src[house::clampi(x * 160 / S + ox, 0, 159)]];
    }
  }
};
