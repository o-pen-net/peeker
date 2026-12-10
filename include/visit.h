// Visits between elf doors: who goes where, and when (docs/VISITS.md section 7). One elf walks out of his own door
// and comes up in a friend's house; later he is seen off and comes home. Each door runs one Engine. It reads what the
// other doors say in their hellos (radio.h: the VISIT section), says its own part the same way, and gives the house
// its orders through a Port (show.h does the walking, the doors and the guest). Pure: no Arduino, no heap; time comes
// in as a parameter, so the PC tests run several doors in one program (tests/visit_test.cpp).
//
// The section, 14 bytes: the other door's id (6), the visit's number (1; 1-255, from the guest's counter), the phase
// (1), who (1; b0 the elf, b1 the cat: only 1 for now), a moment in the sender's clock (4; 0 none), n (1; the stay in
// 10 s units, or how long he has been in). Phases and their numbers are for good: only ever add.
//   the guest's door says   ASK   may he come?            OUT   he has left (at: when my door will have shut)
//                           BACK  he must come home       HOME  he is home (kept 10 s)     DROP  it is off (kept 3 s)
//   the host's door says    OK    yes                     READY I am at the window         IN    he is here
//                           SEEOFF he has left again (at: when my door will have shut; kept until HOME or 20 s)
//                           NO    no, or no longer (kept 3 s; never a reason)
//
// An elf must never be lost or seen on two doors. The rules (S1 to S5, docs/VISITS.md section 7):
//  S1 the guest's door stops drawing him when he is out of view, and writes its record before OUT is ever sent
//  S2 the host draws a guest only for a visit it said OK to in this run, after hearing OUT by radio, while the guest's
//     door still says OUT at the moment he would come up, and never after it has said NO or SEEOFF for that visit
//  S3 the guest's door shows him again only after SEEOFF or NO by radio, the host's goodbye, or RECALL_WAIT after it
//     first said BACK (a host seen to have restarted is told BACK: its NO then brings him home)
//  S4 the host lets him go within 3.5 s of hearing BACK, HOME, DROP, the section gone, or a goodbye; and 25 s after
//     the last radio frame from the guest's door at the latest
//  S5 every state ends on a timer, and MAX_AWAY bounds the guest's door whatever the host says
// RECALL_WAIT (32 s) is longer than the host's 25 s of silence plus its 3.5 s release, counted from the first BACK:
// so by the time the guest's door opens for him again, the host has let him go, heard or not.
#pragma once
#include <stdint.h>
#include <string.h>
#include "radio.h"

