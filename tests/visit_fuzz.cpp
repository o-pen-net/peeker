// Random orders for Show's trip and host state machines (include/show.h), with the rules that must hold on every frame:
// the door view matches the trip, the camera is on the door spot while a door swings, no guest or guest memory outside
// hosting, nothing left set when the trip is over, every commit comes home, every guest who came up is released, a
// recall releases within 3.5 s, and every run comes to rest in his normal day. No pictures are drawn unless asked.
//   g++ -O2 -Iinclude -Ilib/qrcodegen tests/visit_fuzz.cpp -lz -o visit_fuzz     (add -DELF_XL for the 240 screen)
//   ./visit_fuzz check                  400 runs in each mode at 21 and 30 fps: prints "visit_fuzz_<size> ok" or what failed
//   ./visit_fuzz <seed> <runs> <mode> <fps> [render every N] [1: print each run's orders]      details of one set
// Modes: 0 the orders a visit engine would give, on time; 1 those with legal disruptions at random moments (called
// off, recalled, dropped, seen off early); 2 any order at any moment. Run from the repository's top folder.
#include "show.h"
#include "sweep.h"
#include "look.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <map>
static void loadPacks() {
  static std::vector<std::vector<uint8_t>> files; static pk::View views[8]; int n = 0;
  const char *env = getenv("PEEKER_PACKS"); std::string list = env && *env ? env : "packs/pack0.bin";
  for (size_t a = 0; a <= list.size() && n < 8;) {
    size_t b = list.find(':', a); if (b == std::string::npos) b = list.size();
    std::string path = list.substr(a, b - a); a = b + 1; if (path.empty()) continue;
    FILE *f = fopen(path.c_str(), "rb"); if (!f) { fprintf(stderr, "can't open %s\n", path.c_str()); exit(1); }
    files.emplace_back(); std::vector<uint8_t> &d = files.back(); uint8_t chunk[65536]; size_t k;
    while ((k = fread(chunk, 1, sizeof chunk, f)) > 0) d.insert(d.end(), chunk, chunk + k);
    fclose(f);
    if (const char *e = pk::check(d.data(), (uint32_t)d.size(), views[n])) { fprintf(stderr, "%s: %s\n", path.c_str(), e); exit(1); }
    n++;
  }
  if (const char *e = bindAssets(views, n)) { fprintf(stderr, "art: %s\n", e); exit(1); }
  if (const char *e = house::loadExtras(views, n)) { fprintf(stderr, "packs: %s\n", e); exit(1); }
  house::applyLook();
}
struct R64 { uint64_t s; uint32_t next() { s = s * 6364136223846793005ull + 1442695040888963407ull; return (uint32_t)(s >> 33); }
  int range(int a, int b) { return a + (int)(next() % (uint32_t)(b - a + 1)); } bool chance(int pct) { return range(0, 99) < pct; } };
