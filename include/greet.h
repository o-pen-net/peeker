// Hello and goodbye (README, "Friends nearby"). When another elf door comes near (radio.h agrees on it for the pair),
// both elves come to their portholes and wave; when it goes away again, they wave goodbye. With three or more, the
// waves ripple along the group: the lowest id first, then each next one 1.5 s later.
//  - not twice for the same door within 10 minutes (doors put down, picked up, put down again)
//  - no goodbye after a short pass (near for less than 20 s): he only says goodbye to a friend who stayed
//  - a goodbye that comes before its hello was shown cancels the hello instead
// Pure: the house does the visit (House::doorSoon), the PC tests drive this with made-up times.
#pragma once
#include <stdint.h>
#include <string.h>

namespace greet {
enum Kind : uint8_t { NONE = 0, HELLO = 3, BYE = 4 };          // the porthole lists (House::doorList)
const uint32_t RIPPLE_MS = 1500, AGAIN_MS = 600000, STAY_MS = 20000, WAIT_MS = 60000;
const uint32_t FOLLOW_MS = 1000;       // the door that answers knows they are near about a second before the one that decides
const int N = 8;

struct Greeter {
  struct F { uint8_t id[6]; uint32_t helloT, nearT; bool used, greeted, near; };
  F f[N] = {};
  uint8_t want = NONE; uint32_t at = 0;                        // a greeting to hand to the house at `at`
  uint32_t hellos = 0, byes = 0, skipped = 0;

  F *slot(const uint8_t id[6], uint32_t now) {
    F *freeF = nullptr, *oldest = nullptr;
    for (F &x : f) {
      if (x.used && !memcmp(x.id, id, 6)) return &x;
      if (!x.used && !freeF) freeF = &x;
      if (x.used && !x.near && (!oldest || (int32_t)(oldest->helloT - x.helloT) > 0)) oldest = &x;
    }
    F *x = freeF ? freeF : oldest; if (!x) return nullptr;
    memset(x, 0, sizeof *x); memcpy(x->id, id, 6); x->used = true; (void)now; return x;
  }
  // a door became near. rank: my place in our group by id (0 waves first); leads: I decided for this pair
  void nearNow(const uint8_t id[6], int rank, bool leads, uint32_t now) {
    F *x = slot(id, now); if (!x) return;
    x->near = true; x->nearT = now | 1;
    if (x->greeted && now - x->helloT < AGAIN_MS) { skipped++; return; }
    x->greeted = true; x->helloT = now | 1;
    want = HELLO; at = now + (uint32_t)(rank < 0 ? 0 : rank > 7 ? 7 : rank) * RIPPLE_MS + (leads ? 0 : FOLLOW_MS);
  }
  // a door that was near is not any more (far, gone, or switched off)
  void farNow(const uint8_t id[6], uint32_t now) {
    F *x = nullptr; for (F &y : f) if (y.used && !memcmp(y.id, id, 6)) x = &y;
    if (!x || !x->near) return;
    x->near = false;
    if (want == HELLO) { want = NONE; skipped++; return; }      // gone before he could say hello: say nothing
    if (now - x->nearT < STAY_MS) return;                        // a short pass
    want = BYE; at = now;
  }
  // the greeting due now, if any (then it is the house's: it waits up to WAIT_MS for a good moment)
  uint8_t due(uint32_t now) {
    if (!want || (int32_t)(now - at) < 0) return NONE;
    const uint8_t w = want; want = NONE; if (w == HELLO) hellos++; else byes++; return w;
  }
};
}  // namespace greet