namespace visit {
enum Phase : uint8_t { P_NONE = 0, P_ASK = 1, P_OUT = 2, P_BACK = 3, P_HOME = 4, P_DROP = 5,
                       P_OK = 16, P_READY = 17, P_IN = 18, P_SEEOFF = 19, P_NO = 20 };
inline bool finalPhase(uint8_t p) { return p == P_HOME || p == P_DROP || p == P_SEEOFF || p == P_NO; }
inline bool livePhase(uint8_t p) { return p == P_ASK || p == P_OUT || p == P_BACK || p == P_OK || p == P_READY || p == P_IN; }

const uint32_t TRAVEL = 1500,          // between the two doors: the host's door opens this long after the guest's has shut
               HOST_WALK = 3200,       // the host's walk to the glass and down (show.h: VISIT_COME + VISIT_DOWN)
               ASK_WAIT = 6000,        // G: no answer to ASK
               OK_SILENT = 8000,       // before he sets off: the other door silent
               PARK_MAX = 20000,       // H: from OK to READY
               READY_WAIT = 25000,     // G: from OK to READY
               OUT_WAIT = 30000,       // H: from READY to OUT
               WALK_MAX = 30000,       // G: from READY to the commit (the walk is 3.2 s after a second at the window)
               G_SILENT = 20000,       // G away: the host silent
               HOST_SILENT = 25000,    // H: the guest's door silent (more than radio.h's lostMs)
               ABSENT_MS = 2000,       // H: the guest's door no longer names the visit
               RELEASE_MAX = 3500,     // H: from the order to the guest out of view
               BUILD_MAX = 500,        // a hello is at most this old when sent
               RECALL_WAIT = 32000,    // G: from the first BACK to his door opening anyway
               IN_WAIT = 40000,        // G away: no IN after the commit
               BOOT_WAIT = 20000,      // G restarted with him away: no word from the host
               FINAL_KEEP = 10000, NO_KEEP = 3000,
               SEEOFF_KEEP = 20000,    // H: SEEOFF stays until HOME is heard, or this long (his way home takes 15.4 s)
               MAX_AWAY_EXTRA = 300000,// G away: at most the stay and this
               LEAVE_MAX = 45000,      // H: an orderly see-off that has not started walking (then: now)
               NEAR_MS = 60000, GROUP_MS = 10000,      // asking: the pair near this long, the group unchanged this long
               COOL_MS = 900000;       // the same pair again: not within 15 minutes
const int ABSENT = 2;                  // G away: this many hellos in a row that do not name the visit
static_assert(RECALL_WAIT >= HOST_SILENT + RELEASE_MAX + BUILD_MAX + 2000, "the host has let him go before his own door opens again");
static_assert(HOST_SILENT > 20000, "longer than the radio link's own 'lost' (radio.h Tune::lostMs)");
static_assert(READY_WAIT > PARK_MAX && WALK_MAX < OUT_WAIT + 5000, "the guest waits longer than the host may take");

struct Sec { uint8_t other[6]; uint8_t vid, phase, who; uint32_t at; uint8_t n; };
inline void put(const Sec &s, uint8_t *b) { memcpy(b, s.other, 6); b[6] = s.vid; b[7] = s.phase; b[8] = s.who; radio::put32(b + 9, s.at); b[13] = s.n; }
inline Sec get(const uint8_t *b) { Sec s; memcpy(s.other, b, 6); s.vid = b[6]; s.phase = b[7]; s.who = b[8]; s.at = radio::get32(b + 9); s.n = b[13]; return s; }

// what the guest's door keeps in flash while he is away: read at start, so a restart finds him away (S1)
struct Record { uint8_t ver = 1, host[6] = {}, vid = 0, who = 1, stay = 0; };

// the house's side. Orders return whether they were taken (show.h); events come back through Engine::event
enum Ev : uint8_t { EV_NONE, EV_PARKED, EV_COMMIT, EV_HOME, EV_READY, EV_SHUT, EV_GUEST_UP, EV_RELEASED };   // as Show::EvKind
struct Port {
  virtual bool busy() = 0;                                   // a trip or a hosting is under way in the house
  virtual bool tripPark(uint32_t now) = 0;
  virtual bool tripGo(uint32_t now) = 0;
  virtual bool tripAbort(uint32_t now) = 0;
  virtual bool tripHome(uint32_t now, uint32_t at) = 0;
  virtual bool hostOk(uint32_t now, uint8_t outfit, uint32_t seed) = 0;
  virtual bool hostArrive(uint32_t now, uint32_t at) = 0;
  virtual bool hostUp(uint32_t now, bool withGuest) = 0;
  virtual bool hostSeeOff(uint32_t now) = 0;
  virtual bool hostRecall(uint32_t now) = 0;
  virtual void hostDrop(uint32_t now) = 0;
  virtual bool hostAbort(uint32_t now) = 0;
  virtual uint8_t nextVid() = 0;                             // the next visit number (1-255), kept across restarts
  virtual bool saveRecord(const Record &r) = 0;              // false: it could not be written (then he does not go)
  virtual void clearRecord() = 0;
  virtual bool memOk() = 0;                                  // room to host (the small door's heap guard)
  virtual bool memLow() = 0;                                 // while hosting: memory is running out
  virtual int minute() = 0;                                  // minute of the day, -1: the time is not known
  virtual int bedMin() = 0;                                  // his bedtime, minute of the day
};

struct Engine {
  enum St : uint8_t { IDLE, G_PARK, G_ASK, G_WAIT, G_WALK, G_AWAY, G_RECALL, G_RETURN, H_OKED, H_READY, H_ARRIVE, H_HOST, H_LEAVE };
  St st = IDLE; bool on = true;
  uint8_t other[6] = {}; char otherName[radio::NAME + 1] = ""; uint8_t otherOutfit = 0;
  uint8_t vid = 0, stay = 0;                                 // stay: 10 s units
  Sec mine = {}; bool mineOn = false; uint32_t mineUntil = 0;   // my section; a final one stays until mineUntil (0: while the state lasts)
  uint32_t t0 = 0, heardT = 0, okT = 0, commitT = 0, backT = 0, homeAt = 0, hostT = 0, noNameT = 0, leaveT = 0;
  uint32_t gotRef = 0; uint8_t missN = 0; uint16_t bootRef = 0; bool bootKnown = false;
  bool parked = false, went = false, booted = false, sawHost = false, gotIn = false, homeAsked = false;
  bool readyEv = false, shutEv = false, upEv = false, upAsked = false, urgent = false, bye = false, changed = false;
  uint32_t askAt = 0, coolUntil = 0; uint8_t coolId[6] = {}; bool askDue = false, force = false, endWanted = false; uint8_t forceId[6] = {}; uint32_t forceT = 0;      // askAt: when to ask next (0 with askDue: now)
  struct Dead { uint8_t id[6], vid; } dead[8] = {}; uint8_t deadN = 0;
  uint32_t nearSince[radio::MAX_PEERS] = {}; uint8_t nearId[radio::MAX_PEERS][6] = {};
  radio::Rng rng;
  uint16_t nAsked = 0, nWent = 0, nHosted = 0, nFailed = 0, nRefused = 0;      // for /info and the tests
  uint8_t lastWhy = 0;                                       // why the last ask or visit ended early (W_...), for /info and the tests
  enum Why : uint8_t { W_NONE, W_NO, W_BUSY, W_TIMEOUT, W_SILENT, W_FAR, W_OFF, W_HOUSE, W_RECORD, W_CROSSED, W_GONE, W_BOOT, W_BYE, W_MEM, W_BED, W_LONG };