static const char *TN[] = { "T_NONE", "T_PARK", "T_OUT", "T_DOOR_OUT", "T_AWAY", "T_HOME", "T_DOOR_IN", "T_IN", "H_OK", "H_READY", "H_OUT", "H_DOOR", "H_SHUT", "H_IN", "H_HOST", "H_SEEOFF", "H_DOOR2", "H_BACK", "H_RECALL", "H_DOOR3" };
static std::map<std::string, int> fails; static std::map<std::string, std::string> firstFail;
static bool verbose = false, known = false; static std::string curTag; static std::vector<std::string> trace;
static void fail(const char *what, const std::string &detail) {
  if (!fails[what]++) { std::string t; for (size_t i = trace.size() > 40 ? trace.size() - 40 : 0; i < trace.size(); i++) t += "    " + trace[i] + "\n"; firstFail[what] = curTag + " " + detail + "\n" + t; }
}
static void tr(const char *fmt, ...) { char b[200]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a); trace.push_back(b); if (verbose) fprintf(stderr, "%s\n", b); }
static uint16_t buf[house::S * house::S];
static std::map<std::string, uint32_t> maxRest; static uint32_t maxRecall = 0;
struct Jump { int n = 0; double mx = 0; std::string ex; }; static std::map<std::string, Jump> jumps; static bool wantJumps = false;
static void jump(const std::string &k, double v, uint32_t el) { Jump &j = jumps[k]; j.n++; if (v > j.mx) { j.mx = v; char b[64]; snprintf(b, sizeof b, " at %u ms", el); j.ex = curTag + b; } }
// mode 0: natural flows only (the stand-in engine of tools/sim.cpp, default timings)   1: natural + engine-legal disruptions at random times
// 2: chaos (any order at any time)
static void runOne(uint64_t seed, int fps, int mode, bool render) {
  R64 r{ seed * 2654435761ull + 12345 }; for (int i = 0; i < 4; i++) r.next();
  char tag[120]; snprintf(tag, sizeof tag, "[seed %llu fps %d mode %d S %d]", (unsigned long long)seed, fps, mode, house::S); curTag = tag; trace.clear();
  for (int i = 0; i < house::nXActs; i++) house::XACTS[i].doneDay = -1;
  house::decOf = nullptr; house::elfU.have = nullptr; house::catU.have = nullptr; house::thingU.have = nullptr; house::palDirty = true;
  static Show show; show.hs.guestRelease(); show = Show{}; house::House &h = show.hs;
  const int bsel = r.range(0, 5);
  const uint32_t base = bsel == 0 ? 0 : bsel == 1 ? r.next() : bsel == 2 ? 0xFFFFFFFFu - (uint32_t)r.range(0, 150000) : bsel == 3 ? 0x7FFFFFFFu - (uint32_t)r.range(0, 150000) : (uint32_t)r.range(0, 100000);
  show.gapS = (uint32_t)r.range(20, 400); show.begin((uint32_t)r.next() | 1, base);
  static uint8_t order[64]; if (r.chance(50)) { int n = r.range(1, 20); for (int i = 0; i < n; i++) { int a = r.range(0, 15); order[i] = (uint8_t)a; } h.queue = order; h.queueN = (uint8_t)n; }
  h.days = getenv("DAYS") ? atoi(getenv("DAYS")) : 39; house::dateBeforeChristmas(h.days, h.month, h.mday);
  // the time of day: unknown, daytime, or walking toward bedtime
  double minute0 = r.chance(30) ? -1 : r.chance(60) ? r.range(8 * 60, 18 * 60) : r.range(20 * 60, 20 * 60 + 29); const double rate = r.chance(20) ? 0.2 : 1.0 / 60;
  if (mode == 0 && minute0 >= 0) minute0 = 600;
  const uint32_t warm = (uint32_t)r.range(0, 40000), window = (uint32_t)r.range(20000, mode == 2 ? 240000 : 150000);
  const bool host = r.chance(50);                        // natural flows: he hosts, or he visits
  // the stand-in engine
  uint32_t goAt = 0, arriveAt = 0, arriveDoor = 0, seeOffAt = 0, homeAt = 0, homeDoor = 0, abortAt = 0, hupAt = 0; bool hupWith = true, started = false, normal = mode == 0;
  uint32_t okAt = 0, readyAt = 0; bool closing = false, closedHome = false, closedSee = false; uint32_t closeT0 = 0, restT0 = 0; int lastTrip = 0; uint32_t tripSince = 0;
  int commits = 0, homes = 0, released = 0, guestUps = 0, oks = 0, frees = 0, aborts = 0; bool hadBuf = false; uint16_t cuts0 = 0; Show::Trip closeFrom = Show::T_NONE;
  bool dropped = false; uint32_t recallAt = 0;
  auto due = [&](uint32_t &at, uint32_t now) { if (at && (int32_t)(now - at) >= 0) { at = 0; return true; } return false; };
  auto set = [&](uint32_t t) { return t ? t : 1u; };
  const uint32_t total = warm + window + 400000;
  for (uint32_t f = 0;; f++) {
    const uint32_t el = (uint32_t)((uint64_t)f * 1000 / fps), now = base + el;
    if (el > total) { fail("did not come to rest", std::string("stuck in ") + TN[show.trip]); break; }
    if (minute0 >= 0) { const double m = minute0 + el / 1000.0 * rate; h.minute = (int)m % 1440; h.dayNo = (int)m / 1440; }
    const bool inWin = el >= warm && el < warm + window;
    if (!closing && el >= warm + window) { closing = true; closeT0 = now; closeFrom = show.trip; show.stay = false; tr("%u closing from %s elf %d view %d", el, TN[show.trip], (int)h.elf.st, (int)show.view); }
    const house::Elf pe = h.elf, pg = h.guest.e; const bool pgOn = h.guest.on; const house::Cam pc = h.cam; const Show::View pv = show.view; const house::Step *psc = h.sc; const int ppc = h.pc;
    // events
    Show::Ev ev; int nev = 0;
    while (show.event(ev)) { nev++;
      tr("%u ev %d at +%d (trip %s)", el, ev.kind, (int)(ev.at - now), TN[show.trip]);
      const bool nat = mode != 2 || r.chance(70);
      switch (ev.kind) {
        case Show::EV_PARKED: if (nat) goAt = set(now + (mode == 0 ? 3000 : (uint32_t)r.range(0, r.chance(10) ? 70000 : 8000))); break;
        case Show::EV_COMMIT: commits++;
          if (mode != 0 && r.chance(15)) abortAt = set(now + (uint32_t)(r.chance(50) ? 0 : r.range(0, 7500)));
          else if (nat) { homeAt = set(now + (uint32_t)(mode == 0 ? r.range(15000, 100000) : r.range(0, 100000))); homeDoor = mode == 0 ? 8500 : r.chance(60) ? 8500 : (uint32_t)r.range(known ? 5000 : 0, 12000); if (homeDoor != 8500) normal = false; }
          break;
        case Show::EV_HOME: homes++; break;
        case Show::EV_READY: readyAt = set(now); if (nat) { const uint32_t d = mode == 0 ? 3800 : (uint32_t)r.range(0, 12000); arriveAt = set(now + d); arriveDoor = now + (mode == 0 ? 12020 : d + (uint32_t)r.range(0, 12000)); } break;
        case Show::EV_SHUT: if (mode == 0) { hupAt = set(now); hupWith = true; } else if (r.chance(85)) { hupAt = set(now + (uint32_t)(r.chance(70) ? 0 : r.range(0, 1500))); hupWith = r.chance(75); } break;
        case Show::EV_GUEST_UP: guestUps++; if (nat) seeOffAt = set(now + (uint32_t)(mode == 0 ? r.range(8000, 40000) : r.range(0, 40000))); break;
        case Show::EV_RELEASED: released++; if (recallAt) { const uint32_t dly = now - recallAt; if (dly > maxRecall) maxRecall = dly; if (dly > 3500) fail("released later than 3.5 s after the recall", std::to_string(dly)); recallAt = 0; } break;
      }
    }
    if (nev > 3) fail("more than 3 events in one frame", "");
    // the engine's scheduled orders
    if (due(goAt, now)) tr("%u go %d", el, show.tripGo(now));
    if (due(abortAt, now)) { const bool wasOut = show.trip == Show::T_DOOR_OUT && !show.backAtShut; const bool ok = show.tripAbort(now); aborts += ok && wasOut; tr("%u tripAbort %d (trip now %s)", el, ok, TN[show.trip]); if (!ok && show.trip >= Show::T_DOOR_OUT && show.trip <= Show::T_AWAY) { homeAt = set(now + 3000); homeDoor = 8500; } }
    if (due(homeAt, now)) tr("%u tripHome(+%u) %d", el, homeDoor, show.tripHome(now, now + homeDoor));
    if (due(arriveAt, now) && !(known && show.trip == Show::H_OK)) { const bool early = show.trip == Show::H_OK, ok = show.hostArrive(now, arriveDoor); if (early && ok) fail("hostArrive taken before READY", "");
      tr("%u hostArrive(door +%d) %d", el, (int)(arriveDoor - now), ok); }
    if (due(hupAt, now)) tr("%u hostUp(%d) %d", el, hupWith, show.hostUp(now, hupWith));
    if (due(seeOffAt, now)) tr("%u hostSeeOff %d", el, show.hostSeeOff(now));
    // the first order of a natural flow; random orders
    if (inWin && !started && mode != 2) {
      if (host) { if (show.hostOk(now, (uint8_t)r.range(0, 5))) { started = true; oks++; okAt = set(now); tr("%u hostOk", el); } }
      else if (show.tripPark(now)) { started = true; tr("%u tripPark", el); }
    }
    if (inWin && mode == 1 && started && r.range(0, fps * 25) == 0) {           // engine-legal disruptions
      normal = false;
      const int k = r.range(0, 5);
      if (k == 0) { const bool wasOut = show.trip == Show::T_DOOR_OUT && !show.backAtShut; const bool ok = show.tripAbort(now); tr("%u x tripAbort %d", el, ok); if (ok) { goAt = 0; homeAt = 0; if (wasOut) aborts++; } }
      else if (k == 1) { const bool ok = show.hostAbort(now); tr("%u x hostAbort %d", el, ok); if (ok) arriveAt = 0; }
      else if (k == 2) { const bool ok = show.hostRecall(now); if (ok && !recallAt) recallAt = set(now); tr("%u x hostRecall %d", el, ok); }
      else if (k == 3) { if (!(known && show.trip == Show::H_RECALL && h.elf.st != house::Elf::SCRIPT)) { show.hostDrop(now); dropped = true; recallAt = 0; tr("%u x hostDrop", el); } }
      else if (k == 4) tr("%u x hostSeeOff %d", el, show.hostSeeOff(now));
      else tr("%u x tripHome %d", el, show.tripHome(now, now + (uint32_t)r.range(known ? 5000 : 0, 12000)));
    }
    if (inWin && mode == 2 && r.range(0, fps * 3) == 0) {
      normal = false;
      const int k = r.range(0, 12);
      switch (k) {
        case 0: tr("%u c tripPark %d", el, show.tripPark(now)); break;
        case 1: tr("%u c tripGo %d", el, show.tripGo(now)); break;
        case 2: tr("%u c tripAbort %d", el, show.tripAbort(now)); break;
        case 3: tr("%u c tripHome %d", el, show.tripHome(now, now + (uint32_t)(known ? r.range(5000, 15000) : r.range(-3000, 15000)))); break;
        case 4: { const bool ok = show.hostOk(now, (uint8_t)r.range(0, 7)); if (ok) { oks++; okAt = set(now); } tr("%u c hostOk %d", el, ok); break; }
        case 5: { if (known && show.trip == Show::H_OK) break; const bool early = show.trip == Show::H_OK, ok = show.hostArrive(now, now + (uint32_t)r.range(-3000, 15000)); if (early && ok) fail("hostArrive taken before READY", "");
          tr("%u c hostArrive %d", el, ok); break; }
        case 6: tr("%u c hostUp %d", el, show.hostUp(now, r.chance(60))); break;
        case 7: tr("%u c hostSeeOff %d", el, show.hostSeeOff(now)); break;
        case 8: { const bool ok = show.hostRecall(now); if (ok && !recallAt) recallAt = set(now); tr("%u c hostRecall %d", el, ok); break; }
        case 9: if (known && show.trip == Show::H_RECALL && h.elf.st != house::Elf::SCRIPT) break; show.hostDrop(now); dropped = true; recallAt = 0; tr("%u c hostDrop", el); break;
        case 10: tr("%u c hostAbort %d", el, show.hostAbort(now)); break;
        default: tr("%u c tripAbort %d", el, show.tripAbort(now)); break;
      }
    }
    // the world around: peeks, greetings, a forced activity
    if (inWin && mode != 0 && r.range(0, fps * 40) == 0) { const int k = r.range(0, 3);
      if (k == 0) { show.peek(); tr("%u peek", el); } else if (k == 1) { tr("%u greet %d", el, show.greet((uint8_t)r.range(3, 4), now)); } else if (k == 2) { h.forceAct = r.range(0, house::actCount() - 1); tr("%u forceAct %d", el, h.forceAct); } else { show.away(now); } }
    // closing: the engine's own timers and natural closing orders
    if (closing) {
      if ((show.trip == Show::H_OK || show.trip == Show::H_READY) && !arriveAt && now - closeT0 > 30000) tr("%u close hostAbort %d", el, show.hostAbort(now));
      if ((show.trip == Show::H_IN || show.trip == Show::H_HOST) && !seeOffAt && !closedSee) { closedSee = true; tr("%u close hostSeeOff %d", el, show.hostSeeOff(now)); }
      if (show.trip == Show::T_AWAY && !homeAt && !closedHome) { closedHome = true; tr("%u close tripHome %d", el, show.tripHome(now, now + 8500)); }
      if (show.trip == Show::T_DOOR_OUT && !homeAt && !abortAt && !closedHome && !show.homeNext && !show.backAtShut) { closedHome = true; tr("%u close tripHome(door) %d", el, show.tripHome(now, now + 8500)); }
    }
    const Show::Trip before = show.trip; const uint16_t cutsBefore = show.doorCuts; const void *bufBefore = h.guest.U.buf;
    show.step(now);
    if (render && (f % 2 == 0 || show.view == Show::DOOR)) show.render(buf, now);
    if (show.trip != before) { tr("%u trip %s -> %s elf %d view %d guest %d/%d", el, TN[before], TN[show.trip], (int)h.elf.st, (int)show.view, h.guest.on, (int)h.guest.e.st); }
    if ((int)show.trip != lastTrip) { lastTrip = show.trip; tripSince = now; }
    // ---- invariants, every frame
    char d[160]; snprintf(d, sizeof d, "at %u ms trip %s elf %d view %d", el, TN[show.trip], (int)h.elf.st, (int)show.view);
    if (show.doorCuts != cutsBefore) { fail(normal ? "door cut in a NORMAL flow" : "door cut (disrupted flow)", d); }
    const bool doorTrip = show.trip == Show::T_DOOR_OUT || show.trip == Show::T_DOOR_IN || show.trip == Show::H_DOOR || show.trip == Show::H_DOOR2 || show.trip == Show::H_DOOR3;
    if ((show.view == Show::DOOR) != doorTrip) fail("view DOOR does not match the trip", d);
    if ((show.view == Show::DOOR) != h.holdDoor) fail("holdDoor does not match view", d);
    if (show.view == Show::DOOR) { const int32_t dx = h.cam.x - h.visDoor, dy = h.cam.y - house::WIDE_Y * 256;
      if (h.cam.zoom != house::WIDE || dx > 512 || dx < -512 || dy > 512 || dy < -512) fail("camera off the door spot while the door swings", d);
      if (h.visDoor > doorgeom::VISIT_X_MAX * 256 || h.visDoor < 170 * 256) fail("door spot out of range", d); }
    if (h.guest.on && !h.guest.U.buf) fail("guest on without memory", d);
    if (h.guest.on && !show.hosting()) fail("guest on while not hosting", d);
    if (h.guest.U.buf && !show.hosting()) fail("guest memory kept outside hosting", d);
    if (h.elf.scale < 256 || h.elf.scale > 1500) fail("elf scale out of range", d);
    if (h.elf.x < 0 || h.elf.x > ROOM_W * 256) fail("elf x out of the house", d);
    if (h.guest.on && (h.guest.e.x < 0 || h.guest.e.x > ROOM_W * 256)) fail("guest x out of the house", d);
    if (h.cam.zoom < house::WIDE || h.cam.zoom > 4096) fail("zoom out of range", d);
    if (show.trip == Show::T_NONE && (h.elf.st >= house::Elf::VISIT_COME)) fail("T_NONE with the elf on a visit walk or away", d);
    if (show.trip == Show::T_NONE && (h.parkWanted || h.parkCutAt)) fail("T_NONE with parkWanted/parkCutAt left set", d);
    if (show.trip == Show::T_NONE && (h.hostOutAt || h.guestOutAt || h.seeOffWanted || h.hosting || h.seeOffStarted)) fail("T_NONE with see-off state left set", d);
    if (h.elf.st == house::Elf::SCRIPT && h.elf.scale != 256) fail("elf in SCRIPT at a scale other than 256", d);
    if (h.asleep && h.elf.st >= house::Elf::VISIT_COME) fail("asleep flag set on a visit walk", d);
    if (bufBefore && !h.guest.U.buf) frees++;
    if (wantJumps && pv == Show::HOUSE && show.view == Show::HOUSE) {
      const double dts = 1.0 / fps; char k[160];
      const auto chk = [&](const char *who, const house::Elf &a, const house::Elf &b) {
        if (a.st == house::Elf::AWAY || b.st == house::Elf::AWAY) return;
        const bool walk = b.st >= house::Elf::VISIT_COME || a.st >= house::Elf::VISIT_COME;
        if (!walk && before == Show::T_NONE && show.trip == Show::T_NONE) return;
        const double vx = (b.x - a.x) / 256.0 / dts, vy = (b.y - a.y) / 256.0 / dts, vs = (b.scale - a.scale) / dts;
        const bool vert = a.st == house::Elf::VISIT_DOWN || a.st == house::Elf::VISIT_UP || b.st == house::Elf::VISIT_DOWN || b.st == house::Elf::VISIT_UP;
        const int opA = psc ? psc[ppc].op : -1;
        if (walk || who[0] == 'g') {
          if (vx > 260 || vx < -260) { snprintf(k, sizeof k, "%s x jump: trip %s->%s st %d->%d", who, TN[before], TN[show.trip], a.st, b.st); jump(k, vx < 0 ? -vx : vx, el); }
          if (!vert && (vy > 260 || vy < -260)) { snprintf(k, sizeof k, "%s y jump: trip %s->%s st %d->%d", who, TN[before], TN[show.trip], a.st, b.st); jump(k, vy < 0 ? -vy : vy, el); }
          if (vs > 900 || vs < -900) { snprintf(k, sizeof k, "%s scale jump: trip %s->%s st %d->%d", who, TN[before], TN[show.trip], a.st, b.st); jump(k, vs < 0 ? -vs : vs, el); }
        } else if (opA != house::PUT && opA != house::END && psc && h.sc == psc) {
          if (vx > 400 || vx < -400) { snprintf(k, sizeof k, "%s x jump in script: trip %s->%s op %d", who, TN[before], TN[show.trip], opA); jump(k, vx < 0 ? -vx : vx, el); }
        }
      };
      chk("host", pe, h.elf); if (pgOn && h.guest.on) chk("guest", pg, h.guest.e);
      // the camera: a cut while a visit walk or the door is on screen
      const bool visitOn = (pe.st >= house::Elf::VISIT_COME && pe.st != house::Elf::AWAY) || (pgOn && pg.st >= house::Elf::VISIT_COME && pg.st != house::Elf::AWAY) || pgOn;
      const double cx = (h.cam.x - pc.x) / 256.0, cy = (h.cam.y - pc.y) / 256.0, cz = h.cam.zoom - pc.zoom;
      if (visitOn && (cx > 40 || cx < -40 || cy > 40 || cy < -40 || cz > 40 || cz < -40)) { snprintf(k, sizeof k, "camera cut: trip %s->%s host st %d->%d guest %d->%d", TN[before], TN[show.trip], pe.st, h.elf.st, pgOn ? (int)pg.st : -1, h.guest.on ? (int)h.guest.e.st : -1); jump(k, (cx < 0 ? -cx : cx) + (cy < 0 ? -cy : cy) + (cz < 0 ? -cz : cz), el); tr("%u CAMERA CUT dx %.0f dy %.0f dz %.0f", el, cx, cy, cz); }
    }
    // stuck detection during closing
    if (closing && show.trip == Show::T_NONE && show.view != Show::FACE) { if (!restT0) { restT0 = set(now); const uint32_t took = now - closeT0; std::string k = TN[closeFrom]; if (took > maxRest[k]) maxRest[k] = took; } }
    else if (closing && show.trip != Show::T_NONE) restT0 = 0;
    if (closing && restT0 && now - restT0 > 8000) {
      // at rest for 8 s: final checks
      if (h.elf.st == house::Elf::AWAY) fail("at rest but not drawn", d);
      if (h.guest.U.buf || h.guest.src || house::guestSrc || house::guestShade) fail("guest memory not freed at rest", d);
      if (h.watchNext) fail("watchNext left set at rest", d);
      if (h.holdDoor || show.view == Show::DOOR) fail("door state at rest", d);
      if (commits != homes + aborts && mode != 2) { snprintf(d, sizeof d, "commits %d homes %d aborts %d", commits, homes, aborts); fail("commit without a home", d); }
      if (mode != 2 && !dropped && guestUps > released) { snprintf(d, sizeof d, "guestUps %d released %d", guestUps, released); fail("guest came up but no RELEASED", d); }
      if (released > oks) fail("more RELEASED than hostOk", d);
      break;
    }
  }
  show.hs.guestRelease();
}
int main(int argc, char **argv) {
  loadPacks();
  if (argc > 1 && !strcmp(argv[1], "check")) {
    for (int mode = 0; mode < 3; mode++) for (int fps : { 21, 30 }) for (int i = 0; i < 400; i++) runOne(1 + i, fps, mode, false);
    if (fails.empty()) { printf("visit_fuzz_%d ok\n", house::S); return 0; }
    printf("visit_fuzz_%d FAILS:", house::S); for (auto &k : fails) printf(" [%s x%d]", k.first.c_str(), k.second); printf("\n");
    for (auto &k : fails) fprintf(stderr, "FAIL %s: first %s", k.first.c_str(), firstFail[k.first].c_str());
    return 0;
  }
  const uint64_t s0 = argc > 1 ? strtoull(argv[1], 0, 10) : 1; const int n = argc > 2 ? atoi(argv[2]) : 100, mode = argc > 3 ? atoi(argv[3]) : 0, fps = argc > 4 ? atoi(argv[4]) : 30;
  const int renderEvery = argc > 5 ? atoi(argv[5]) : 0; verbose = argc > 6 && atoi(argv[6]); known = getenv("KNOWN") != nullptr; wantJumps = getenv("JUMPS") != nullptr;
  for (int i = 0; i < n; i++) runOne(s0 + i, fps, mode, renderEvery && i % renderEvery == 0);
  printf("== S %d mode %d fps %d runs %d (seeds %llu..)\n", house::S, mode, fps, n, (unsigned long long)s0);
  printf("  longest recall -> RELEASED %u ms\n", maxRecall);
  for (auto &k : maxRest) printf("  max time to rest from %-10s %u ms\n", k.first.c_str(), k.second);
  for (auto &k : jumps) printf("JUMP %-70s x%d max %.0f  %s\n", k.first.c_str(), k.second.n, k.second.mx, k.second.ex.c_str());
  for (auto &k : fails) printf("FAIL %-55s x%d  first: %s", k.first.c_str(), k.second, firstFail[k.first].c_str());
  return 0;
}