  // (at the door's start only: an engine begun again in the middle of a visit knows nothing of it)
  void begin(const uint8_t id[6], uint32_t seed, uint32_t now) {
    const bool keepOn = on; *this = Engine{}; on = keepOn; (void)id; rng.s = seed | 1; askDue = false, askAt = (now + first()) | 1;
  }
  // the door started with his record in flash: he is away at host's house, visit vid
  void beginAway(const Record &rec, uint32_t now) {
    memcpy(other, rec.host, 6); vid = rec.vid; stay = rec.stay ? rec.stay : 12; st = G_AWAY; t0 = commitT = heardT = now; booted = true;
    sawHost = gotIn = false; missN = 0; gotRef = 0; bootKnown = false;
    setMine(P_OUT, 0, stay);                                 // at 0: after a restart the moment is not known
  }
  bool idle() const { return st == IDLE; }
  bool guest() const { return st >= G_PARK && st <= G_RETURN; }
  bool away() const { return st >= G_AWAY && st <= G_RETURN; }     // his elf is out of this house
  bool hosting() const { return st >= H_OKED; }
  bool guestIn() const { return st == H_HOST || st == H_LEAVE; }
  // /cmd visit=<id>: ask that door as soon as the rules allow (no waiting for the timer); visit=end: see the guest off
  void forceAsk(const uint8_t id[6], uint32_t now) { memcpy(forceId, id, 6); force = true; forceT = now; }
  void endNow() { endWanted = true; }
  // a radio goodbye (BYE) from a door: the link's event, passed on by the caller
  void radioBye(const uint8_t id[6]) { if (st != IDLE && !memcmp(id, other, 6)) bye = true; }
  // the radio is about to go quiet (a restart, an update, friends switched off): a guest in this house is gone at once
  // (S3: only then may a goodbye be sent). His own elf away stays away: the record brings him home after the restart
  void hardRelease(uint32_t now, Port &p) {
    if (!hosting()) return;
    p.hostDrop(now); addDead(other, vid); mineOn = false; st = IDLE; endWanted = false; lastWhy = W_OFF;
  }

  // an event from the house (Show::event)
  void event(uint8_t kind, uint32_t at, uint32_t now, Port &p) {
    switch (kind) {
      case EV_PARKED: if (st == G_PARK) parked = true; break;
      case EV_COMMIT:                                        // he is out of view: the record, then OUT (S1)
        if (st != G_WALK) break;
        { Record rec; memcpy(rec.host, other, 6); rec.vid = vid; rec.stay = stay;
          if (!p.saveRecord(rec)) { failG(now, p, W_RECORD); break; } }
        setMine(P_OUT, at ? at : 1, stay); st = G_AWAY; t0 = commitT = now; gotIn = false; sawHost = true; booted = false; missN = 0; nWent++;
        break;
      case EV_HOME:                                          // his door has shut behind him: he is home
        if (st != G_RETURN && st != G_AWAY && st != G_RECALL) break;
        p.clearRecord(); setFinal(now, P_HOME, 0, FINAL_KEEP); st = IDLE; rested(now);
        break;
      case EV_READY: if (st == H_OKED) readyEv = true; break;
      case EV_SHUT: if (st == H_ARRIVE) shutEv = true; break;
      case EV_GUEST_UP: if (st == H_HOST && upAsked) upEv = true; break;
      case EV_RELEASED:                                      // the guest is out of this house: SEEOFF, with when my door will have shut
        if (st != H_HOST && st != H_LEAVE) break;
        addDead(other, vid); setFinal(now, P_SEEOFF, at ? at : 1, SEEOFF_KEEP); st = IDLE; endWanted = false; rested(now);
        break;
      default: break;
    }
  }

  // every loop pass. True: my section changed its phase (send the next hello at once: radio_esp.h rebuild())
  bool step(uint32_t now, radio::Radio &r, Port &p) {
    trackNear(now, r);
    const int row = st == IDLE ? -1 : r.find(other);
    const radio::Peer *q = row >= 0 && r.p[row].shown >= radio::S_NEW && r.p[row].shown != radio::S_GONE ? &r.p[row] : nullptr;
    const bool air = q && (q->via & radio::AIR);
    if (air && radio::after(q->lastAir, heardT)) heardT = q->lastAir;
    const uint32_t silent = radio::age(now, heardT);
    Sec th = {}; const bool thOn = air && q->visOn; if (thOn) th = get(q->vis);
    const bool thMe = thOn && !memcmp(th.other, r.me.id, 6), thV = thMe && th.vid == vid;
    const bool thElse = thOn && !thMe && livePhase(th.phase);   // it is in a visit with another door
    if (air && q->got != gotRef) { const uint32_t d = q->got - gotRef; gotRef = q->got; missN = thV ? 0 : (uint8_t)(missN + (d > 9 ? 9 : d) > 9 ? 9 : missN + (d > 9 ? 9 : d)); }
    if (thV || !air) noNameT = 0; else if (!noNameT) noNameT = now | 1;      // (heard, and not naming the visit; silence has its own, longer limit)
    // the host's boot number, as of its last hello that named this visit as its host. A host that restarts and says OK
    // again to an ASK still on air is a host again (and not "restarted, so he is free to come home": it would take him
    // in while his own door showed him). A restarted host that does not name the visit has no guest
    if (air && q->bootOk && thV && (th.phase == P_OK || th.phase == P_READY || th.phase == P_IN)) { bootRef = q->boot; bootKnown = true; }
    const bool rebooted = air && q->bootOk && bootKnown && q->boot != bootRef;
    // a deadline that has passed is cleared or latched (0 or "due"): left alone it would read as still to come again
    // 24.9 days later, when the 32-bit clock has gone half way round
    if (askAt && !radio::after(askAt, now)) { askAt = 0; askDue = true; }
    if (coolUntil && !radio::after(coolUntil, now)) coolUntil = 0;
    const bool near = q && q->agreed;
    const int toBed = bedIn(p);

    switch (st) {
      case IDLE:
        if (mineOn && mineUntil && !radio::after(mineUntil, now)) mineOn = false;
        if (mineOn && mine.phase == P_SEEOFF) {                 // he is home: no need to say it any longer
          const int k = r.find(mine.other);
          if (k >= 0 && (r.p[k].via & radio::AIR) && r.p[k].visOn) { const Sec s = get(r.p[k].vis); if (!memcmp(s.other, r.me.id, 6) && s.vid == mine.vid && s.phase == P_HOME) mineOn = false; }
        }
        hostIdle(now, r, p);
        if (st == IDLE) guestIdle(now, r, p);
        break;

      // ------------------------------------------------------------ the guest's door
      case G_PARK:                                             // he is finishing what he does, then runs to the window
        if (askOf(r, nullptr) >= 0) { p.tripAbort(now); st = IDLE; lastWhy = W_CROSSED; askDue = false, askAt = (now + first()) | 1; hostIdle(now, r, p); break; }   // asked meanwhile: host instead
        if (!p.busy()) { st = IDLE; backoff(now, W_HOUSE); break; }
        if (!on || !q || !near || !(q->caps & radio::C_VISIT) || anyVisit(r, nullptr)) { p.tripAbort(now); st = IDLE; backoff(now, !on ? W_OFF : W_FAR); break; }
        if (parked) { vid = p.nextVid(); setMine(P_ASK, 0, stay); st = G_ASK; t0 = heardT = now; gotRef = q->got; missN = 0; bootKnown = false; nAsked++; }
        break;
      case G_ASK:
        if (!p.busy()) { failG(now, p, W_HOUSE, false); break; }
        if (thMe && th.phase == P_ASK) {                       // we asked each other: the lower id's ask stands
          if (memcmp(r.me.id, other, 6) > 0) { p.tripAbort(now); mineOn = false; changed = true; st = IDLE; lastWhy = W_CROSSED; askDue = false, askAt = (now + first()) | 1; hostIdle(now, r, p); }
          else if (now - t0 >= ASK_WAIT + NO_KEEP) failG(now, p, W_TIMEOUT);
          break;
        }
        // (READY: its OK went by between two hellos)
        if (thV && (th.phase == P_OK || th.phase == P_READY)) { st = G_WAIT; okT = now; if (th.n && th.n < stay) { stay = th.n; mine.n = stay; } missN = 0; }
        else if (thV && th.phase == P_NO) failG(now, p, W_NO);
        else if (thElse) failG(now, p, W_BUSY);
        else if (!on) failG(now, p, W_OFF);
        else if (!near) failG(now, p, W_FAR);
        else if (now - t0 >= ASK_WAIT) failG(now, p, W_TIMEOUT);
        break;
      case G_WAIT:
        if (!p.busy()) { failG(now, p, W_HOUSE, false); break; }
        if (thV && th.phase == P_READY) { st = G_WALK; t0 = now; went = p.tripGo(now); }
        else if (thV && th.phase == P_NO) failG(now, p, W_NO);
        else if (thElse) failG(now, p, W_BUSY);
        else if (missN >= ABSENT || rebooted) failG(now, p, W_GONE);
        else if (bye) failG(now, p, W_BYE);
        else if (!on) failG(now, p, W_OFF);
        else if (silent >= OK_SILENT) failG(now, p, W_SILENT);
        else if (!near) failG(now, p, W_FAR);
        else if (now - okT >= READY_WAIT) failG(now, p, W_TIMEOUT);
        break;
      case G_WALK:                                             // to the glass and down; the commit comes as an event
        if (!went) went = p.tripGo(now);
        if (!p.busy()) { failG(now, p, W_HOUSE, false); break; }
        if ((thV && th.phase == P_NO) || thElse || missN >= ABSENT || rebooted || bye || !on || silent >= OK_SILENT || now - t0 >= WALK_MAX) {
          const uint8_t why = thV && th.phase == P_NO ? W_NO : thElse ? W_BUSY : bye ? W_BYE : !on ? W_OFF : silent >= OK_SILENT ? W_SILENT : now - t0 >= WALK_MAX ? W_TIMEOUT : W_GONE;
          if (p.tripAbort(now)) failG(now, p, why, false);    // (not taken: he is out already; the commit event is on its way)
        }
        break;
      case G_AWAY:
        if (thV && (th.phase == P_IN || th.phase == P_OK || th.phase == P_READY)) { sawHost = true; if (th.phase == P_IN) gotIn = true; }
        if (thV && th.phase == P_SEEOFF) comeHome(now, q->visAt ? q->visAt + TRAVEL : now + 500, W_NONE);
        else if (thV && th.phase == P_NO) comeHome(now, now + 500, W_NO);
        else if (bye) comeHome(now, now + 500, W_BYE);
        else {
          // (a host that has restarted and does not name the visit: BACK, and its NO brings him home within a hello or
          // two. Not at once on the boot number alone: its new run may have said OK to an ASK that was still on air)
          const uint8_t why = rebooted ? W_BOOT : silent >= G_SILENT ? W_SILENT : missN >= ABSENT ? W_GONE : (!gotIn && now - commitT >= IN_WAIT) ? W_TIMEOUT :
                              now - commitT >= (uint32_t)stay * 10000 + MAX_AWAY_EXTRA ? W_LONG : (toBed >= 0 && toBed <= 5) ? W_BED : !on ? W_OFF :
                              (booted && !sawHost && now - t0 >= BOOT_WAIT) ? W_BOOT : W_NONE;
          if (why) { st = G_RECALL; backT = now; lastWhy = why; setMine(P_BACK, 0, stay); }
        }
        break;
      case G_RECALL:                                           // BACK is on air; his door opens at the latest RECALL_WAIT from now (S3)
        if (thV && th.phase == P_SEEOFF) comeHome(now, q->visAt ? q->visAt + TRAVEL : now + 500, lastWhy);
        else if ((thV && th.phase == P_NO) || bye) comeHome(now, now + 500, lastWhy);
        else if (now - backT >= RECALL_WAIT) comeHome(now, now, lastWhy);
        break;
      case G_RETURN:                                           // his door opens at homeAt; EV_HOME ends it
        if (!homeAsked) homeAsked = p.tripHome(now, homeAt);
        if (now - t0 >= 60000 && !p.busy()) { p.clearRecord(); setFinal(now, P_HOME, 0, FINAL_KEEP); st = IDLE; rested(now); }   // (the house has him already)
        break;

      // ------------------------------------------------------------ the host's door
      case H_OKED:                                             // OK is on air; the host finishes what he does and goes to the window
        if (readyEv) { readyEv = false; st = H_READY; t0 = now; setMine(P_READY, 0, stay); break; }
        if (!p.busy()) { failH(now, p, W_HOUSE, false); break; }
        if (thV && (th.phase == P_DROP || th.phase == P_HOME || th.phase == P_BACK)) failH(now, p, W_NO);
        else if (thOn && !thMe) failH(now, p, W_BUSY);
        else if (missN >= ABSENT) failH(now, p, W_GONE);
        else if (!on) failH(now, p, W_OFF);
        else if (silent >= OK_SILENT) failH(now, p, W_SILENT);
        else if (!near) failH(now, p, W_FAR);
        else if (now - t0 >= PARK_MAX) failH(now, p, W_TIMEOUT);
        break;
      case H_READY:                                            // waiting for OUT: then my door opens TRAVEL after the guest's has shut
        if (!p.busy()) { failH(now, p, W_HOUSE, false); break; }
        if (thV && th.phase == P_OUT) {
          uint32_t d0 = q->visAt ? q->visAt + TRAVEL : now + HOST_WALK; if (radio::after(now + HOST_WALK, d0)) d0 = now + HOST_WALK;
          if (p.hostArrive(now, d0)) { st = H_ARRIVE; t0 = now; shutEv = false; } else failH(now, p, W_HOUSE);
        }
        else if (thV && (th.phase == P_DROP || th.phase == P_HOME || th.phase == P_BACK)) failH(now, p, W_NO);
        else if (thOn && !thMe) failH(now, p, W_BUSY);
        else if (missN >= ABSENT) failH(now, p, W_GONE);
        else if (!on) failH(now, p, W_OFF);
        else if (silent >= HOST_SILENT) failH(now, p, W_SILENT);
        else if (now - t0 >= OUT_WAIT) failH(now, p, W_TIMEOUT);
        break;
      case H_ARRIVE:                                           // the host walks out, his door opens and shuts; then both come up
        if (shutEv) {                                          // S2: only if the guest's door still says OUT now
          shutEv = false;
          if (thV && th.phase == P_OUT && silent < HOST_SILENT && on && p.hostUp(now, true)) { st = H_HOST; hostT = now; upAsked = true; upEv = false; urgent = false; noNameT = 0; leaveT = 0; }
          else { p.hostUp(now, false); endH(now, W_GONE); }
          break;
        }
        if ((thV && th.phase != P_OUT && th.phase != P_ASK) || (thOn && !thMe) || missN >= ABSENT || silent >= HOST_SILENT || !p.busy() || now - t0 >= 60000)
          failH(now, p, thOn && !thMe ? W_BUSY : silent >= HOST_SILENT ? W_SILENT : W_GONE);
        break;
      case H_HOST: {                                           // he is here (IN once he has come up)
        if (upEv) { upEv = false; upAsked = false; hostT = now; nHosted++; setMine(P_IN, 0, 0); }
        if (!upAsked && mineOn && mine.phase == P_IN) mine.n = (uint8_t)((now - hostT) / 10000 > 255 ? 255 : (now - hostT) / 10000);
        if (!p.busy()) { endH(now, W_HOUSE); break; }          // (the house let him go by itself)
        // urgent (S4): he walks out now, alone
        const uint8_t u = (thV && (th.phase == P_BACK || th.phase == P_HOME || th.phase == P_DROP)) ? W_NO : (noNameT && radio::age(now, noNameT) >= ABSENT_MS) ? W_GONE :
                          bye ? W_BYE : silent >= HOST_SILENT ? W_SILENT : p.memLow() ? W_MEM : W_NONE;      // (age: noNameT can be 1 ms after now)
        if (u) { if (p.hostRecall(now)) { st = H_LEAVE; leaveT = now; urgent = true; lastWhy = u; } break; }
        // orderly: at the end of what they are doing
        const bool over = now - hostT >= (uint32_t)stay * 10000;
        const uint8_t o = (air && !near) ? W_FAR : (toBed >= 0 && toBed <= 10) ? W_BED : (!on || endWanted) ? W_OFF : W_NONE;
        if (!upAsked && (over || o) && p.hostSeeOff(now)) { st = H_LEAVE; leaveT = now; urgent = false; lastWhy = o; }
        break; }
      case H_LEAVE:                                            // the see-off is under way; EV_RELEASED ends it
        if (!p.busy()) { endH(now, W_HOUSE); break; }
        if (!urgent && ((thV && (th.phase == P_BACK || th.phase == P_HOME || th.phase == P_DROP)) || (noNameT && radio::age(now, noNameT) >= ABSENT_MS) || bye || silent >= HOST_SILENT || p.memLow() ||
                        now - leaveT >= LEAVE_MAX)) { if (p.hostRecall(now)) { urgent = true; leaveT = now; } }
        else if (urgent && now - leaveT >= 2 * RELEASE_MAX) { p.hostDrop(now); endH(now, W_HOUSE); }
        break;
    }
    uint8_t b[radio::VIS_LEN]; if (mineOn) put(mine, b);
    r.setVisit(mineOn ? b : nullptr);
    const bool c = changed; changed = false; return c;
  }

  // ---------------------------------------------------------------- inside
  uint32_t first() { return 480000 + rng.next() % 720001; }   // the next ask: 8 to 20 minutes from now
  void rested(uint32_t now) { memcpy(coolId, other, 6); coolUntil = (now + COOL_MS) | 1; askDue = false, askAt = (now + first()) | 1; bye = false; force = false; }
  void backoff(uint32_t now, uint8_t why) { askDue = false, askAt = (now + 300000 + rng.next() % 300001) | 1; lastWhy = why; nFailed++; force = false; }
  void setMine(uint8_t phase, uint32_t at, uint8_t n) {
    memcpy(mine.other, other, 6); mine.vid = vid; mine.phase = phase; mine.who = 1; mine.at = at; mine.n = n; mineOn = true; mineUntil = 0; changed = true;
  }
  // a last word about a visit: it stays on air for `keep` ms, then my section is empty again
  void setFinal(uint32_t now, uint8_t phase, uint32_t at, uint32_t keep) {
    memcpy(mine.other, other, 6); mine.vid = vid; mine.phase = phase; mine.who = 1; mine.at = at; mine.n = 0; mineOn = true; mineUntil = (now + keep) | 1; changed = true;
  }
  void addDead(const uint8_t id[6], uint8_t v) {
    if (isDead(id, v)) return;
    if (deadN == 8) { memmove(dead, dead + 1, 7 * sizeof dead[0]); deadN = 7; }
    memcpy(dead[deadN].id, id, 6); dead[deadN].vid = v; deadN++;
  }
  bool isDead(const uint8_t id[6], uint8_t v) const { for (int i = 0; i < deadN; i++) if (dead[i].vid == v && !memcmp(dead[i].id, id, 6)) return true; return false; }
  // minutes until his bedtime (0..1439), -1: the time is not known
  static int bedIn(Port &p) { const int m = p.minute(); return m < 0 ? -1 : ((p.bedMin() - m) % 1440 + 1440) % 1440; }
  void trackNear(uint32_t now, const radio::Radio &r) {
    for (int i = 0; i < radio::MAX_PEERS; i++) {
      const radio::Peer &x = r.p[i];
      if (radio::Radio::confirmed(x) && x.agreed) {
        if (!nearSince[i] || memcmp(nearId[i], x.id, 6)) {      // a friend has just come near: the first ask 2 to 5 minutes from now
          nearSince[i] = now | 1; memcpy(nearId[i], x.id, 6);
          if (st == IDLE) askDue = false, askAt = (now + 120000 + rng.next() % 180001) | 1;
        }
      }
      else nearSince[i] = 0;
    }
  }
  // a door heard by radio (not `but`) that is in a visit: one visit at a time among the doors that hear each other.
  // asksToo false: a door that is only asking me does not count (several may ask at once: the lowest id is answered)
  static bool anyVisit(const radio::Radio &r, const uint8_t *but, bool asksToo = true) {
    for (const radio::Peer &x : r.p) {
      if (!radio::Radio::confirmed(x) || !(x.via & radio::AIR) || !x.visOn || !livePhase(x.vis[7]) || (but && !memcmp(x.id, but, 6))) continue;
      if (!asksToo && x.vis[7] == P_ASK && !memcmp(x.vis, r.me.id, 6)) continue;
      return true;
    }
    return false;
  }
  // the door asking me (the lowest id if several; not an ask I have answered NO to), or -1
  int askOf(const radio::Radio &r, Sec *out) const {
    int best = -1;
    for (int i = 0; i < radio::MAX_PEERS; i++) {
      const radio::Peer &x = r.p[i]; if (!radio::Radio::confirmed(x) || !(x.via & radio::AIR) || !x.visOn) continue;
      const Sec s = get(x.vis); if (memcmp(s.other, r.me.id, 6) || s.phase != P_ASK || isDead(x.id, s.vid)) continue;
      if (best < 0 || memcmp(x.id, r.p[best].id, 6) < 0) { best = i; if (out) *out = s; }
    }
    return best;
  }
  // before he has left: the visit is off (abort: he goes back to his day; false when the house has ended it already)
  void failG(uint32_t now, Port &p, uint8_t why, bool abort = true) { if (abort) p.tripAbort(now); setFinal(now, P_DROP, 0, NO_KEEP); st = IDLE; backoff(now, why); }
  // before the guest is in: the visit is off
  void failH(uint32_t now, Port &p, uint8_t why, bool abort = true) {
    if (abort && !p.hostAbort(now)) p.hostDrop(now);
    endH(now, why);
  }
  void endH(uint32_t now, uint8_t why) { addDead(other, vid); setFinal(now, P_NO, 0, NO_KEEP); st = IDLE; lastWhy = why; nFailed++; endWanted = false; askDue = false, askAt = (now + first()) | 1; }
  void comeHome(uint32_t now, uint32_t at, uint8_t why) {
    if (radio::after(now, at)) at = now;
    st = G_RETURN; t0 = now; homeAt = at; homeAsked = false; lastWhy = why;
  }
  // nobody is visiting: an ask naming me gets an answer; OUT or BACK for a visit I do not host gets NO (so he goes home)
  void hostIdle(uint32_t now, radio::Radio &r, Port &p) {
    if (mineOn) return;                                        // my last word is still on air
    for (const radio::Peer &x : r.p) {
      if (!radio::Radio::confirmed(x) || !(x.via & radio::AIR) || !x.visOn) continue;
      const Sec s = get(x.vis);
      if (!memcmp(s.other, r.me.id, 6) && (s.phase == P_OUT || s.phase == P_BACK)) {
        memcpy(other, x.id, 6); vid = s.vid; addDead(x.id, s.vid); setFinal(now, P_NO, 0, NO_KEEP); nRefused++; return;
      }
    }
    Sec s; const int i = askOf(r, &s); if (i < 0) return;
    const radio::Peer &x = r.p[i];
    memcpy(other, x.id, 6); vid = s.vid;
    const int toBed = bedIn(p); int secs = s.n * 10; if (toBed >= 0 && toBed * 60 - 900 < secs) secs = toBed * 60 - 900;
    const bool yes = on && (r.me.caps & radio::C_VISIT) && (x.caps & radio::C_VISIT) && x.agreed && s.who == 1 && toBed >= 0 && secs >= 60 &&
                     !anyVisit(r, x.id, false) && p.memOk() && p.hostOk(now, x.outfit, (uint32_t)s.vid * 2654435761u + 1);
    if (!yes) { addDead(x.id, s.vid); setFinal(now, P_NO, 0, NO_KEEP); nRefused++; return; }
    memcpy(otherName, x.name, sizeof otherName); otherOutfit = x.outfit; stay = (uint8_t)(secs / 10 > 255 ? 255 : secs / 10);
    st = H_OKED; t0 = heardT = now; gotRef = x.got; missN = 0; noNameT = 0; readyEv = shutEv = upEv = upAsked = false; bye = false; endWanted = false;
    setMine(P_OK, 0, stay);
  }
  // nobody is visiting: time to ask a friend?
  void guestIdle(uint32_t now, radio::Radio &r, Port &p) {
    if (mineOn || !on || !(r.me.caps & radio::C_VISIT)) return;
    if (force && now - forceT > 60000) force = false;          // (asked for by hand, and it could not be done in a minute)
    if (!force && !askDue) return;
    if (anyVisit(r, nullptr)) return;
    const int toBed = bedIn(p); if (toBed < 0) return;
    int cand[radio::MAX_PEERS], n = 0;
    for (int i = 0; i < radio::MAX_PEERS; i++) {
      const radio::Peer &x = r.p[i];
      if (!radio::Radio::confirmed(x) || !(x.via & radio::AIR) || !x.agreed || !(x.caps & radio::C_VISIT)) continue;
      if (force) { if (!memcmp(x.id, forceId, 6)) cand[n++] = i; continue; }
      if (!nearSince[i] || radio::age(now, nearSince[i]) < NEAR_MS) continue;
      if (coolUntil && radio::after(coolUntil, now) && !memcmp(x.id, coolId, 6)) continue;
      cand[n++] = i;
    }
    if (!n) return;
    if (!force && now - r.grpSince < GROUP_MS) return;
    const uint8_t want = (uint8_t)(12 + rng.next() % 13);       // 2 to 4 minutes, in 10 s units
    if (toBed * 60 < want * 10 + 900) return;                   // (home again a quarter of an hour before his bedtime)
    const radio::Peer &x = r.p[cand[rng.next() % (uint32_t)n]];
    if (!p.tripPark(now)) { if (!force) askDue = false, askAt = (now + 20000) | 1; return; }      // not free just now: soon again
    memcpy(other, x.id, 6); memcpy(otherName, x.name, sizeof otherName); otherOutfit = x.outfit; stay = want;
    st = G_PARK; t0 = heardT = now; parked = went = false; bye = false; force = false;
  }
};
}  // namespace visit
