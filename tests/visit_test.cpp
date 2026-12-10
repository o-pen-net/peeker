// Visits between elf doors, tested off the doors (docs/VISITS.md sections 7 and 8). Two or three doors in one program:
// each has its real house (show.h), its visit engine (visit.h) and its radio engine (radio.h), and they hear each other
// over the virtual air of tests/vair.h (1 ms steps, hellos timed as on the chip, loss, clocks that drift). The houses
// are stepped 30 times a second and never drawn.
//
// A ledger is checked on every house frame, in every scenario:
//   - an elf is never to be seen on two doors at once
//   - he is never out of sight for longer than the scenario allows (20 s on the normal path, 75 s when things fail,
//     85 s when a host dies just before he comes up). The storms tell these apart: each spell out of sight gets the
//     limit of the worst that happened since his visit began (nothing: 20 s; a cut, a switch, memory, his own door
//     restarted: 75 s; another door restarted or unplugged: 85 s)
//   - at the end everyone is at home in his normal day, no record is left in flash, no guest's memory is held
//   - a visit number is never used twice between the same two doors (the numbers come from the test's own counter,
//     TPort::nextVid: this catches an engine that does not take a new number for each ask, not the firmware's counter)
//
//   visittest checks        one line per scenario: visit_<name> ok | visit_<name> FAILS <why>   (exit code 0 always)
//   visittest why           the same with each scenario's figures
//   visittest log           what the doors' engines did in a few fixed scenarios (its md5 is a regression fingerprint)
//   visittest pair [s] [stay] [nth]   the two houses side by side as raw RGB frames (2 S x S, 30 a second) on stdout:
//                           Pip visits Juniper, e.g. ./visittest pair 150 40 | ffmpeg -f rawvideo -pix_fmt rgb24 -s 320x160 -r 30 -i - out.mp4
//   visittest storm N [first seed] [calm|mixed|wild]   N random storms of 2, 3 or 4 doors (cuts, unplugged doors,
//                           restarts, switches, memory, updates, the clock; visits by themselves and by hand), the
//                           intensities in turn unless one is named; prints what they reached; exits 1 on a broken rule
// Build (from the repository's top folder): g++ -O2 -std=c++17 -Iinclude -Ilib/qrcodegen tests/visit_test.cpp -lz -o visittest
#include "visitglue.h"                   // the house and the engine (before vair.h: that one says `using namespace radio`)
#include "vair.h"
#include <map>
#include <set>

static const char *const STN[] = { "idle", "g_park", "g_ask", "g_wait", "g_walk", "g_away", "g_recall", "g_return", "h_oked", "h_ready", "h_arrive", "h_host", "h_leave" };
static const char *const WHYN[] = { "", "no", "busy", "timeout", "silent", "far", "off", "house", "record", "crossed", "gone", "boot", "bye", "mem", "bed", "long" };

struct Nvs { bool has = false; visit::Record rec; uint8_t vids = 0; };           // what a door keeps in flash (survives a restart)
struct TPort : visit::ShowPort {
  Nvs *nvs = nullptr; bool mem = true, low = false, failSave = false;
  // a house that stalls, so the engine's own deadlines are reached (the house's longer waits would end it first):
  //   stall        the host's house takes OK and never gets to the window (and stays busy)
  //   stallGo      the guest's house takes "go" and stays at the window (and busy)
  //   stallRecall  the host's house takes the urgent order and does nothing with it
  //   stallSeeOff  the host's house takes the see-off in order and never starts it
  bool stall = false, stallGo = false, stallRecall = false, stallSeeOff = false;
  explicit TPort(Show &s) : visit::ShowPort(s) {}
  bool busy() override { return stall || stallGo || visit::ShowPort::busy(); }
  bool hostOk(uint32_t now, uint8_t outfit, uint32_t seed) override { return stall || visit::ShowPort::hostOk(now, outfit, seed); }
  bool tripGo(uint32_t now) override { return stallGo || visit::ShowPort::tripGo(now); }
  bool hostRecall(uint32_t now) override { return stallRecall || visit::ShowPort::hostRecall(now); }
  bool hostSeeOff(uint32_t now) override { return stallSeeOff || visit::ShowPort::hostSeeOff(now); }
  uint8_t nextVid() override { nvs->vids = nvs->vids >= 255 ? 1 : (uint8_t)(nvs->vids + 1); return nvs->vids; }
  bool saveRecord(const visit::Record &r) override { if (failSave) return false; nvs->has = true; nvs->rec = r; return true; }
  void clearRecord() override { nvs->has = false; }
  bool memOk() override { return mem; }
  bool memLow() override { return low; }
};
struct Home { Show show; visit::Engine eng; Nvs nvs; TPort port; int minute0 = 600; uint8_t stWas = 0; Home() : port(show) { port.nvs = &nvs; } };
static Home homes[4];                    // (static: a house is big)

// what the storms reached, summed over the storms of a run (the engines' states and reasons, the faults and where
// they landed, how long an elf was out of sight in each kind of spell)
enum Fault { F_CUT1, F_CUT2, F_RESTART, F_UNPLUG, F_OFF, F_UPDATE, F_MEM, F_END, F_RECORD, F_CLOCK, F_N };
static const char *const FN[] = { "cut one way", "cut both ways", "restart", "unplug", "off", "update", "memory", "end", "record", "clock" };
struct Cover {
  long storms = 0, asked = 0, went = 0, hosted = 0, natural = 0, byHand = 0, stayOver = 0, normal = 0;
  long st[13] = {}, why[16] = {}, seeOff[2][16] = {}, recall[16] = {}, hit[13] = {}, aimed[13] = {}, faults[F_N] = {};      // (aimed: the hits of aimed faults)
  long spells[3] = {}; int64_t spellMax[3] = {};                            // spells out of sight over 1 s, by limit (20, 75, 85 s)
};
static const int64_t SPELL_LIMIT[3] = { 20000, 75000, 85000 };

struct V {
  Sim s; int n = 0; std::vector<std::string> log; int rate = 0;            // rate: minutes of the day per minute (0: the clock stands)
  bool natural = false;                                                     // visits start by themselves too (else only when asked by hand)
  int doubles = 0; int64_t doubleAt = -1; int64_t unseenSince[4] = { -1, -1, -1, -1 }, maxUnseen = 0; size_t evSeen = 0;
  std::set<uint32_t> vids; int vidReuse = 0; int bedAway = 0;
  std::map<std::string, int64_t> first;                                    // the first time a door reached a state ("A:g_wait")
  int went = 0, hosted = 0, asked = 0;                                      // visits begun, guests taken in, asks (all doors, whole run)
  std::function<void(int)> before, after;                                   // around each house's frame (the pictures of "pair")
  // S2, as a ledger rule: per host, the visits (guest, number) it has said NO or SEEOFF for in this run; a later OK,
  // READY or IN for one of them is a broken rule (it would take up again a visit it has given up)
  std::set<uint32_t> refused[4], s2hit; int s2bad = 0; int64_t s2At = -1; char s2What[80] = "";
  int guestFrames[4] = {};                                                  // frames on which a guest was to be seen on door j
  int64_t heardAt[4][4] = {}; uint32_t airWas[4][4] = {};                  // when door i last heard door j by radio (sim time, to 10 ms)
  int64_t doorOut[4] = { -1, -1, -1, -1 }, doorHost[4] = { -1, -1, -1, -1 }, doorBack[4] = { -1, -1, -1, -1 }, hostShut[4] = { -1, -1, -1, -1 }; uint8_t tripWas[4] = {};
  // the houses' seeds are fixed (77, 90, ...: the Sim's seed only drives loss and noise), so every scenario runs on the
  // same house timeline: A asks 14.9 s in and B says yes. hseed is added to them (visit_sweep: other houses)
  uint32_t hseed = 0;
  // the storms: what they reached (cv), and the out-of-sight limit by what has happened (spells): the last moment a
  // door was restarted, unplugged or updated (lastHard), the last moment anything else was wrong (lastSoft: a cut, a
  // door switched off, short of memory, unable to write its record, its clock moved), when each door's elf last
  // parked for a visit (parkAt). The storm sets cutTo and the faults; frame() keeps the moments up to date
  Cover *cv = nullptr; bool spells = false; std::string spellBad;
  int64_t cutTo[4][4] = {}, lastHard[4] = { -1, -1, -1, -1 }, lastSoft = -1, parkAt[4] = { -1, -1, -1, -1 }; std::set<uint32_t> stayed;
  explicit V(uint32_t seed) : s(seed) { for (Home &h : homes) h.port.stall = h.port.stallGo = h.port.stallRecall = h.port.stallSeeOff = false; }
  const uint8_t *id(int i) const { return s.d[i].r.me.id; }
  uint32_t now(int i) const { return s.d[i].local(s.t); }
  void start(int i, bool boot) {                                            // the door starts (again): what main.cpp's setup() does
    Home &h = homes[i]; h.show.hs.guestRelease(); h.show = Show{}; h.show.gapS = 100000; h.show.begin(77 + (uint32_t)i * 13 + hseed, now(i));
    h.show.hs.days = 39; h.show.hs.bedMin = 20 * 60 + 30; h.show.hs.wakeMin = 7 * 60; h.show.hs.minute = minuteOf(i);
    const bool on = boot ? h.eng.on : true; h.eng.begin(id(i), 1000 + (uint32_t)i * 7919 + (uint32_t)s.t, now(i)); h.eng.on = on;
    if (h.nvs.has) { h.show.tripBoot(now(i)); h.eng.beginAway(h.nvs.rec, now(i)); }
    if (spells) { lastHard[i] = s.t; endSpell(i); }
    h.stWas = (uint8_t)h.eng.st; tripWas[i] = (uint8_t)h.show.trip; unseenSince[i] = -1;      // (a restart: the time out of sight counts from here, so the limits hold per run of his own door)
    refused[i].clear();                                                     // (a new run: S2 speaks of what it said in this run)
  }
  int add(char L, int ap = 0, bool xl = false) {
    const int i = s.add(L, ap, xl); s.d[i].r.me.caps |= C_VISIT; homes[i].nvs = Nvs{}; homes[i].port.mem = true; homes[i].port.low = homes[i].port.failSave = false;
    homes[i].minute0 = 600; homes[i].eng.on = true; n = i + 1; start(i, false); return i;
  }
  int minuteOf(int i) const { const int m0 = homes[i].minute0; return m0 < 0 ? -1 : (int)((m0 + s.t * rate / 60000) % 1440); }
  void reboot(int i) { s.reboot(i); s.d[i].r.me.caps |= C_VISIT; start(i, true); note(i, "restarted"); }
  void unplug(int i) { s.d[i].plugged = false; note(i, "unplugged"); }
  void plug(int i) { s.d[i].plugged = true; reboot(i); }
  void note(int i, const char *what) { char b[120]; snprintf(b, sizeof b, "%lld.%02d %c: %s", (long long)(s.t / 1000), (int)(s.t % 1000 / 10), s.d[i].L, what); log.push_back(b); }
  bool seenAt(int e, int j) const {                                         // is elf e (his home is door e) to be seen on door j?
    if (!s.d[j].plugged) return false; const Home &h = homes[j];
    if (j == e) return h.show.hs.elf.st != house::Elf::AWAY;
    return h.show.hs.guest.on && h.show.hs.guest.e.st != house::Elf::AWAY && !memcmp(h.eng.other, id(e), 6);
  }
  // the limit for elf e out of sight now: the worst that happened from 10 s before his last park until now
  int spellKind(int e) const {
    const int64_t from = parkAt[e] >= 0 ? parkAt[e] - 10000 : 0;
    for (int k = 0; k < n; k++) if (k != e && lastHard[k] >= from) return 2;
    return lastHard[e] >= from || lastSoft >= from ? 1 : 0;
  }
  void endSpell(int e) {                                                    // a spell out of sight is over: count it
    if (!cv || unseenSince[e] < 0 || s.t - unseenSince[e] <= 1000) return;
    const int k = spellKind(e); const int64_t len = s.t - unseenSince[e]; cv->spells[k]++; if (len > cv->spellMax[k]) cv->spellMax[k] = len;
  }
  void frame() {                                                            // 30 times a second: the houses, then the ledger
    if (spells) {
      for (int i = 0; i < n; i++) {
        if (!s.d[i].plugged) lastHard[i] = s.t;
        if (!homes[i].eng.on || homes[i].port.low || homes[i].port.failSave || homes[i].minute0 != 600) lastSoft = s.t;
        for (int j = 0; j < n; j++) if (cutTo[i][j] > s.t) lastSoft = s.t;
      }
    }
    for (int i = 0; i < n; i++) if (s.d[i].plugged) {
      Home &h = homes[i]; h.show.hs.minute = minuteOf(i); if (before) before(i); h.show.step(now(i)); if (after) after(i);
      if ((uint8_t)h.show.trip != tripWas[i]) {
        if (h.show.trip == Show::T_AWAY && doorOut[i] < 0) doorOut[i] = s.t;      // his own door has shut behind him
        if (h.show.trip == Show::H_DOOR && doorHost[i] < 0) doorHost[i] = s.t;    // the host's door starts to open
        if ((tripWas[i] == Show::H_DOOR2 || tripWas[i] == Show::H_DOOR3) && hostShut[i] < 0) hostShut[i] = s.t;    // the host's door has shut after the see-off (or a recall)
        if (h.show.trip == Show::T_DOOR_IN && doorBack[i] < 0) doorBack[i] = s.t; // his own door starts to open for him
        tripWas[i] = (uint8_t)h.show.trip;
      }
      if (h.show.hs.minute == h.show.hs.bedMin && h.eng.away()) bedAway++;
    }
    for (int e = 0; e < n; e++) {
      int seen = 0; for (int j = 0; j < n; j++) { const bool z = seenAt(e, j); seen += z; if (z && j != e) guestFrames[j]++; }
      if (seen > 1) { if (!doubles++) doubleAt = s.t; }
      if (seen == 0 && s.d[e].plugged) { if (unseenSince[e] < 0) unseenSince[e] = s.t; const int64_t len = s.t - unseenSince[e]; if (len > maxUnseen) maxUnseen = len;
        if (spells && len > SPELL_LIMIT[0] && spellBad.empty()) { const int k = spellKind(e);
          if (len > SPELL_LIMIT[k]) { char b[160]; snprintf(b, sizeof b, "%c's elf out of sight for over %lld ms at %lld ms (limit %lld: %s)", s.d[e].L, (long long)len, (long long)s.t, (long long)SPELL_LIMIT[k],
                                                            k == 0 ? "nothing went wrong since his visit began" : "no other door restarted or unplugged since his visit began"); spellBad = b; } } }
      else { if (spells) endSpell(e); unseenSince[e] = -1; }
    }
  }
  void engines() {                                                          // every 10 ms: the engines (the loop pass of main.cpp)
    for (; evSeen < s.evs.size(); evSeen++) { const Ev2 &e = s.evs[evSeen]; const int i = e.door - 'A', o = e.other - 'A';
      if (e.kind == E_BYE && i >= 0 && i < n && o >= 0 && o < n) homes[i].eng.radioBye(id(o)); }
    for (int i = 0; i < n; i++) if (s.d[i].plugged) {
      Home &h = homes[i]; if (!natural) h.eng.askAt = (now(i) + 100000000u) | 1;
      const bool forced = h.eng.force; const uint8_t was = h.stWas;
      // (the engine reads the clock a few ms after the house's frame did, as on the door: an order's time is "later than now" for the house)
      if (visit::pump(h.eng, s.d[i].r, h.show, h.port, now(i) + 7)) s.rebuild(i);
      if (h.eng.mineOn) { const uint8_t ph = h.eng.mine.phase; int o = -1; for (int k = 0; k < n; k++) if (!memcmp(h.eng.mine.other, id(k), 6)) o = k;
        const uint32_t key = (uint32_t)(o & 255) << 8 | h.eng.mine.vid;
        if (ph == visit::P_NO || ph == visit::P_SEEOFF) refused[i].insert(key);
        else if ((ph == visit::P_OK || ph == visit::P_READY || ph == visit::P_IN) && refused[i].count(key) && s2hit.insert((uint32_t)i << 24 | key).second && !s2bad++) {
          s2At = s.t; snprintf(s2What, sizeof s2What, "%c says phase %u for visit %u of door %c", s.d[i].L, ph, h.eng.mine.vid, o >= 0 ? s.d[o].L : '?'); } }
      for (int j = 0; j < n; j++) { const int k = s.row(i, j); if (j != i && k >= 0 && s.d[i].r.p[k].lastAir != airWas[i][j]) { airWas[i][j] = s.d[i].r.p[k].lastAir; heardAt[i][j] = s.t; } }
      if ((uint8_t)h.eng.st != h.stWas) {
        h.stWas = (uint8_t)h.eng.st; int o = -1; for (int k = 0; k < n; k++) if (!memcmp(h.eng.other, id(k), 6)) o = k;
        char b[160]; snprintf(b, sizeof b, "%lld.%02d %c: %s%s%c vid %u%s%s", (long long)(s.t / 1000), (int)(s.t % 1000 / 10), s.d[i].L, STN[h.eng.st], h.eng.st ? " with " : " after ", o >= 0 ? s.d[o].L : '?', h.eng.vid,
                             h.eng.st == visit::Engine::IDLE && h.eng.lastWhy ? ", " : "", h.eng.st == visit::Engine::IDLE ? WHYN[h.eng.lastWhy] : "");
        log.push_back(b); const std::string k = std::string(1, s.d[i].L) + ":" + STN[h.eng.st]; if (!first.count(k)) first[k] = s.t;
        went += h.eng.st == visit::Engine::G_AWAY; hosted += h.eng.st == visit::Engine::H_HOST; asked += h.eng.st == visit::Engine::G_ASK;
        if (h.eng.st == visit::Engine::G_ASK && o >= 0) { const uint32_t key = (uint32_t)i << 16 | (uint32_t)o << 8 | h.eng.vid; if (!vids.insert(key).second) vidReuse++; }
        if (cv) count(i, o, was, forced);
      }
    }
  }
  // the storms' counts at a change of state of door i's engine (o: the other door, was: the state before, forced: an
  // ask by hand was pending). A visit ends normally when the host saw him off because the stay was over (not in a
  // hurry, no reason) and the guest's door came home from G_RETURN with no reason of its own
  void count(int i, int o, uint8_t was, bool forced) {
    using E = visit::Engine; const E &e = homes[i].eng; cv->st[e.st]++;
    if (e.st == E::G_PARK) { (forced ? cv->byHand : cv->natural)++; parkAt[i] = s.t; }
    if (was == E::H_HOST && e.st == E::H_LEAVE) { cv->seeOff[e.urgent][e.lastWhy]++; if (!e.urgent && !e.lastWhy && o >= 0) { cv->stayOver++; stayed.insert((uint32_t)i << 16 | (uint32_t)o << 8 | e.vid); } }
    if (was == E::G_AWAY && e.st == E::G_RECALL) cv->recall[e.lastWhy]++;
    if (e.st == E::IDLE || (e.st == E::H_OKED && (was == E::G_PARK || was == E::G_ASK))) { if (e.lastWhy) cv->why[e.lastWhy]++;      // (crossed asks: a guest's door turns host in one step)
      else if (was == E::G_RETURN && o >= 0 && stayed.count((uint32_t)o << 16 | (uint32_t)i << 8 | e.vid)) cv->normal++; }
  }
  void run(int64_t until) { while (s.t < until) { s.tick(); if (s.t % 10 == 0) engines(); if (s.t % 33 == 0) frame(); s.t++; } }
  bool nearBoth(int a, int b) const { return s.nearOf(a, b) && s.nearOf(b, a); }
  void settle(int a, int b) { const int64_t end = s.t + 120000; while (s.t < end && !nearBoth(a, b)) run(s.t + 500); run(s.t + 2000); }
  void ask(int g, int h) { homes[g].eng.forceAsk(id(h), now(g)); note(g, "asked by hand"); }
  bool atHome(int i) const { const Home &h = homes[i]; return h.show.trip == Show::T_NONE && h.show.hs.elf.st <= house::Elf::DOOR_GO && !h.nvs.has && !h.show.hs.guest.on && !h.show.hs.guest.U.buf && h.eng.idle(); }
  bool allHome() const { for (int i = 0; i < n; i++) if (s.d[i].plugged && !atHome(i)) return false; return true; }
  int64_t at(const char *key) const { auto it = first.find(key); return it == first.end() ? -1 : it->second; }
  // run until `key` first happens (or the time is up); true if it did
  bool until(const char *key, int64_t maxMs) { const int64_t end = s.t + maxMs; while (s.t < end && !first.count(key)) run(s.t + 10); return first.count(key) > 0; }
  void forget() { first.clear(); }
  // the ledger's verdict, as text ("" = all well)
  std::string ledger(int64_t unseenMax, bool home = true) const {
    char b[200] = "";
    if (doubles) snprintf(b, sizeof b, "an elf on two doors at %lld ms (%d frames)", (long long)doubleAt, doubles);
    else if (maxUnseen > unseenMax) snprintf(b, sizeof b, "an elf out of sight for %lld ms (limit %lld)", (long long)maxUnseen, (long long)unseenMax);
    else if (home && !allHome()) { for (int i = 0; i < n; i++) if (s.d[i].plugged && !atHome(i)) { snprintf(b, sizeof b, "%c is not at home in his normal day (engine %s, trip %d, record %d)", s.d[i].L, STN[homes[i].eng.st], (int)homes[i].show.trip, homes[i].nvs.has); break; } }
    else if (s2bad) snprintf(b, sizeof b, "S2: a host took up again a visit it had said NO or SEEOFF for (%d visits); first at %lld ms: %s", s2bad, (long long)s2At, s2What);
    else if (vidReuse) snprintf(b, sizeof b, "a visit number used twice");
    else if (bedAway) snprintf(b, sizeof b, "an elf away at his bedtime");
    return b;
  }
};

struct Result { std::string name; bool ok; std::string why; };
static std::vector<Result> results;
static void report(const char *name, bool ok, const std::string &why) { results.push_back({ name, ok, why }); }
static std::string fmt(const char *f, long long a = 0, long long b = 0, long long c = 0, long long d = 0) { char buf[240]; snprintf(buf, sizeof buf, f, a, b, c, d); return buf; }
static const auto near30 = [](int, int, int64_t) { return 30; };

// two doors 30 cm apart, the pair near; A's elf is sent to B by hand
// (B's clock is odd where A's is even: timers that start "now" are tried on both)
static V pairUp(uint32_t seed, int64_t baseA = 0, int64_t baseB = 123457, int ppmA = 0, int ppmB = 0) {
  V v(seed); const int a = v.s.add('A'), b = v.s.add('B', 0, true); (void)a; (void)b;
  v.s.d[0].base = baseA; v.s.d[1].base = baseB; v.s.d[0].ppm = ppmA; v.s.d[1].ppm = ppmB; v.s.cm = near30; v.n = 2;
  for (int i = 0; i < 2; i++) { v.s.d[i].r.me.caps |= C_VISIT; homes[i].nvs = Nvs{}; homes[i].port.mem = true; homes[i].port.low = homes[i].port.failSave = false; homes[i].minute0 = 600; homes[i].eng.on = true; v.start(i, false); }
  v.settle(0, 1); return v;
}
// a whole visit by hand, A to B, that ends normally: he stays his whole stay, nobody calls him home and neither door
// ends on a reason; returns "" or what went wrong (with the ledger)
static std::string wholeVisit(V &v, int64_t unseenMax = 20000) {
  v.ask(0, 1);
  if (!v.until("A:g_away", 90000)) return "he never left";
  if (!v.until("B:h_host", 60000)) return "he never arrived";
  if (!v.until("A:idle", 420000)) return "he never came home";
  v.run(v.s.t + 30000);
  const visit::Engine &A = homes[0].eng, &B = homes[1].eng;
  if (v.at("A:g_recall") >= 0 || A.lastWhy || B.lastWhy) return std::string("cut short: the guest's door '") + WHYN[A.lastWhy] + "', the host's '" + WHYN[B.lastWhy] + "'";
  if (A.nWent != 1 || B.nHosted != 1 || v.at("B:h_leave") - v.at("B:h_host") < (int64_t)B.stay * 10000) return fmt("not one whole stay: went %lld, hosted %lld, %lld ms of %lld s", A.nWent, B.nHosted, v.at("B:h_leave") - v.at("B:h_host"), B.stay * 10);
  return v.ledger(unseenMax);
}

static void scAccept() {
  V v = pairUp(101); const std::string e = wholeVisit(v);
  const int64_t ask = v.at("A:g_ask"), ok = v.at("A:g_wait");
  // B's door opens TRAVEL after A's has shut (a house acts on its 33 ms frames: up to 3 frames late)
  const int64_t d = v.doorHost[1] - (v.doorOut[0] + visit::TRAVEL);
  const int64_t d2 = v.doorBack[0] - (v.hostShut[1] + visit::TRAVEL);       // and the same on the way home
  const bool timing = ok - ask <= 3000 && d >= -40 && d <= 140 && d2 >= -40 && d2 <= 140 && v.at("A:g_walk") >= v.at("B:h_ready") && v.maxUnseen <= 17000;
  const Home &A = homes[0], &B = homes[1];
  // (nRefused: the host's "no" to a visit it does not know. It must not say that to the guest it has just seen off, who still says OUT on his way home)
  report("visit_accept", e.empty() && timing && A.eng.nWent == 1 && B.eng.nHosted == 1 && A.eng.nRefused + B.eng.nRefused == 0,
         e.empty() ? fmt("OK %lld ms after ASK, host's door %lld ms from the guest's shut + TRAVEL, his own door %lld ms from the host's shut + TRAVEL, out of sight %lld ms at most", ok - ask, d, d2, v.maxUnseen) : e);
}
static void scDecline() {
  std::string bad; int k = 0;
  auto one = [&](const char *what, std::function<void(V &)> prep, uint8_t why, bool asked) {
    V v = pairUp(110 + (uint32_t)k++); prep(v); v.run(v.s.t + 200); v.ask(0, 1); v.run(v.s.t + 100000);
    const visit::Engine &A = homes[0].eng; const std::string e = v.ledger(1000);
    if (!e.empty()) bad += std::string(what) + ": " + e + "; ";
    else if ((A.nAsked > 0) != asked) bad += std::string(what) + (asked ? ": never asked; " : ": asked; ");
    else if (asked && A.lastWhy != why) bad += std::string(what) + ": ended as '" + WHYN[A.lastWhy] + "'; ";
    else if (homes[1].eng.nHosted || A.nWent) bad += std::string(what) + ": he went; ";
    else if (v.at("B:h_oked") >= 0) bad += std::string(what) + ": the host said OK first (then took it back); ";      // (each "no" is said at the ask, not after an OK)
  };
  one("visits off at the host", [](V &) { homes[1].eng.on = false; }, visit::Engine::W_NO, true);
  one("the host's time not known", [](V &) { homes[1].minute0 = -1; }, visit::Engine::W_NO, true);
  one("the host short of memory", [](V &) { homes[1].port.mem = false; }, visit::Engine::W_NO, true);
  one("the host about to go to bed", [](V &) { homes[1].minute0 = 20 * 60 + 20; }, visit::Engine::W_NO, true);
  one("the host's elf at the porthole", [](V &v) { homes[1].show.stay = true; homes[1].show.peek(); const int64_t end = v.s.t + 90000; while (v.s.t < end && homes[1].show.view != Show::FACE) v.run(v.s.t + 100); }, visit::Engine::W_NO, true);
  one("the cat too (who = 3)", [](V &v) { v.s.patch = [](Door &D) { if (D.L == 'A' && D.txN >= HLEN_HELLO + 2 + VIS_LEN) { uint8_t *t = D.tx + D.txN - VIS_LEN; if (t[7] == visit::P_ASK) t[8] = 3; } }; }, visit::Engine::W_NO, true);
  one("the host without visits (older firmware)", [](V &v) { v.s.d[1].r.me.caps &= ~C_VISIT; v.run(v.s.t + 3000); }, 0, false);
  one("the guest's own time not known", [](V &) { homes[0].minute0 = -1; }, 0, false);
  one("the guest's bedtime too near", [](V &) { homes[0].minute0 = 20 * 60 + 14; }, 0, false);
  { V v = pairUp(110 + (uint32_t)k++);                                        // his own elf at the porthole: he does not set off until he is back in the house
    homes[0].show.stay = true; homes[0].show.peek(); const int64_t end = v.s.t + 90000; while (v.s.t < end && homes[0].show.view != Show::FACE) v.run(v.s.t + 100);
    v.ask(0, 1); int64_t parked = -1; const int64_t t0 = v.s.t; while (v.s.t - t0 < 20000) { v.run(v.s.t + 10); if (parked < 0 && homes[0].eng.st != visit::Engine::IDLE) parked = v.s.t - t0; }
    const bool atWindow = homes[0].show.view == Show::FACE; homes[0].show.stay = false; v.run(v.s.t + 200000); if (homes[0].eng.away()) v.until("A:idle", 420000); v.run(v.s.t + 30000);
    const std::string e = v.ledger(20000);
    if (!atWindow || parked >= 0 || !e.empty()) bad += "the guest's elf at the porthole: " + (e.empty() ? fmt("still there %lld, set off %lld ms after the ask", atWindow, parked) : e) + "; "; }
  report("visit_decline", bad.empty(), bad.empty() ? fmt("%lld cases", k) : bad);
}
// radio cut between the two while he is at the host's: both ways for 12 s (nothing happens), for 60 s; each way alone;
// and the case that breaks a naive design: host-to-guest dies, and guest-to-host dies just before the guest says BACK
static void scLost() {
  std::string bad; int k = 0;
  auto one = [&](const char *what, std::function<bool(int, int, int64_t, int64_t)> cut, int64_t unseenMax, bool early) {
    V v = pairUp(130 + (uint32_t)k++); v.ask(0, 1);
    if (!v.until("B:h_host", 120000)) { bad += std::string(what) + ": he never arrived; "; return; }
    v.run(v.s.t + 15000); const int64_t t0 = v.s.t; v.s.cut = [cut, t0](int f, int t, int64_t ts) { return cut(f, t, ts - t0, t0); };
    const bool home = v.until("A:idle", 420000); v.run(v.s.t + 40000);
    const std::string e = home ? v.ledger(unseenMax) : "he never came home";
    const bool wasEarly = v.at("A:g_recall") >= 0 || homes[1].eng.lastWhy != 0;
    if (!e.empty()) bad += std::string(what) + ": " + e + "; "; else if (wasEarly != early) bad += std::string(what) + (early ? ": the visit was not cut short; " : ": the visit was cut short; ");
  };
  one("both ways 12 s", [](int, int, int64_t dt, int64_t) { return dt < 12000; }, 20000, false);
  one("both ways 60 s", [](int, int, int64_t dt, int64_t) { return dt < 60000; }, 75000, true);
  one("host to guest for good", [](int f, int, int64_t, int64_t) { return f == 1; }, 75000, true);
  one("guest to host for good", [](int f, int, int64_t, int64_t) { return f == 0; }, 75000, true);
  // (the guest's door says BACK when it has not heard the host for 20 s: from that moment on its own frames are lost too,
  // so the host never hears BACK; and the same with BACK heard for half a second first)
  static int64_t backAt; backAt = -1;
  one("host to guest, then guest to host just before BACK", [](int f, int, int64_t dt, int64_t) {
        if (homes[0].eng.st == visit::Engine::G_RECALL && backAt < 0) backAt = dt;
        return f == 1 || backAt >= 0; }, 75000, true);
  backAt = -1;
  one("host to guest, then guest to host just after BACK", [](int f, int, int64_t dt, int64_t) {
        if (homes[0].eng.st == visit::Engine::G_RECALL && backAt < 0) backAt = dt;
        return f == 1 || (backAt >= 0 && dt > backAt + 500); }, 75000, true);
  // between READY and OUT: the guest sets off and the radio dies, from his first step to the glass.
  //   12 s: OUT is heard late, when his door has long shut: the host walks out the moment he hears it (his door
  //         HOST_WALK later, not at the moment OUT named, which is past) and the visit happens
  //   20 s: when the radio comes back the guest's door says BACK already (20 s without the host): the host, still at
  //         his window, says NO and he comes home
  //   45 s: the host has given up (25 s without the guest's door); RECALL_WAIT brings him home
  for (int64_t len : { 12000, 20000, 45000 }) {
    V v = pairUp(140 + (uint32_t)k++); v.ask(0, 1);
    if (!v.until("A:g_walk", 120000)) { bad += "ready-out: never set off; "; continue; }
    const int64_t t0 = v.s.t; v.s.cut = [t0, len](int, int, int64_t ts) { return ts - t0 < len; };
    v.run(v.s.t + 200000); if (homes[0].eng.away() || homes[1].eng.guestIn()) { v.until("A:idle", 420000); }
    v.run(v.s.t + 60000);
    const visit::Engine &A = homes[0].eng, &B = homes[1].eng; std::string e = v.ledger(len == 12000 ? 30000 : 75000);
    const int64_t late = v.doorHost[1] - (v.doorOut[0] + visit::TRAVEL), walk = v.doorHost[1] - v.at("B:h_arrive");
    if (!e.empty()) {}
    else if (len == 12000 && (A.nWent != 1 || B.nHosted != 1 || A.lastWhy || B.lastWhy)) e = "OUT heard late: no visit";
    else if (len == 12000 && (late < 1000 || walk < (int64_t)visit::HOST_WALK - 40 || walk > (int64_t)visit::HOST_WALK + 140)) e = fmt("the host's door %lld ms after the guest's shut + TRAVEL, %lld ms after OUT was heard", late, walk);
    else if (len != 12000 && (A.nWent != 1 || B.nHosted || A.lastWhy != visit::Engine::W_SILENT || B.lastWhy != (len == 20000 ? visit::Engine::W_NO : visit::Engine::W_SILENT)))
      e = std::string("ended as '") + WHYN[A.lastWhy] + "' at the guest's, '" + WHYN[B.lastWhy] + "' at the host's";
    if (!e.empty()) bad += fmt("ready-out %lld s: ", len / 1000) + e + "; ";
  }
  report("visit_lost", bad.empty(), bad.empty() ? fmt("%lld cases", k) : bad);
}
static void scGuestUnplug() {
  std::string bad; int k = 0;
  for (int64_t off : { 10000LL, 60000LL, -1LL }) {                           // unplugged while he is away: 10 s, 60 s, for good
    V v = pairUp(150 + (uint32_t)k++); v.ask(0, 1);
    if (!v.until("B:h_host", 120000)) { bad += "never arrived; "; continue; }
    v.run(v.s.t + 10000); v.unplug(0);
    if (off > 0) { v.run(v.s.t + off); v.plug(0); const int64_t t1 = v.s.t; v.forget(); const bool home = v.until("A:idle", 420000); const int64_t took = v.s.t - t1; v.run(v.s.t + 40000);
      const std::string e = home ? v.ledger(75000) : "he never came home"; if (!e.empty()) bad += fmt("unplugged %lld s: ", off / 1000) + e + "; ";
      if (off == 60000 && took > 20000) bad += fmt("unplugged 60 s: home %lld ms after it was plugged in again (the host's NO should bring him at once); ", took);
      if (off == 10000 && homes[1].eng.lastWhy) bad += "unplugged 10 s: the host did not keep him; "; }
    else { v.run(v.s.t + 120000); if (!v.atHome(1) || v.doubles) bad += "unplugged for good: the host is left with him; "; }
  }
  { V v = pairUp(159); v.ask(0, 1);                                          // unplugged at the commit, before OUT was ever heard
    if (v.until("A:g_away", 120000)) { v.unplug(0); v.run(v.s.t + 70000); const bool hostFree = v.atHome(1); v.plug(0); const bool home = v.until("A:idle", 200000); v.run(v.s.t + 40000);
      const std::string e = home ? v.ledger(75000) : "he never came home"; if (!e.empty() || !hostFree || homes[1].eng.nHosted) bad += "unplugged at the commit: " + (e.empty() ? std::string("the host was not free again, or took him in") : e) + "; "; }
    else bad += "at the commit: never left; "; }
  report("visit_guest_unplug", bad.empty(), bad.empty() ? "10 s, 60 s, for good, at the commit" : bad);
}
// the host restarts `delay` ms after the guest set off for the glass; the guest's door is deaf to the host for 16 s from
// then; the host's radio step falls between a hello and its engine's step. doubles: an elf was on two doors; hosted:
// the host's new run took him in
static std::string reok(uint32_t seed, int64_t delay, int &doubles, int &hosted) {
  V v = pairUp(seed); v.s.d[1].nextStep = (v.s.d[1].nextStep / 100) * 100 + 109; v.run(v.s.t + (seed % 7) * 3100); v.ask(0, 1);
  if (!v.until("A:g_walk", 120000)) return "he never set off";
  v.run(v.s.t + delay); const int64_t t0 = v.s.t; v.s.cut = [t0](int f, int, int64_t ts) { return f == 1 && ts - t0 < 16000; };
  v.reboot(1); v.run(v.s.t + 60000); if (homes[0].eng.away() || homes[1].eng.guestIn()) v.until("A:idle", 420000); v.run(v.s.t + 40000);
  doubles = v.doubles > 0; hosted = v.hosted; return v.ledger(90000);
}
#define REOK_CASES { 440, 3395 }, { 440, 3783 }, { 444, 3492 }, { 445, 3686 }, { 441, 0 }, { 440, 4850 }
static void scHostUnplug() {
  std::string bad;
  { V v = pairUp(160); v.ask(0, 1);                                          // the host restarts: the guest's door sees it and he comes home
    if (v.until("B:h_host", 120000)) { v.run(v.s.t + 10000); const int64_t t0 = v.s.t; v.reboot(1); const bool home = v.until("A:idle", 120000); const int64_t took = v.s.t - t0; v.run(v.s.t + 40000);
      const std::string e = home ? v.ledger(30000) : "he never came home"; if (!e.empty() || took > 15000) bad += "restart: " + (e.empty() ? fmt("home after %lld ms", took) : e) + "; "; }
    else bad += "restart: never arrived; "; }
  { V v = pairUp(161); v.ask(0, 1);                                          // the host unplugged for good: 20 s of silence, then RECALL_WAIT
    if (v.until("B:h_host", 120000)) { v.run(v.s.t + 10000); const int64_t t0 = v.s.t; v.unplug(1); const bool home = v.until("A:idle", 120000); const int64_t took = v.s.t - t0; v.run(v.s.t + 40000);
      const std::string e = home ? v.ledger(75000) : "he never came home"; if (!e.empty() || took < 50000 || took > 62000) bad += "for good: " + (e.empty() ? fmt("home after %lld ms", took) : e) + "; "; }
    else bad += "for good: never arrived; "; }
  { V v = pairUp(162); v.ask(0, 1);                                          // both restart: the guest's door has its record, the host says NO
    if (v.until("B:h_host", 120000)) { v.run(v.s.t + 10000); v.reboot(0); v.reboot(1); const int64_t t1 = v.s.t; v.forget(); const bool home = v.until("A:idle", 120000); const int64_t took = v.s.t - t1; v.run(v.s.t + 40000);
      const std::string e = home ? v.ledger(75000) : "he never came home"; if (!e.empty() || took > 20000) bad += "both restart: " + (e.empty() ? fmt("home after %lld ms (the host's NO should bring him at once)", took) : e) + "; "; }
    else bad += "both: never arrived; "; }
  // the host restarts while the guest is still on his way out (his ASK is still on air): the new host may say OK again,
  // and then it is a host again; either way he is never on both doors
  for (const char *when : { "A:g_wait", "A:g_walk" }) for (int64_t after : { 200LL, 1500LL, 3000LL }) {
    V v = pairUp(163); v.ask(0, 1);
    if (!v.until(when, 120000)) { bad += "restart on his way out: never got there; "; continue; }
    v.run(v.s.t + after); v.reboot(1); v.run(v.s.t + 60000);
    if (homes[0].eng.away() || homes[1].eng.guestIn()) v.until("A:idle", 420000);
    v.run(v.s.t + 40000);
    const std::string e = v.ledger(75000); if (!e.empty()) bad += fmt("restart %lld ms into ", after) + when + ": " + e + "; ";
  }
  // ... and a harder case: the guest's door deaf to the host for 16 s from that restart, and the host's radio
  // step falling between a hello and its engine's step (as it can on the chip), so the new run says OK to the ASK still
  // on air and takes him in. The guest's door must not take the new boot number alone for "he is free to come home"
  { int doubles = 0, hosted = 0; static const int CASES[][2] = { REOK_CASES };
    for (const auto &c : CASES) { int d = 0, h = 0; const std::string e = reok((uint32_t)c[0], c[1], d, h); doubles += d; hosted += h; if (!d && !e.empty()) bad += fmt("restart, guest deaf (seed %lld, %lld ms): ", c[0], c[1]) + e + "; "; }
    if (doubles) bad += fmt("restart with the guest deaf: an elf on two doors in %lld of the runs; ", doubles);
    if (hosted < 3) bad += fmt("restart with the guest deaf: the new host took him in only %lld times (the test does not reach its case); ", hosted); }
  report("visit_host_unplug", bad.empty(), bad.empty() ? "a restart, for good, both restart, a restart while he is on his way out" : bad);
}
// three doors near each other
static V trio(uint32_t seed) {
  V v(seed); v.s.add('A'); v.s.add('B', 0, true); v.s.add('C'); v.s.cm = near30; v.n = 3;
  for (int i = 0; i < 3; i++) { v.s.d[i].r.me.caps |= C_VISIT; homes[i].nvs = Nvs{}; homes[i].port.mem = true; homes[i].port.low = homes[i].port.failSave = false; homes[i].minute0 = 600; homes[i].eng.on = true; v.start(i, false); }
  v.settle(0, 1); v.settle(1, 2); v.settle(0, 2); return v;
}
static void scThree() {
  std::string bad;
  { V v = trio(170); v.ask(0, 1);                                           // two ask the same host in the same step: the lower id (A) is answered
    // (the moment A's ask exists, its hello and one from C with an ask of C's own are both put into B's radio, before B's engine steps again)
    const int64_t end = v.s.t + 150000; while (v.s.t < end && homes[0].eng.st != visit::Engine::G_ASK) v.run(v.s.t + 1);
    for (int from : { 2, 0 }) { Door &D = v.s.d[from]; uint8_t f[MAX_FRAME]; int n = D.txN; memcpy(f, D.tx, n);
      if (from == 2) { n = HLEN_HELLO + f[O_NPAIRS] * PLEN; uint8_t *t = f + n; t[0] = SEC_VISIT; t[1] = VIS_LEN; memcpy(t + 2, v.id(1), 6); t[8] = 9; t[9] = visit::P_ASK; t[10] = 1; put32(t + 11, 0); t[15] = 12; n += TAIL_MAX; }
      stamp(f, ++D.seq, D.local(v.s.t), false); v.s.inject(1, f, n, AIR, -30, D.r.me.id); }
    v.run(v.s.t + 120000); const int hosted = homes[1].eng.nHosted; const bool lower = homes[0].eng.nWent == 1 && !memcmp(homes[1].eng.other, v.id(0), 6); v.run(v.s.t + 360000);
    const std::string e = v.ledger(20000); if (!e.empty() || hosted != 1 || !lower) bad += "two asks at one host: " + (e.empty() ? fmt("%lld hosted, the lower id went %lld", hosted, lower) : e) + "; "; }
  { V v = trio(173); v.ask(0, 1); v.ask(2, 1);                               // two real asks at one host, a few seconds apart: one visit at a time
    v.run(v.s.t + 120000); const int hosted = homes[1].eng.nHosted; v.run(v.s.t + 360000);
    const std::string e = v.ledger(20000); if (!e.empty() || hosted != 1) bad += "two asks, one after the other: " + (e.empty() ? fmt("%lld hosted", hosted) : e) + "; "; }
  { V v = trio(171); v.ask(0, 1); v.ask(1, 0);                               // they ask each other: the lower id's ask stands (A goes to B)
    v.run(v.s.t + 480000);
    const std::string e = v.ledger(20000); if (!e.empty() || homes[0].eng.nWent != 1 || homes[1].eng.nWent != 0) bad += "crossed asks: " + (e.empty() ? fmt("A went %lld, B went %lld", homes[0].eng.nWent, homes[1].eng.nWent) : e) + "; "; }
  { V v = trio(172); v.natural = true; v.ask(0, 1); v.ask(1, 2); v.ask(2, 0);   // round in a ring: it must not lock up, and visits go on by themselves
    v.run(v.s.t + 1800000); int went = 0; for (int i = 0; i < 3; i++) went += homes[i].eng.nWent;
    v.s.cm = [](int, int, int64_t) { return 400; }; v.run(v.s.t + 500000);   // carried apart: everyone ends at home
    const std::string e = v.ledger(20000); if (!e.empty() || went < 2) bad += "ring: " + (e.empty() ? fmt("%lld visits in 30 min", went) : e) + "; "; }
  report("visit_three", bad.empty(), bad.empty() ? "two asks at one host, crossed asks, a ring" : bad);
}
// one visit at a time among the doors that hear each other (section 7: a guest's door asks only when no door it hears is
// in a visit; a host says yes only when no other door it hears is). Four doors near each other: A visits B, and while
// his elf is at B's, C is asked by hand to visit D (again each minute, as long as the visit lasts). C must not set off
// or ask, D must not say yes, no second elf is away. Then the same with C deaf to A and B (cut once the visit is on, and
// long enough for C to lose them): C asks, and D, who still hears A and B, says no
static std::string group(uint32_t seed, bool hidden, std::string &fig) {
  V v(seed); v.s.add('A'); v.s.add('B', 0, true); v.s.add('C'); v.s.add('D'); v.s.cm = near30; v.n = 4;
  for (int i = 0; i < 4; i++) { v.s.d[i].r.me.caps |= C_VISIT; homes[i].nvs = Nvs{}; homes[i].port.mem = true; homes[i].port.low = homes[i].port.failSave = false; homes[i].minute0 = 600; homes[i].eng.on = true; v.start(i, false); }
  for (int a = 0; a < 4; a++) for (int b = a + 1; b < 4; b++) v.settle(a, b);
  v.ask(0, 1); if (!v.until("B:h_host", 150000)) return "A never arrived at B's";
  v.run(v.s.t + 5000);
  if (hidden) { v.s.cut = [](int f, int t, int64_t) { return (f == 0 || f == 1) && t == 2; }; v.run(v.s.t + 25000); }
  int cOut = 0, dYes = 0, two = 0, samples = 0; const int asked0 = homes[2].eng.nAsked, refused0 = homes[3].eng.nRefused;
  for (int k = 0; k < 4 && homes[0].eng.away(); k++) {
    v.ask(2, 3); const int64_t end = v.s.t + 30000;
    while (v.s.t < end && homes[0].eng.away()) { v.run(v.s.t + 10);
      if (homes[0].eng.st != visit::Engine::G_AWAY || homes[1].eng.st != visit::Engine::H_HOST) continue;
      samples++; cOut += !homes[2].eng.idle(); dYes += homes[3].eng.hosting(); int away = 0; for (int i = 0; i < 4; i++) away += homes[i].eng.away(); two += away > 1; }
  }
  const int cAsked = homes[2].eng.nAsked - asked0, dNo = homes[3].eng.nRefused - refused0;
  v.s.cut = nullptr; v.s.cm = [](int, int, int64_t) { return 400; }; v.run(v.s.t + 600000);
  const std::string e = v.ledger(20000); if (!e.empty()) return e;
  if (samples < 5000) return fmt("A's elf was at B's for only %lld samples", samples);
  if (two || dYes) return fmt("a second visit among four doors: two elves away in %lld samples, D a host in %lld", two, dYes);
  if (!hidden && (cOut || cAsked)) return fmt("C set off or asked while A's elf was at B's (%lld samples not idle, %lld asks)", cOut, cAsked);
  if (hidden && (!cAsked || !dNo)) return fmt("C deaf to A and B: C asked %lld times, D said no %lld times (the test does not reach its case)", cAsked, dNo);
  fig += hidden ? fmt("; C deaf to A and B asked %lld times, D said no", cAsked) : fmt("no second visit among four doors in %lld samples", samples);
  return "";
}
static void scGroup() {
  std::string fig, e = group(240, false, fig); if (!e.empty()) e = "four doors: " + e; else { e = group(241, true, fig); if (!e.empty()) e = "C deaf to A and B: " + e; }
  report("visit_group", e.empty(), e.empty() ? fig : e);
}
// the pace of asking (section 7): visits by themselves for two hours, two or three doors near each other from the start
// (with two, B's visits are off from minute 40 to minute 70, so asks fail). Every timer the engine sets is in its range:
// the first ask 2 to 5 minutes after a friend came near; the next 8 to 20 minutes after a visit, a visit it was to host
// that fell through, or asks that crossed; 5 to 10 minutes after an ask of its own that failed; 20 s when the house was
// not free; the same pair again not within 15 minutes. And by what they do, each time a door sets off to ask (IDLE to G_PARK): not within 2 minutes of the pair
// coming near, not within 15 minutes of its own end of the last visit with that door, not within 5 minutes of its own
// ask that failed, not within 8 minutes of its own end of any visit (three doors: another pair is free). Enough must
// happen for this to mean something
static std::string pace(uint32_t seed, int doors, std::string &fig) {
  V v(seed); v.s.add('A'); v.s.add('B', 0, true); if (doors > 2) v.s.add('C'); v.n = doors; v.s.cm = near30; v.natural = true;
  for (int i = 0; i < v.n; i++) { v.s.d[i].r.me.caps |= C_VISIT; homes[i].nvs = Nvs{}; homes[i].port.mem = true; homes[i].port.low = homes[i].port.failSave = false; homes[i].minute0 = 600; homes[i].eng.on = true; v.start(i, false); }
  enum { NEAR, FIRST, BACK, RETRY, COOL };
  static const int64_t LO[] = { 120000, 480000, 300000, 20000, 900000 }, HI[] = { 300000, 1200000, 600000, 20000, 900000 };
  static const char *const KIND[] = { "the first ask after coming near", "the next ask after a visit", "the next ask after a failed ask", "the next try when the house was busy", "the rest of the pair" };
  int64_t nearT[3][3], pairEnd[3][3], failT[3], ownEnd[3], lo[5], hi[5]; int nk[5] = {};
  uint8_t was[3]; uint16_t nf[3]; int withWas[3]; uint32_t askWas[3], coolWas[3], nearWas[3][radio::MAX_PEERS];
  for (int k = 0; k < 5; k++) lo[k] = INT64_MAX, hi[k] = -1;
  for (int i = 0; i < 3; i++) { failT[i] = ownEnd[i] = -1; was[i] = 0; nf[i] = 0; withWas[i] = -1; askWas[i] = homes[i].eng.askAt; coolWas[i] = 0;
    memcpy(nearWas[i], homes[i].eng.nearSince, sizeof nearWas[i]); for (int j = 0; j < 3; j++) nearT[i][j] = pairEnd[i][j] = -1; }
  int parks = 0, visits = 0, fails = 0, firstPark = -1; std::string bad;
  auto timer = [&](int i, int k, uint32_t at) {
    const int64_t d = (int32_t)(at - v.now(i)); nk[k]++; if (d < lo[k]) lo[k] = d; if (d > hi[k]) hi[k] = d;
    if ((d < LO[k] - 20 || d > HI[k] + 20) && bad.empty()) bad = fmt("%c: ", 'A' + i) + KIND[k] + fmt(" set %lld ms ahead (%lld to %lld)", d, LO[k], HI[k]);
  };
  while (v.s.t < 7200000) {
    v.run(v.s.t + 10);
    if (doors == 2) homes[1].eng.on = !(v.s.t >= 2400000 && v.s.t < 4200000);
    for (int i = 0; i < v.n; i++) for (int j = 0; j < v.n; j++) if (i != j) { if (v.s.nearOf(i, j)) { if (nearT[i][j] < 0) nearT[i][j] = v.s.t; } else nearT[i][j] = -1; }
    for (int i = 0; i < v.n; i++) {
      const visit::Engine &e = homes[i].eng; const uint8_t st = (uint8_t)e.st;
      bool nearNew = false; for (int k = 0; k < radio::MAX_PEERS; k++) { nearNew |= e.nearSince[k] && e.nearSince[k] != nearWas[i][k]; nearWas[i][k] = e.nearSince[k]; }
      if (e.askAt && e.askAt != askWas[i]) {
        const bool preCommit = was[i] >= visit::Engine::G_PARK && was[i] <= visit::Engine::G_WALK;
        timer(i, was[i] == visit::Engine::IDLE ? (nearNew ? NEAR : RETRY) : preCommit && e.lastWhy != visit::Engine::W_CROSSED ? BACK : FIRST, e.askAt);
      }
      if (e.coolUntil && e.coolUntil != coolWas[i]) timer(i, COOL, e.coolUntil);
      askWas[i] = e.askAt; coolWas[i] = e.coolUntil;
      if (st == was[i]) continue;
      int o = -1; for (int k = 0; k < v.n; k++) if (!memcmp(e.other, v.id(k), 6)) o = k;
      if (st == visit::Engine::G_PARK && o >= 0) {
        parks++; char b[200] = ""; const char L = (char)('A' + i), M = (char)('A' + o);
        if (firstPark < 0) firstPark = (int)((v.s.t - nearT[i][o]) / 1000);
        if (nearT[i][o] < 0 || v.s.t - nearT[i][o] < 120000) snprintf(b, sizeof b, "%c set off to ask %c %lld ms after the pair came near (2 to 5 minutes)", L, M, (long long)(v.s.t - nearT[i][o]));
        else if (pairEnd[i][o] >= 0 && v.s.t - pairEnd[i][o] < 900000) snprintf(b, sizeof b, "%c set off to ask %c %lld ms after its own end of their last visit (15 minutes)", L, M, (long long)(v.s.t - pairEnd[i][o]));
        else if (failT[i] >= 0 && v.s.t - failT[i] < 300000) snprintf(b, sizeof b, "%c set off to ask %lld ms after an ask that failed (5 to 10 minutes)", L, (long long)(v.s.t - failT[i]));
        else if (ownEnd[i] >= 0 && v.s.t - ownEnd[i] < 480000) snprintf(b, sizeof b, "%c set off to ask %lld ms after a visit it was part of ended (8 to 20 minutes)", L, (long long)(v.s.t - ownEnd[i]));
        if (b[0] && bad.empty()) bad = b;
      }
      if (st == visit::Engine::IDLE) {
        const int w = withWas[i];
        if (was[i] >= visit::Engine::G_AWAY && was[i] <= visit::Engine::G_RETURN && w >= 0) { visits++; pairEnd[i][w] = ownEnd[i] = v.s.t; }
        else if ((was[i] == visit::Engine::H_HOST || was[i] == visit::Engine::H_LEAVE) && w >= 0) pairEnd[i][w] = ownEnd[i] = v.s.t;
        else if (was[i] >= visit::Engine::G_PARK && was[i] <= visit::Engine::G_WALK && e.nFailed != nf[i]) { fails++; failT[i] = v.s.t; }
      }
      was[i] = st; nf[i] = e.nFailed; withWas[i] = o;
    }
  }
  v.s.cm = [](int, int, int64_t) { return 400; }; v.run(v.s.t + 600000);
  const std::string e = v.ledger(20000); if (!e.empty()) return e;
  if (!bad.empty()) return bad;
  if (parks < 4 || visits < 2 || (doors == 2 && !fails) || !nk[NEAR] || !nk[FIRST] || !nk[COOL] || (doors == 2 && !nk[BACK]))
    return fmt("too little happened: %lld times set off, %lld visits, %lld asks failed, ", parks, visits, fails) + fmt("timers %lld near, %lld after a visit, %lld after a failed ask, %lld rests", nk[NEAR], nk[FIRST], nk[BACK], nk[COOL]);
  fig += std::string(fig.empty() ? "" : "; ") + fmt("%lld doors: %lld times set off, %lld visits, %lld asks failed, ", doors, parks, visits, fails) + fmt("the first set-off %lld s after the pair came near", firstPark);
  return "";
}
// ... and the group: a door does not ask within 10 s of its group changing. Three doors near each other for long; C is
// carried away, and when A's group has changed (C no longer in it), A's next ask is made due 2 s later: A sets off 10 s
// after the change, not before, and not much later
static std::string groupChange(uint32_t seed, std::string &fig) {
  V v(seed); v.s.add('A'); v.s.add('B', 0, true); v.s.add('C'); v.s.cm = near30; v.n = 3;
  for (int i = 0; i < 3; i++) { v.s.d[i].r.me.caps |= C_VISIT; homes[i].nvs = Nvs{}; homes[i].port.mem = true; homes[i].port.low = homes[i].port.failSave = false; homes[i].minute0 = 600; homes[i].eng.on = true; v.start(i, false); }
  v.settle(0, 1); v.settle(1, 2); v.settle(0, 2); v.run(v.s.t + 70000);
  const uint32_t g0 = v.s.d[0].r.grpSince; v.s.cm = [](int a, int b, int64_t) { return a == 2 || b == 2 ? 400 : 30; };
  const int64_t end = v.s.t + 120000; while (v.s.t < end && v.s.d[0].r.grpSince == g0) v.run(v.s.t + 10);
  if (v.s.d[0].r.grpSince == g0) return "A's group never changed";
  const int64_t tg = v.s.t; v.natural = true; homes[0].eng.askDue = false; homes[0].eng.askAt = (v.now(0) + 2000) | 1;
  if (!v.until("A:g_park", 30000)) return "A never set off";
  const int64_t took = v.at("A:g_park") - tg; const uint32_t since = v.now(0) - v.s.d[0].r.grpSince;
  if (since < visit::GROUP_MS || took > (int64_t)visit::GROUP_MS + 1000) return fmt("A set off %lld ms after its group changed (%lld ms after the last change; 10 s)", took, since);
  fig += fmt("; A set off %lld ms after its group changed", took); return "";
}
// ... and a friend who has just come near is not asked within a minute: two doors carried near each other; when A has
// seen B come near, its next ask is made due 2 s later (in place of 2 to 5 minutes): A sets off a minute after, not before
static std::string nearMinute(uint32_t seed, std::string &fig) {
  V v(seed); v.s.add('A'); v.s.add('B', 0, true); v.s.cm = [](int, int, int64_t) { return 400; }; v.n = 2;
  for (int i = 0; i < 2; i++) { v.s.d[i].r.me.caps |= C_VISIT; homes[i].nvs = Nvs{}; homes[i].port.mem = true; homes[i].port.low = homes[i].port.failSave = false; homes[i].minute0 = 600; homes[i].eng.on = true; v.start(i, false); }
  v.run(v.s.t + 30000); v.s.cm = near30;
  const int64_t end = v.s.t + 120000; while (v.s.t < end && !homes[0].eng.nearSince[0]) v.run(v.s.t + 10);
  if (!homes[0].eng.nearSince[0]) return "B never came near";
  const int64_t tn = v.s.t; v.natural = true; homes[0].eng.askDue = false; homes[0].eng.askAt = (v.now(0) + 2000) | 1;
  if (!v.until("A:g_park", 90000)) return "A never set off";
  const int64_t took = v.at("A:g_park") - tn;
  if (took < (int64_t)visit::NEAR_MS - 20 || took > (int64_t)visit::NEAR_MS + 1000) return fmt("A set off %lld ms after B came near (a minute)", took);
  fig += fmt("; A set off %lld ms after B came near", took); return "";
}
// ... and the same when the pair comes near again after a while apart: the minute counts from the new "near", not from
// the first time they met
static std::string nearAgain(uint32_t seed, std::string &fig) {
  V v = pairUp(seed); v.run(v.s.t + 70000); v.s.cm = [](int, int, int64_t) { return 400; };
  int64_t end = v.s.t + 120000; while (v.s.t < end && homes[0].eng.nearSince[0]) v.run(v.s.t + 10);
  if (homes[0].eng.nearSince[0]) return "A never saw B go";
  v.run(v.s.t + 20000); v.s.cm = near30; end = v.s.t + 120000; while (v.s.t < end && !homes[0].eng.nearSince[0]) v.run(v.s.t + 10);
  if (!homes[0].eng.nearSince[0]) return "B never came near again";
  const int64_t tn = v.s.t; v.natural = true; homes[0].eng.askDue = false; homes[0].eng.askAt = (v.now(0) + 2000) | 1;
  if (!v.until("A:g_park", 90000)) return "A never set off";
  const int64_t took = v.at("A:g_park") - tn;
  if (took < (int64_t)visit::NEAR_MS - 20 || took > (int64_t)visit::NEAR_MS + 1000) return fmt("A set off %lld ms after B came near again (a minute)", took);
  fig += fmt("; again after a while apart: %lld ms", took); return "";
}
// ... and an ask by hand that cannot be made (the friend is not near) is forgotten after a minute: it must not go off by
// itself when the pair comes near again later (the doors' own timers are held off here, as in all made cases)
static std::string handLapse(uint32_t seed, std::string &fig) {
  V v = pairUp(seed); v.s.cm = [](int, int, int64_t) { return 200; }; const int64_t end = v.s.t + 120000;
  while (v.s.t < end && v.nearBoth(0, 1)) v.run(v.s.t + 100);
  if (v.nearBoth(0, 1)) return "never apart";
  v.ask(0, 1); v.run(v.s.t + 65000); const bool kept = homes[0].eng.force;
  v.s.cm = near30; v.settle(0, 1); v.run(v.s.t + 90000);
  if (kept || homes[0].eng.nAsked || v.at("A:g_park") >= 0) return fmt("the ask by hand still pending after 65 s %lld, made later %lld", kept, homes[0].eng.nAsked);
  fig += "; an ask by hand that could not be made is forgotten"; return "";
}
static void scPace() {
  std::string fig, e = pace(250, 2, fig); if (!e.empty()) e = "two doors: " + e; else { e = pace(251, 3, fig); if (!e.empty()) e = "three doors: " + e; }
  if (e.empty()) { e = groupChange(252, fig); if (!e.empty()) e = "the group changed: " + e; }
  if (e.empty()) { e = nearMinute(253, fig); if (!e.empty()) e = "just came near: " + e; }
  if (e.empty()) { e = nearAgain(255, fig); if (!e.empty()) e = "near again: " + e; }
  if (e.empty()) { e = handLapse(254, fig); if (!e.empty()) e = "by hand, not near: " + e; }
  report("visit_pace", e.empty(), e.empty() ? fig : e);
}
static void scFar() {                                                        // carried apart during the visit (still heard): seen off in order
  std::string bad;
  { V v = pairUp(180); v.ask(0, 1);
    if (v.until("B:h_host", 120000)) { v.run(v.s.t + 10000); const int64_t t0 = v.s.t; v.s.cm = [](int, int, int64_t) { return 200; }; const bool home = v.until("A:idle", 240000); const int64_t took = v.s.t - t0; v.run(v.s.t + 40000);
      const std::string e = home ? v.ledger(20000) : "he never came home"; if (!e.empty() || homes[1].eng.lastWhy != visit::Engine::W_FAR || took > 90000) bad += "carried apart: " + (e.empty() ? fmt("home after %lld ms, why %lld", took, homes[1].eng.lastWhy) : e) + "; "; }
    else bad += "never arrived; "; }
  { V v(181); v.s.add('A'); v.s.add('B', 0, true); v.s.cm = [](int, int, int64_t) { return 200; }; v.n = 2;      // never near: never asked, by hand or by itself
    for (int i = 0; i < 2; i++) { v.s.d[i].r.me.caps |= C_VISIT; homes[i].nvs = Nvs{}; homes[i].port.mem = true; homes[i].port.low = homes[i].port.failSave = false; homes[i].minute0 = 600; homes[i].eng.on = true; v.start(i, false); }
    v.run(60000); v.ask(0, 1); v.run(1800000);
    if (homes[0].eng.nAsked || homes[1].eng.nAsked || !v.ledger(1000).empty()) bad += "strangers 2 m apart: asked; "; }
  report("visit_far", bad.empty(), bad.empty() ? "carried apart; strangers" : bad);
}
static void scSwitch() {
  std::string bad;
  { V v = pairUp(190); v.ask(0, 1);                                          // visits switched off at the host: seen off in order
    if (v.until("B:h_host", 120000)) { v.run(v.s.t + 10000); const int64_t t0 = v.s.t; homes[1].eng.on = false; const bool home = v.until("A:idle", 240000); const int64_t took = v.s.t - t0; v.run(v.s.t + 40000);
      const std::string e = home ? v.ledger(20000) : "he never came home"; if (!e.empty() || took > 34000) bad += "off at the host: " + (e.empty() ? fmt("home after %lld ms", took) : e) + "; "; }
    else bad += "never arrived; "; }
  { V v = pairUp(191); v.ask(0, 1);                                          // switched off at the guest's door: he is called home
    if (v.until("B:h_host", 120000)) { v.run(v.s.t + 10000); const int64_t t0 = v.s.t; homes[0].eng.on = false; const bool home = v.until("A:idle", 240000); const int64_t took = v.s.t - t0; v.run(v.s.t + 40000);
      const std::string e = home ? v.ledger(20000) : "he never came home"; if (!e.empty() || took > 21500) bad += "off at the guest's: " + (e.empty() ? fmt("home after %lld ms", took) : e) + "; "; }
    else bad += "never arrived; "; }
  { V v = pairUp(192); v.ask(0, 1);                                          // an update starts on the host and fails: the guest is let go first, then the goodbye; the radio comes back
    if (v.until("B:h_host", 120000)) { v.run(v.s.t + 10000); const int64_t t0 = v.s.t;
      homes[1].eng.hardRelease(v.now(1), homes[1].port); v.s.bye(1, BYE_RESTART); v.s.d[1].mute = true; v.run(v.s.t + 8000); v.s.d[1].mute = false;
      const bool home = v.until("A:idle", 120000); const int64_t took = v.s.t - t0; v.run(v.s.t + 40000);
      const std::string e = home ? v.ledger(30000) : "he never came home"; if (!e.empty() || took > 15000) bad += "update on the host: " + (e.empty() ? fmt("home after %lld ms", took) : e) + "; "; }
    else bad += "never arrived; "; }
  { V v = pairUp(193); homes[0].port.failSave = true; v.ask(0, 1); v.run(v.s.t + 150000);     // his record cannot be written: he does not go
    const std::string e = v.ledger(8000); if (!e.empty() || homes[0].eng.nWent || homes[1].eng.nHosted || homes[0].eng.lastWhy != visit::Engine::W_RECORD) bad += "record not written: " + (e.empty() ? std::string("he went") : e) + "; "; }
  { V v = pairUp(194); v.ask(0, 1);                                          // the host runs short of memory with him in: called home at once
    if (v.until("B:h_host", 120000)) { v.run(v.s.t + 10000); const int64_t t0 = v.s.t; homes[1].port.low = true; const bool home = v.until("A:idle", 120000); const int64_t took = v.s.t - t0; homes[1].port.low = false; v.run(v.s.t + 40000);
      const std::string e = home ? v.ledger(20000) : "he never came home"; if (!e.empty() || took > 21500) bad += "host short of memory: " + (e.empty() ? fmt("home after %lld ms", took) : e) + "; "; }
    else bad += "never arrived; "; }
  report("visit_switch", bad.empty(), bad.empty() ? "off at either door, a failed update, no record, memory" : bad);
}
// timers: the host's two seconds of grace when the guest's door stops naming the visit (his hellos lose their section
// for 1 s: nothing happens; for 4 s: he is called home); and deadlines that have long passed must not come back as
// "still to come" when the 32-bit clock has gone half way round (24.9 days)
static void scTimers() {
  std::string bad;
  for (int64_t gap : { 1000LL, 4000LL }) {
    V v = pairUp(205); v.ask(0, 1);
    if (!v.until("B:h_host", 120000)) { bad += "never arrived; "; continue; }
    v.run(v.s.t + 10000); const int64_t t0 = v.s.t;
    v.s.patch = [&v, t0, gap](Door &D) { if (D.L == 'A' && v.s.t - t0 < gap && D.txN > HLEN_HELLO + D.tx[O_NPAIRS] * PLEN) D.txN = HLEN_HELLO + D.tx[O_NPAIRS] * PLEN; };
    v.run(t0 + gap + 6000); const bool cut = homes[1].eng.st != visit::Engine::H_HOST;
    v.s.patch = nullptr; v.until("A:idle", 420000); v.run(v.s.t + 40000);
    const std::string e = v.ledger(75000);
    if (!e.empty()) bad += fmt("no section for %lld ms: ", gap) + e + "; "; else if (cut != (gap > 2000)) bad += fmt("no section for %lld ms: the guest was %lld", gap, cut) + (cut ? " called home; " : " kept; ");
  }
  { visit::Engine e; const uint8_t id[6] = { 2, 0, 0, 0, 0, 9 }; static Radio r; r.begin(id, 1, 1, 1000); e.begin(id, 5, 1000);
    struct NoPort : visit::Port { bool busy() override { return false; } bool tripPark(uint32_t) override { return false; } bool tripGo(uint32_t) override { return false; } bool tripAbort(uint32_t) override { return true; }
      bool tripHome(uint32_t, uint32_t) override { return false; } bool hostOk(uint32_t, uint8_t, uint32_t) override { return false; } bool hostArrive(uint32_t, uint32_t) override { return false; }
      bool hostUp(uint32_t, bool) override { return false; } bool hostSeeOff(uint32_t) override { return false; } bool hostRecall(uint32_t) override { return false; } void hostDrop(uint32_t) override {}
      bool hostAbort(uint32_t) override { return false; } uint8_t nextVid() override { return 1; } bool saveRecord(const visit::Record &) override { return true; } void clearRecord() override {}
      bool memOk() override { return true; } bool memLow() override { return false; } int minute() override { return 600; } int bedMin() override { return 1230; } } p;
    memcpy(e.coolId, id, 6); e.coolUntil = (1000 + visit::COOL_MS) | 1;
    e.step(1000 + 30 * 60000, r, p); const bool due1 = e.askDue && !e.coolUntil;
    e.step(1000u + 0x80000000u + 40 * 60000, r, p); const bool due2 = e.askDue && !e.coolUntil;      // 24.9 days later
    if (!due1 || !due2) bad += fmt("deadlines after 24.9 days: due %lld then %lld; ", due1, due2); }
  // the camera's tour of his empty house ends 2.5 s before his door opens for him, and the view waits at the door spot;
  // also when that moment falls just across 2^32 ms of his door's clock (the end of the tour is then on the other side).
  // His house alone, started away (as after a restart), told 20 s ahead when his door will open
  for (uint32_t past : { 100000u, 1000u, 2000u }) {                         // (his door opens this long after his clock crosses 2^32: 100 s, the tour ends after it too)
    Show &S = homes[3].show; S.hs.guestRelease(); S = Show{}; S.gapS = 100000; const uint32_t at = past, t0 = at - 60000;
    S.begin(91, t0); S.hs.days = 39; S.hs.bedMin = 20 * 60 + 30; S.hs.wakeMin = 7 * 60; S.hs.minute = 600; S.tripBoot(t0);
    int frames = 0, wrong = 0; bool told = false;
    for (uint32_t now = t0; (int32_t)(now - at) < -40; now += 33) {
      if (!told && (int32_t)(at - now) <= 20000) told = S.tripHome(now, at);
      S.step(now); if (told && (int32_t)(now - at) >= -2400) { frames++; wrong += S.hs.tourStop != -1; }
    }
    if (!told || frames < 60 || wrong) { bad += fmt("his door %lld ms after his clock crosses 2^32: the tour still on in %lld of %lld frames before it; ", (long long)past, wrong, frames); break; }
  }
  report("visit_timers", bad.empty(), bad.empty() ? "the host's grace, old deadlines, the tour's end across 2^32" : bad);
}
// bedtime (20:30 on both doors here). The rules of visit.h, at the real speed of the clock:
//   - away: the guest's door calls him home 5 minutes before its bedtime. Not at 6 minutes; at 5, at once
//   - hosting: the host sees him off in order 10 minutes before its own bedtime. Not at 11; at 10, at once
// (the clock is set late during the visit, as on the door's page: with a steady clock the rules at the ask keep every
// visit a quarter of an hour clear of bedtime, so this is the only way to reach these two). `at`: minutes to bed from
// the next full minute on, one more until then
static std::string bedRule(uint32_t seed, int who, int at, std::string &fig) {
  V v = pairUp(seed); v.rate = 1; v.ask(0, 1);
  if (!v.until("B:h_host", 120000)) return "he never arrived";
  v.run(v.s.t + 10000); const int bed = homes[who].show.hs.bedMin;
  const int64_t tb = (v.s.t / 60000 + 1) * 60000; homes[who].minute0 = bed - at - 1 - (int)(v.s.t / 60000);
  while (v.s.t < tb) { v.run(v.s.t + 10);
    if (homes[0].eng.st != visit::Engine::G_AWAY || homes[1].eng.st != visit::Engine::H_HOST) return fmt("the visit ended %lld minutes before bedtime (%lld ms before the next minute)", at + 1, tb - v.s.t); }
  const char *key = who ? "B:h_leave" : "A:g_recall";
  if (!v.until(key, 1500)) return fmt("%lld minutes before bedtime: still there 1.5 s later", at);
  const int64_t took = v.at(key) - tb; const uint8_t why = homes[who].eng.lastWhy;
  if (why != visit::Engine::W_BED) return fmt("%lld minutes before bedtime: ended as '", at) + WHYN[why] + "'";
  if (!v.until("A:idle", 120000)) return "he never came home";
  const int64_t home = v.s.t - tb; v.run(v.s.t + 30000);
  if (!v.atHome(0) || !v.atHome(1)) return v.ledger(20000);
  while (v.minuteOf(who) != bed) v.run(v.s.t + 1000);                     // past his bedtime: the ledger looks at that minute
  v.run(v.s.t + 70000); const std::string e = v.ledger(20000, false); if (!e.empty()) return e;
  fig = fmt(who ? "the host's bedtime in %lld min: seen off after %lld ms, he is home after %lld ms" : "the guest's bedtime in %lld min: called home after %lld ms, home after %lld ms", at, took, home);
  return "";
}
//   - asking: a door asks only when the stay (2 to 4 minutes) and a quarter of an hour fit before its bedtime; by hand,
//     19 minutes before it, it asks and goes (16: visit_decline). A host says yes only to a stay of at least a minute
//     that ends a quarter of an hour before its own bedtime: 16 minutes before, a stay of 60 s; 15, no. The clock stands
static std::string bedAsk(uint32_t seed, int gTo, int hTo, std::string &fig) {
  V v = pairUp(seed); homes[0].minute0 = homes[0].show.hs.bedMin - gTo; homes[1].minute0 = homes[1].show.hs.bedMin - hTo; v.run(v.s.t + 200); v.ask(0, 1);   // (the houses read the clock first)
  v.run(v.s.t + 60000); if (homes[0].eng.away() || homes[1].eng.hosting()) v.until("A:idle", 420000); v.run(v.s.t + 20000);
  const visit::Engine &A = homes[0].eng, &B = homes[1].eng; const std::string e = v.ledger(20000); if (!e.empty()) return e;
  const char *g = gTo == 19 ? "the guest 19 minutes before bedtime" : hTo == 16 ? "the host 16 minutes before bedtime" : "the host 15 minutes before bedtime";
  if (hTo == 15) return A.nAsked != 1 || A.nWent || B.nHosted || A.lastWhy != visit::Engine::W_NO ? std::string(g) + ": he went, or it did not end on a plain no" : "";
  const int64_t stayed = v.at("B:h_leave") - v.at("B:h_host");
  if (A.nWent != 1 || B.nHosted != 1 || A.lastWhy || B.lastWhy) return std::string(g) + ": no whole visit (" + WHYN[A.lastWhy] + ", " + WHYN[B.lastWhy] + ")";
  // (and the guest's door takes the host's shorter stay as its own: MAX_AWAY and his record are counted from it)
  if (hTo == 16 && (B.stay != 6 || A.stay != 6 || stayed < 60000 || stayed > 63000)) return std::string(g) + fmt(": a stay of %lld s (the guest's door: %lld s), %lld ms in (60 s)", B.stay * 10, A.stay * 10, stayed);
  if (hTo == 16) fig += fmt("; 16 minutes before the host's bedtime: a stay of %lld ms", stayed);
  return "";
}
// The night: the clock runs 20 times as fast from 18:00, and visits start by themselves. One visit happens (19:11 to
// 20:16 by the door's clock, it ends by its stay); the next ask would fall after bedtime, and through the night nobody
// asks, goes or is away. (Ten clock minutes are 30 s here, less than a see-off and the walk home: the bedtime rules are
// tried at the real speed, above)
static void scNight() {
  std::string bad, fig;
  { V v(200); v.s.add('A'); v.s.add('B', 0, true); v.s.cm = near30; v.n = 2; v.rate = 20; v.natural = true;
    for (int i = 0; i < 2; i++) { v.s.d[i].r.me.caps |= C_VISIT; homes[i].nvs = Nvs{}; homes[i].port.mem = true; homes[i].port.low = homes[i].port.failSave = false; homes[i].minute0 = 18 * 60; homes[i].eng.on = true; v.start(i, false); }
    v.run(540000); int went = 0; for (int i = 0; i < 2; i++) went += homes[i].eng.nWent;      // 18:00 to 21:00
    const size_t l0 = v.log.size(); v.run(1800000); int went2 = -went, asked2 = 0; for (int i = 0; i < 2; i++) went2 += homes[i].eng.nWent;       // to 04:00
    for (size_t k = l0; k < v.log.size(); k++) asked2 += v.log[k].find(": g_park") != std::string::npos || v.log[k].find(": h_oked") != std::string::npos;
    const std::string e = v.ledger(20000, false);
    bool asleep = true; for (int i = 0; i < 2; i++) asleep = asleep && homes[i].eng.idle() && !homes[i].nvs.has && homes[i].show.trip == Show::T_NONE;
    if (!e.empty() || !asleep || went < 1 || went2 || asked2) bad += "the night: " + (e.empty() ? fmt("%lld visits before 21:00, %lld set off or said yes and %lld visits in the night, everyone at home at night %lld", went, asked2, went2, asleep) : e) + "; ";
    else fig = fmt("%lld visits in the evening, none in the night", went); }
  for (int who = 0; who < 2; who++) { std::string f; const std::string e = bedRule(230 + (uint32_t)who, who, who ? 10 : 5, f); if (!e.empty()) bad += e + "; "; else fig += "; " + f; }
  { std::string f; std::string e = bedAsk(232, 19, 600, f); if (e.empty()) e = bedAsk(233, 600, 16, fig); if (e.empty()) e = bedAsk(234, 600, 15, f); if (!e.empty()) bad += e + "; "; }
  report("visit_night", bad.empty(), bad.empty() ? fig : bad);
}
// the doors' clocks cross 2^31 and 2^32 ms (24.9 and 49.7 days after they were plugged in) at any moment of a visit: the
// guest's clock, the host's, or both at once (1 ms apart). The visit must go exactly as one with clocks that cross
// nothing: it ends normally (wholeVisit), and the doors open TRAVEL after the other has shut as in visit_accept. The
// crossing every second while he asks, walks and is on his way over, and from just before the see-off until his door's
// last word is off air; every 10 s while he is away. And a visit that starts by itself: the first ask 2 to 5 minutes
// after the friend came near, with the clock crossing 2^32 in that time
static void scWrap() {
  V ref = pairUp(210); const int64_t t0 = ref.s.t; const std::string e0 = wholeVisit(ref);
  const int64_t walk = ref.at("A:g_walk") - t0, commit = ref.at("A:g_away") - t0, in = ref.at("B:h_host") - t0, leave = ref.at("B:h_leave") - t0, idle = ref.at("A:idle") - t0, end = idle + visit::FINAL_KEEP + 2000;
  std::string bad = e0.empty() ? "" : "with clocks that cross nothing: " + e0; int n = 0, nBad = 0; int64_t dMax = 0, d2Max = 0;
  for (int who = 0; who < 3 && bad.empty(); who++) for (int64_t edge : { 0x80000000LL, 0x100000000LL })
    for (int64_t x = 500; x <= end; x += (x < in + 2000 || x >= leave - 4000) ? 1000 : 10000) {
      const int64_t b = edge - t0 - x, o = 0x20000000LL + 777;
      V v = pairUp(210, who == 1 ? o : b, who == 0 ? o : b + 1); std::string e = v.s.t != t0 ? "the pair settled at another time" : wholeVisit(v);
      const int64_t d = v.doorHost[1] - (v.doorOut[0] + visit::TRAVEL), d2 = v.doorBack[0] - (v.hostShut[1] + visit::TRAVEL); n++;
      if (e.empty() && (d < -40 || d > 140 || d2 < -40 || d2 > 140)) e = fmt("doors %lld and %lld ms off", d, d2);
      if (e.empty()) { if (llabs(d) > llabs(dMax)) dMax = d; if (llabs(d2) > llabs(d2Max)) d2Max = d2; }
      else if (!nBad++) bad = std::string(who == 0 ? "the guest's clock" : who == 1 ? "the host's clock" : "both clocks") + fmt(" crosses 2^%lld %lld ms after the ask (", edge == 0x80000000LL ? 31 : 32, x) +
                             (x < walk ? "while he asks" : x < commit ? "while he walks" : x < in ? "on his way over" : x < leave ? "while he is away" : x < idle ? "while he comes home" : "after he is home") + "): " + e;
    }
  if (nBad > 1) bad += fmt(" (and %lld more)", nBad - 1);
  for (int who = 0; who < 2 && bad.empty(); who++) {
    V v(211); v.s.add('A'); v.s.add('B', 0, true); v.s.cm = near30; v.n = 2; v.natural = true; v.s.d[who].base = 0x100000000LL - 90000; v.s.d[1 - who].base = 0x20000000LL + 777;
    for (int i = 0; i < 2; i++) { v.s.d[i].r.me.caps |= C_VISIT; homes[i].nvs = Nvs{}; homes[i].port.mem = true; homes[i].port.low = homes[i].port.failSave = false; homes[i].minute0 = 600; homes[i].eng.on = true; v.start(i, false); }
    int64_t nearT = -1, askT = -1;
    while (v.s.t < 400000 && askT < 0) { v.run(v.s.t + 100); if (nearT < 0 && homes[who].eng.nearSince[0]) nearT = v.s.t; if (!homes[0].eng.idle() || !homes[1].eng.idle()) askT = v.s.t; }
    if (nearT < 0 || askT < 0 || askT - nearT < 119000 || askT - nearT > 301000) bad = std::string(who ? "the host's" : "the guest's") + fmt(" clock crosses 2^32 before the first ask: near at %lld ms, a visit begun at %lld (2 to 5 minutes)", nearT, askT);
  }
  report("visit_wrap", bad.empty(), bad.empty() ? fmt("%lld visits, either clock or both across 2^31 and 2^32 ms at every stage; doors %lld and %lld ms off at most; a first ask across 2^32", n, dMax, d2Max) : bad);
}
static void scClock() {                                                      // clocks 60 parts in a million fast and slow
  V v = pairUp(220, 0, 99999, 60, -60); const std::string e = wholeVisit(v);
  const int64_t d = v.doorHost[1] - (v.doorOut[0] + visit::TRAVEL);
  report("visit_clock", e.empty() && d >= -40 && d <= 140, e.empty() ? fmt("host's door %lld ms from the guest's shut + TRAVEL", d) : e);
}

// ---- the rules and timers of section 7, each pinned directly. The limits are the section 7 table's own numbers, written
// out (not visit::ASK_WAIT and so on), so that a changed constant fails here, with a lower bound as well as an upper one.
// Times come from the engines' own state changes (V::first, to 10 ms) and from when a door last heard the other by
// radio (V::heardAt), so the windows can be tight.
//
// a door's hello carries this section in place of its own (a host stuck in a phase, or a phase it does not know)
static void forge(Door &D, const uint8_t *other, uint8_t vid, uint8_t phase) {
  const int base = HLEN_HELLO + D.tx[O_NPAIRS] * PLEN; uint8_t *t = D.tx + base; t[0] = SEC_VISIT; t[1] = VIS_LEN;
  visit::Sec x; memcpy(x.other, other, 6); x.vid = vid; x.phase = phase; x.who = 1; x.at = 0; x.n = 12; visit::put(x, t + 2); D.txN = base + TAIL_MAX;
}
static uint8_t *sectionOf(Door &D) { const int base = HLEN_HELLO + D.tx[O_NPAIRS] * PLEN; return D.txN >= base + TAIL_MAX ? D.tx + base + 2 : nullptr; }
static int64_t since(const V &v, const char *a, const char *b) { const int64_t x = v.at(a), y = v.at(b); return x < 0 || y < 0 ? -1 : y - x; }
static bool within(int64_t t, int64_t want, int64_t lo = 20, int64_t hi = 40) { return t >= want - lo && t <= want + hi; }
// the end of a made case: everything back to normal, then the ledger (and, if `stayed`, nobody went)
static std::string calm(V &v, int64_t unseenMax, bool stayed) {
  v.s.patch = nullptr; v.s.cut = nullptr;
  for (int i = 0; i < v.n; i++) { if (!v.s.d[i].plugged) v.plug(i); homes[i].eng.on = true; homes[i].port.stall = homes[i].port.stallGo = homes[i].port.stallRecall = homes[i].port.stallSeeOff = false; }
  if (homes[0].eng.away() || homes[1].eng.guestIn()) v.until("A:idle", 420000);
  v.run(v.s.t + 200000); const std::string e = v.ledger(unseenMax);
  if (e.empty() && stayed && (homes[0].eng.nWent || homes[1].eng.nHosted)) return "he went all the same";
  return e;
}

// before he leaves (section 7, ASKING to WALKING; OKED and READY at the host's): each deadline, and each way the visit
// is called off, with who says what. Any abort before the commit means he walks back in: the ledger allows him 1 s
// out of sight in those cases, and he must not have gone (nWent, nHosted 0)
static void scAskTimers() {
  std::string bad, fig; using E = visit::Engine;
  auto chk = [&](const char *what, bool ok, const std::string &got) { fig += std::string(what) + ": " + got + "; "; if (!ok) bad += std::string(what) + ": " + got + "; "; };
  auto end = [&](V &v, const char *what, int64_t unseenMax, bool stayed) { const std::string e = calm(v, unseenMax, stayed); if (!e.empty()) bad += std::string(what) + ": " + e + "; "; };
  const uint8_t *idA = nullptr;
  { V v = pairUp(301); v.ask(0, 1);                                          // ASK_WAIT: the ASK is never heard, nor anything back
    if (v.until("A:g_ask", 150000)) { v.s.cut = [](int, int, int64_t) { return true; }; v.until("A:idle", 30000); const int64_t t = since(v, "A:g_ask", "A:idle");
      chk("ask unanswered", within(t, 6000) && homes[0].eng.lastWhy == E::W_TIMEOUT && v.at("B:h_oked") < 0, fmt("A gave up %lld ms after ASK as ", t) + WHYN[homes[0].eng.lastWhy]);
      end(v, "ask unanswered", 1000, true); } else bad += "ask unanswered: never asked; "; }
  { V v = pairUp(302); v.ask(0, 1);                                          // OK_SILENT, the guest's side: the host unplugged after its OK
    if (v.until("A:g_wait", 150000)) { v.unplug(1); v.until("A:idle", 30000); const int64_t t = v.at("A:idle") - v.heardAt[0][1];
      chk("host gone after OK", within(t, 8000) && homes[0].eng.lastWhy == E::W_SILENT, fmt("A gave up %lld ms after it last heard B as ", t) + WHYN[homes[0].eng.lastWhy]);
      end(v, "host gone after OK", 1000, true); } else bad += "host gone after OK: never OKed; "; }
  { V v = pairUp(303); homes[1].port.stall = true; v.ask(0, 1);              // OK_SILENT, the host's side (its house stalls, so it is still OKED)
    if (v.until("B:h_oked", 150000)) { v.unplug(0); v.until("B:idle", 30000); const int64_t t = v.at("B:idle") - v.heardAt[1][0];
      chk("guest gone after OK", within(t, 8000) && homes[1].eng.lastWhy == E::W_SILENT, fmt("B gave up %lld ms after it last heard A as ", t) + WHYN[homes[1].eng.lastWhy]);
      end(v, "guest gone after OK", 1000, true); } else bad += "guest gone after OK: never OKed; "; }
  { V v = pairUp(304); v.ask(0, 1);                                          // HOST_SILENT in READY: the guest's door unplugged as the host gets to the window
    if (v.until("B:h_ready", 150000)) { v.unplug(0); v.until("B:idle", 60000); const int64_t t = v.at("B:idle") - v.heardAt[1][0];
      chk("guest gone at READY", within(t, 25000) && homes[1].eng.lastWhy == E::W_SILENT, fmt("B gave up %lld ms after it last heard A as ", t) + WHYN[homes[1].eng.lastWhy]);
      end(v, "guest gone at READY", 1000, true); } else bad += "guest gone at READY: never ready; "; }
  { V v = pairUp(305); homes[1].port.stall = true; v.ask(0, 1);              // PARK_MAX: the host's house never gets to the window; its NO ends the guest's wait
    if (v.until("B:h_oked", 150000)) { v.until("B:idle", 60000); v.until("A:idle", 5000); const int64_t t = since(v, "B:h_oked", "B:idle"), g = since(v, "B:idle", "A:idle");
      chk("host never ready", within(t, 20000) && homes[1].eng.lastWhy == E::W_TIMEOUT && g >= 0 && g <= 1500 && homes[0].eng.lastWhy == E::W_NO,
          fmt("B gave up %lld ms after OK as ", t) + WHYN[homes[1].eng.lastWhy] + fmt(", A %lld ms later as ", g) + WHYN[homes[0].eng.lastWhy]);
      end(v, "host never ready", 1000, true); } else bad += "host never ready: never OKed; "; }
  { V v = pairUp(306); homes[1].port.stall = true; v.ask(0, 1);              // READY_WAIT: a host that says OK for ever (never READY, never NO)
    if (v.until("A:g_wait", 150000)) { idA = v.id(0); const uint8_t vid = homes[0].eng.vid; v.s.patch = [idA, vid](Door &D) { if (D.L == 'B') forge(D, idA, vid, visit::P_OK); };
      v.until("A:idle", 60000); const int64_t t = since(v, "A:g_wait", "A:idle");
      chk("OK for ever", within(t, 25000) && homes[0].eng.lastWhy == E::W_TIMEOUT, fmt("A gave up %lld ms after OK as ", t) + WHYN[homes[0].eng.lastWhy]);
      end(v, "OK for ever", 1000, true); } else bad += "OK for ever: never OKed; "; }
  { V v = pairUp(307); homes[0].port.stallGo = true; v.ask(0, 1);            // WALK_MAX: his house never gets to the glass, and the host says READY for ever
    if (v.until("A:g_walk", 150000)) { idA = v.id(0); const uint8_t vid = homes[0].eng.vid; v.s.patch = [idA, vid](Door &D) { if (D.L == 'B') forge(D, idA, vid, visit::P_READY); };
      v.until("A:idle", 60000); const int64_t t = since(v, "A:g_walk", "A:idle");
      chk("walk never ends", within(t, 30000) && homes[0].eng.lastWhy == E::W_TIMEOUT && !homes[0].eng.nWent, fmt("A gave up %lld ms into the walk as ", t) + WHYN[homes[0].eng.lastWhy]);
      end(v, "walk never ends", 1000, true); } else bad += "walk never ends: never set off; "; }
  { V v = pairUp(313); v.ask(0, 1);                                          // visits off at his own door while he runs to the window: he never asks
    if (v.until("A:g_park", 150000)) { homes[0].eng.on = false; v.until("A:idle", 30000); const int64_t t = since(v, "A:g_park", "A:idle");
      chk("off before he asks", homes[0].eng.nAsked == 0 && homes[0].eng.lastWhy == E::W_OFF && t >= 0 && t <= 30, fmt("A asked %lld times, gave up %lld ms after it set off as ", homes[0].eng.nAsked, t) + WHYN[homes[0].eng.lastWhy]);
      end(v, "off before he asks", 1000, true); } else bad += "off before he asks: never set off; "; }
  { V v = pairUp(318); v.ask(0, 1);                                          // the pair no longer near (his door's row) while he runs to the window: he never asks
    if (v.until("A:g_park", 150000)) { const int k = v.s.row(0, 1); const int64_t t0 = v.s.t;
      while (v.s.t - t0 < 30000 && !homes[0].eng.idle()) { v.s.d[0].r.p[k].agreed = false; v.run(v.s.t + 1); }
      const int64_t t = v.s.t - t0; v.run(v.s.t + 1000);
      chk("far before he asks", homes[0].eng.nAsked == 0 && homes[0].eng.lastWhy == E::W_FAR && t <= 30, fmt("A asked %lld times, gave up %lld ms after it set off as ", homes[0].eng.nAsked, t) + WHYN[homes[0].eng.lastWhy]);
      end(v, "far before he asks", 1000, true); } else bad += "far before he asks: never set off; "; }
  for (int at = 0; at < 2; at++) {                                           // ABSENT at the host's: the guest's hellos stop naming the visit, while OKED and in READY
    const char *what = at ? "guest forgets at READY" : "guest forgets at OKED"; V v = pairUp(314 + (uint32_t)at); homes[1].port.stall = !at; v.ask(0, 1);
    if (!v.until(at ? "B:h_ready" : "B:h_oked", 150000)) { bad += std::string(what) + ": never got there; "; continue; }
    if (at) homes[0].port.stallGo = true;                                    // (so the guest stays at the window, saying nothing new)
    v.s.patch = [](Door &D) { if (D.L == 'A') { const int base = HLEN_HELLO + D.tx[O_NPAIRS] * PLEN; if (D.txN > base) D.txN = base; } };
    const int k = v.s.row(1, 0); uint32_t got = v.s.d[1].r.p[k].got; int bare = 0; const int64_t t0 = v.s.t;
    while (v.s.t - t0 < 20000 && v.at("B:idle") < 0) { v.run(v.s.t + 10); const Peer &q = v.s.d[1].r.p[k]; if (q.got != got) { if (!q.visOn) bare += (int)(q.got - got); got = q.got; } }
    v.s.patch = nullptr; homes[0].port.stallGo = false;
    chk(what, v.at("B:idle") >= 0 && bare == 2 && homes[1].eng.lastWhy == E::W_GONE, fmt("B gave up after %lld hellos without the section, as ", bare) + WHYN[homes[1].eng.lastWhy]);
    end(v, what, 1000, true);
  }
  { V v = pairUp(312); homes[1].port.stall = true; v.ask(0, 1);              // ABSENT while he waits: the host's hellos stop naming the visit; DROP after the second of them
    if (v.until("A:g_wait", 150000)) { v.s.patch = [](Door &D) { if (D.L == 'B') { const int base = HLEN_HELLO + D.tx[O_NPAIRS] * PLEN; if (D.txN > base) D.txN = base; } };
      const int k = v.s.row(0, 1); uint32_t got = v.s.d[0].r.p[k].got; int bare = 0; const int64_t t0 = v.s.t;
      while (v.s.t - t0 < 20000 && v.at("A:idle") < 0) { v.run(v.s.t + 10); const Peer &q = v.s.d[0].r.p[k]; if (q.got != got) { if (!q.visOn) bare += (int)(q.got - got); got = q.got; } }
      v.s.patch = nullptr;
      chk("host forgets while he waits", v.at("A:idle") >= 0 && bare == 2 && homes[0].eng.lastWhy == E::W_GONE, fmt("A gave up after %lld hellos without the section, as ", bare) + WHYN[homes[0].eng.lastWhy]);
      end(v, "host forgets while he waits", 1000, true); } else bad += "host forgets while he waits: never OKed; "; }
  for (int who = 0; who < 2; who++) {                                        // the other door names another door (it is busy with a visit there): off at once, as "busy" (not 2 hellos later as "gone")
    const char *what = who ? "the host busy elsewhere while he waits" : "the guest busy elsewhere while the host is OKED"; V v = pairUp(316 + (uint32_t)who); homes[1].port.stall = true; v.ask(0, 1);
    if (!v.until("A:g_wait", 150000)) { bad += std::string(what) + ": never OKed; "; continue; }
    static char from; from = who ? 'B' : 'A';
    v.s.patch = [](Door &D) { uint8_t *x = D.L == from ? sectionOf(D) : nullptr; if (x) x[5] ^= 0x40; };
    const int me = who ? 0 : 1, k = v.s.row(me, 1 - me); const uint32_t got = v.s.d[me].r.p[k].got; const int64_t t0 = v.s.t;
    while (v.s.t - t0 < 20000 && homes[me].eng.st != E::IDLE) v.run(v.s.t + 10);
    const int n = (int)(v.s.d[me].r.p[k].got - got); v.s.patch = nullptr; const uint8_t why = homes[me].eng.lastWhy;
    chk(what, homes[me].eng.idle() && n <= 2 && why == E::W_BUSY, fmt("%c gave up after %lld hellos, as ", 'A' + me, n) + WHYN[why]);
    end(v, what, 1000, true);
  }
  { V v = pairUp(308); v.ask(0, 1);                                          // OUT_WAIT: the guest's door never says OUT (it goes on saying ASK)
    if (v.until("A:g_walk", 150000)) { v.s.patch = [](Door &D) { uint8_t *x = D.L == 'A' ? sectionOf(D) : nullptr; if (x && x[7] == visit::P_OUT) x[7] = visit::P_ASK; };
      v.until("B:idle", 60000); const int64_t t = since(v, "B:h_ready", "B:idle"); v.s.patch = nullptr;
      chk("no OUT", within(t, 30000) && homes[1].eng.lastWhy == E::W_TIMEOUT && !homes[1].eng.nHosted, fmt("B gave up %lld ms after READY as ", t) + WHYN[homes[1].eng.lastWhy]);
      end(v, "no OUT", 60000, false); } else bad += "no OUT: never set off; "; }
  { V v = pairUp(309); homes[1].port.stall = true; v.ask(0, 1);              // DROP while the host is OKED: the host lets go at once
    if (v.until("A:g_wait", 150000)) { const int64_t t0 = v.s.t; homes[0].eng.on = false; v.until("B:idle", 10000); const int64_t g = v.at("A:idle") - t0, t = since(v, "A:idle", "B:idle");
      chk("DROP", g >= 0 && g <= 30 && homes[0].eng.lastWhy == E::W_OFF && t >= 0 && t <= 1500 && homes[1].eng.lastWhy == E::W_NO,
          fmt("A off after %lld ms as ", g) + WHYN[homes[0].eng.lastWhy] + fmt(", B %lld ms later as ", t) + WHYN[homes[1].eng.lastWhy]);
      end(v, "DROP", 1000, true); } else bad += "DROP: never OKed; "; }
  for (int who = 1; who >= 0; who--) {                                       // switched off 0.8 s into his walk, at the host's (NO) or at his own door
    V v = pairUp(310 + (uint32_t)who); v.ask(0, 1); const char *what = who ? "NO during his walk" : "off at his own door during his walk";
    if (!v.until("A:g_walk", 150000)) { bad += std::string(what) + ": never set off; "; continue; }
    v.run(v.s.t + 800); const int64_t t0 = v.s.t; homes[who].eng.on = false; v.until("A:idle", 10000); v.until("B:idle", 10000);
    const int64_t g = v.at("A:idle") - t0, h = v.at("B:idle") - t0;
    chk(what, g >= 0 && g <= (who ? 1000 : 30) && homes[0].eng.lastWhy == (who ? E::W_NO : E::W_OFF) && h >= 0 && h <= (who ? 30 : 1000) && homes[1].eng.lastWhy == (who ? E::W_OFF : E::W_NO),
        fmt("A gave up after %lld ms as ", g) + WHYN[homes[0].eng.lastWhy] + fmt(", B after %lld ms as ", h) + WHYN[homes[1].eng.lastWhy]);
    end(v, what, 1000, true);
  }
  report("visit_ask_timers", bad.empty(), bad.empty() ? fig : bad);
}

// while he is away: the guest's door's deadlines (G_SILENT, IN_WAIT, BOOT_WAIT, ABSENT hellos, MAX_AWAY, then
// RECALL_WAIT) and the host's (HOST_SILENT)
static void scAwayTimers() {
  std::string bad, fig; using E = visit::Engine;
  auto chk = [&](const char *what, bool ok, const std::string &got) { fig += std::string(what) + ": " + got + "; "; if (!ok) bad += std::string(what) + ": " + got + "; "; };
  auto end = [&](V &v, const char *what, int64_t unseenMax) { const std::string e = calm(v, unseenMax, false); if (!e.empty()) bad += std::string(what) + ": " + e + "; "; };
  auto arrive = [&](V &v, const char *what) { v.ask(0, 1); if (v.until("B:h_host", 150000)) { v.run(v.s.t + 10000); return true; } bad += std::string(what) + ": never arrived; "; return false; };
  { V v = pairUp(320);                                                       // G_SILENT, then RECALL_WAIT: the host unplugged for good while he is there
    if (arrive(v, "host unplugged")) { v.unplug(1); v.until("A:g_return", 120000);
      const int64_t t = v.at("A:g_recall") - v.heardAt[0][1], r = since(v, "A:g_recall", "A:g_return");
      chk("host unplugged", within(t, 20000) && homes[0].eng.lastWhy == E::W_SILENT && within(r, 32000), fmt("BACK %lld ms after A last heard B, ", t) + fmt("his door %lld ms after BACK, as ", r) + WHYN[homes[0].eng.lastWhy]);
      v.until("A:idle", 60000); end(v, "host unplugged", 75000); } }
  { V v = pairUp(321);                                                       // HOST_SILENT: the guest's door unplugged while he is at the host's
    if (arrive(v, "guest unplugged")) { v.unplug(0); v.until("B:h_leave", 60000); const int64_t t = v.at("B:h_leave") - v.heardAt[1][0], t1 = v.s.t;
      while (v.s.t - t1 < 10000 && v.seenAt(0, 1)) v.run(v.s.t + 10); const int64_t out = v.seenAt(0, 1) ? -1 : v.s.t - t1;
      chk("guest unplugged", within(t, 25000) && homes[1].eng.lastWhy == E::W_SILENT && out >= 0 && out <= 3550, fmt("B let him go %lld ms after it last heard A, as ", t) + WHYN[homes[1].eng.lastWhy] + fmt(", out of view %lld ms later", out));
      v.until("B:idle", 30000); v.run(v.s.t + 5000); end(v, "guest unplugged", 75000); } }
  { V v = pairUp(322);                                                       // IN_WAIT: the host takes him in but never says IN (READY instead)
    v.s.patch = [](Door &D) { uint8_t *x = D.L == 'B' ? sectionOf(D) : nullptr; if (x && x[7] == visit::P_IN) x[7] = visit::P_READY; };
    v.ask(0, 1); v.until("A:g_recall", 200000); const int64_t t = since(v, "A:g_away", "A:g_recall"); v.s.patch = nullptr;
    chk("never IN", within(t, 40000) && homes[0].eng.lastWhy == E::W_TIMEOUT, fmt("BACK %lld ms after he left, as ", t) + WHYN[homes[0].eng.lastWhy]);
    end(v, "never IN", 20000); }
  { V v = pairUp(323);                                                       // BOOT_WAIT: his door restarts with him away, and the host names the visit in a phase it does not know
    if (arrive(v, "restart, host unclear")) { const uint8_t *idA = v.id(0);
      v.s.patch = [idA](Door &D) { uint8_t *x = D.L == 'B' ? sectionOf(D) : nullptr; if (x && !memcmp(x, idA, 6) && x[7] == visit::P_IN) x[7] = 30; };
      v.reboot(0); const int64_t t0 = v.s.t; v.until("A:g_recall", 60000); const int64_t t = v.at("A:g_recall") - t0; v.s.patch = nullptr;
      chk("restart, host unclear", within(t, 20000) && homes[0].eng.lastWhy == E::W_BOOT, fmt("BACK %lld ms after the restart, as ", t) + WHYN[homes[0].eng.lastWhy]);
      end(v, "restart, host unclear", 20000); } }
  { V v = pairUp(324);                                                       // ABSENT: the host's hellos stop naming the visit; BACK after the second of them
    if (arrive(v, "host forgets")) { v.s.patch = [](Door &D) { if (D.L == 'B') { const int base = HLEN_HELLO + D.tx[O_NPAIRS] * PLEN; if (D.txN > base) D.txN = base; } };
      const int k = v.s.row(0, 1); uint32_t got = v.s.d[0].r.p[k].got; int bare = 0; const int64_t t0 = v.s.t;
      while (v.s.t - t0 < 20000 && v.at("A:g_recall") < 0) { v.run(v.s.t + 10); const Peer &q = v.s.d[0].r.p[k]; if (q.got != got) { if (!q.visOn) bare += (int)(q.got - got); got = q.got; } }
      v.s.patch = nullptr;
      chk("host forgets", v.at("A:g_recall") >= 0 && bare == 2 && homes[0].eng.lastWhy == E::W_GONE, fmt("BACK after %lld hellos without the section, as ", bare) + WHYN[homes[0].eng.lastWhy]);
      end(v, "host forgets", 20000); } }
  { V v = pairUp(325);                                                       // MAX_AWAY: a host that would keep him 42 minutes
    if (arrive(v, "kept too long")) { homes[1].eng.stay = 255; const int64_t want = (int64_t)homes[0].eng.stay * 10000 + 300000;
      v.until("A:g_recall", 1200000); const int64_t t = since(v, "A:g_away", "A:g_recall");
      chk("kept too long", t >= want && t <= want + 40 && homes[0].eng.lastWhy == E::W_LONG, fmt("BACK %lld ms after he left (stay + 5 min = ", t) + fmt("%lld), as ", want) + WHYN[homes[0].eng.lastWhy]);
      end(v, "kept too long", 20000); } }
  report("visit_away_timers", bad.empty(), bad.empty() ? fig : bad);
}

// S4: the host lets him go within 3.5 s of hearing BACK, counted from the first hello with BACK that reaches the host
// to the guest out of its view. Every third visit an orderly see-off is already under way when BACK comes (it must be
// made urgent). And when the house does not carry out the urgent order, the engine drops him 7 s later (2 x RELEASE_MAX);
// when it takes a see-off in order and never starts it, the engine makes it urgent 45 s later (LEAVE_MAX). BACK in the
// 0.4 s before the guest comes up: he never does, and the host still says SEEOFF (with its door's moment), not NO
static void scRelease() {
  std::string bad; int64_t worst = 0, worstO = 0, worstD = INT64_MIN, bestD = INT64_MAX; int n = 0, nO = 0;
  for (int k = 0; k < 9; k++) {
    V v = pairUp(330 + (uint32_t)k); v.ask(0, 1);
    if (!v.until("B:h_host", 120000)) { bad += fmt("seed %lld: never arrived; ", 330 + k); continue; }
    v.run(v.s.t + 14000 + k * 2450);
    const bool orderly = k % 3 == 2;
    if (orderly) { homes[1].eng.endNow(); if (!v.until("B:h_leave", 60000)) { bad += fmt("seed %lld: no orderly see-off; ", 330 + k); continue; } v.run(v.s.t + 300); }
    if (!v.seenAt(0, 1)) { bad += fmt("seed %lld: the guest was not in view when BACK was due; ", 330 + k); continue; }
    homes[0].eng.on = false; int64_t heard = -1; const int r = v.s.row(1, 0); const int64_t t0 = v.s.t;
    while (v.s.t - t0 < 60000 && v.seenAt(0, 1)) { v.run(v.s.t + 10); const Peer &q = v.s.d[1].r.p[r]; if (heard < 0 && q.visOn && q.vis[7] == visit::P_BACK) heard = v.s.t; }
    const int64_t took = heard < 0 || v.seenAt(0, 1) ? -1 : v.s.t - heard;
    if (took < 0 || took > 3550) bad += fmt(orderly ? "seed %lld (see-off under way): still in the host's house %lld ms after it heard BACK; " : "seed %lld: still in the host's house %lld ms after it heard BACK; ", 330 + k, took);
    if (orderly) { nO++; if (took > worstO) worstO = took; } else { n++; if (took > worst) worst = took; }
    const std::string e = calm(v, 20000, false); if (!e.empty()) bad += fmt("seed %lld: ", 330 + k) + e + "; ";
    // and his own door opens TRAVEL after the host's has shut behind him, as after a see-off in order (SEEOFF's moment)
    const int64_t d2 = v.doorBack[0] - (v.hostShut[1] + visit::TRAVEL); if (d2 > worstD) worstD = d2; if (d2 < bestD) bestD = d2;
    if (v.hostShut[1] < 0 || v.doorBack[0] < 0 || d2 < -40 || d2 > 140) bad += fmt("seed %lld: his own door %lld ms from the host's shut + TRAVEL; ", 330 + k, d2);
  }
  { V v = pairUp(339); v.ask(0, 1);                                         // the house takes the urgent order and does nothing
    if (v.until("B:h_host", 120000)) { v.run(v.s.t + 10000); homes[1].port.stallRecall = true; homes[0].eng.on = false; v.until("B:idle", 60000);
      const int64_t t = since(v, "B:h_leave", "B:idle");
      if (!within(t, 7000) || homes[1].eng.lastWhy != visit::Engine::W_HOUSE || v.seenAt(0, 1)) bad += fmt("the order not carried out: dropped %lld ms after it, as ", t) + WHYN[homes[1].eng.lastWhy] + (v.seenAt(0, 1) ? ", still in view; " : "; ");
      const std::string e = calm(v, 20000, false); if (!e.empty()) bad += "the order not carried out: " + e + "; "; }
    else bad += "the order not carried out: never arrived; "; }
  { V v = pairUp(338); v.ask(0, 1);                                         // LEAVE_MAX: the house takes the see-off in order and never starts it: urgent 45 s later
    if (v.until("B:h_host", 120000)) { v.run(v.s.t + 10000); homes[1].port.stallSeeOff = true; homes[1].eng.endNow(); v.until("B:h_leave", 60000); const int64_t t0 = v.s.t;
      while (v.s.t - t0 < 60000 && !homes[1].eng.urgent) v.run(v.s.t + 10); const int64_t t = homes[1].eng.urgent ? v.s.t - t0 : -1; homes[1].port.stallSeeOff = false;
      while (v.s.t - t0 < 70000 && v.seenAt(0, 1)) v.run(v.s.t + 10); const int64_t out = v.seenAt(0, 1) ? -1 : v.s.t - t0 - t;
      if (!within(t, 45000) || out < 0 || out > 3550) bad += fmt("a see-off that never starts: urgent %lld ms after it, out of view %lld ms later; ", t, out);
      const std::string e = calm(v, 20000, false); if (!e.empty()) bad += "a see-off that never starts: " + e + "; "; }
    else bad += "a see-off that never starts: never arrived; "; }
  { V v = pairUp(337); v.ask(0, 1);                                         // BACK in the moment before he comes up at the host's: he never does, and the host says SEEOFF
    if (v.until("B:h_host", 120000)) { homes[0].eng.on = false; int64_t seeoff = -1; const int64_t t0 = v.s.t;
      while (v.s.t - t0 < 15000 && seeoff < 0) { v.run(v.s.t + 10); if (homes[1].eng.mineOn && homes[1].eng.mine.phase == visit::P_SEEOFF) seeoff = v.s.t - t0; }
      const int up = v.guestFrames[1]; const std::string e = calm(v, 30000, false);      // (he went out, and comes straight home: 23 s out of sight)
      if (!e.empty() || seeoff < 0 || seeoff > 3550 || up) bad += "BACK before he came up: " + (e.empty() ? fmt("SEEOFF %lld ms after it, the guest shown on %lld frames", seeoff, up) : e) + "; "; }
    else bad += "BACK before he came up: never arrived; "; }
  report("visit_release", bad.empty(), bad.empty() ? fmt("out of the host's view %lld ms after it heard BACK at most (%lld visits), %lld ms with a see-off under way (%lld); dropped 7 s after an order not carried out", worst, n, worstO, nO)
                                                     + fmt("; his own door %lld to %lld ms from the host's shut + TRAVEL", bestD, worstD) : bad);
}

// S4, "the section gone": the guest's door loses its record and restarts while he is at the host's. His own door shows
// him at once (nothing can prevent that), so the host must let its copy go: ABSENT_MS (2 s) of hellos that do not name
// the visit, then the release. Run with the host's clock even and odd ("now | 1" timers). Not with the ledger's
// two-doors rule: he is on both doors until the host lets go, by the nature of the case
static void scAbsent() {
  std::string bad, fig;
  for (int64_t baseB : { 123456LL, 123457LL }) {
    V v = pairUp(340, 0, baseB); v.ask(0, 1);
    if (!v.until("B:h_host", 120000)) { bad += "never arrived; "; continue; }
    v.run(v.s.t + 10000); if (!v.seenAt(0, 1)) { bad += "the guest was not in view; "; continue; }
    homes[0].nvs.has = false; v.reboot(0); const int64_t t0 = v.s.t; int64_t bare = -1, order = -1;
    while (v.s.t - t0 < 60000 && v.seenAt(0, 1)) { v.run(v.s.t + 10);
      const int k = v.s.row(1, 0); if (bare < 0 && k >= 0 && v.s.d[1].r.p[k].lastAir != (uint32_t)0 && v.heardAt[1][0] > t0 && !v.s.d[1].r.p[k].visOn) bare = v.heardAt[1][0];
      if (order < 0 && homes[1].eng.st != visit::Engine::H_HOST) order = v.s.t; }
    const int64_t out = v.seenAt(0, 1) || order < 0 ? -1 : v.s.t - order; const uint8_t why = homes[1].eng.lastWhy; v.run(v.s.t + 60000);
    fig += fmt("base %lld: the order %lld ms after the first hello without the section, out of view %lld ms later; ", baseB, order - bare, out);
    if (bare < 0 || order < 0 || !within(order - bare, 2000, 10, 40) || out < 0 || out > 3550 || why != visit::Engine::W_GONE) bad += fmt("base %lld: the order %lld ms after the first bare hello, out of view %lld ms later, as ", baseB, order - bare, out) + WHYN[why] + "; ";
    else if (!v.allHome()) bad += fmt("base %lld: not everyone at home at the end; ", baseB);
  }
  report("visit_absent", bad.empty(), bad.empty() ? fig : bad);
}

// S2 where only the engine's own memory can keep it: the dead list, and the check at the come-up. guestFrames counts
// the frames on which the host showed a guest
static int s2Mode; static int64_t s2T;
static void scS2() {
  std::string bad, fig;
  // the host gives the visit up after he has set off (an update: let go, goodbye; or visits off and on again: NO), while
  // his door's hellos are not heard at the host's, so the host still holds his old ASK. Heard again until the host walks
  // out for him, then not for 40 s. Only the dead list stops the host from taking the same visit up again from that ASK
  for (int update = 1; update >= 0; update--) {
    const char *what = update ? "given up for an update" : "given up by NO"; V v = pairUp(350 + (uint32_t)update); v.ask(0, 1);
    if (!v.until("A:g_walk", 120000)) { bad += std::string(what) + ": never set off; "; continue; }
    s2Mode = 1; s2T = -1; v.s.cut = [](int f, int t, int64_t ts) { return f == 0 && t == 1 && (s2Mode == 1 || (s2Mode == 3 && ts < s2T)); };
    if (!v.until("A:g_away", 60000)) { bad += std::string(what) + ": never left; "; continue; }
    v.run(v.s.t + 300); const int64_t t0 = v.s.t; v.forget();
    if (update) { homes[1].eng.hardRelease(v.now(1), homes[1].port); v.s.bye(1, BYE_RESTART); v.s.d[1].mute = true; }
    else { homes[1].eng.on = false; v.run(v.s.t + 20); homes[1].eng.on = true; }
    while (v.s.t < t0 + 9000 && v.at("B:h_oked") < 0) v.run(v.s.t + 10);
    s2Mode = 2; if (update) { v.run(t0 + 8000 > v.s.t ? t0 + 8000 : v.s.t); v.s.d[1].mute = false; }
    while (v.s.t < t0 + 40000 && v.at("B:h_arrive") < 0) v.run(v.s.t + 10);
    if (v.at("B:h_arrive") >= 0) { s2T = v.s.t + 40000; s2Mode = 3; }
    v.run(t0 + 200000); v.s.cut = nullptr;
    const std::string e = v.ledger(75000);
    fig += std::string(what) + fmt(": B said OK again %lld, took him in %lld, showed a guest on %lld frames; ", v.at("B:h_oked") >= 0, homes[1].eng.nHosted, v.guestFrames[1]);
    if (!e.empty() || v.at("B:h_oked") >= 0 || homes[1].eng.nHosted || v.guestFrames[1]) bad += std::string(what) + ": " + (e.empty() ? fmt("B said OK again %lld, took him in %lld, showed a guest on %lld frames", v.at("B:h_oked") >= 0, homes[1].eng.nHosted, v.guestFrames[1]) : e) + "; ";
  }
  // the check at the come-up: the guest's door says BACK while the host walks out (his visits off 1.5 s after the host
  // set off: the host turns back as soon as it hears that, within a hello); visits switched off at the host's just then
  // (only the check at the shut looks at that); and the guest's door saying ASK again instead of OUT (a phase the walk
  // out lets pass, but the shut must not: he comes up only while it says OUT)
  for (int at = 0; at < 3; at++) {
    static const char *const W[] = { "BACK while the host walks out", "off at the host's while it walks out", "ASK again while the host walks out" };
    const char *what = W[at]; V v = pairUp(352 + (uint32_t)at); v.ask(0, 1);
    if (!v.until("B:h_arrive", 120000)) { bad += std::string(what) + ": never arrived; "; continue; }
    v.run(v.s.t + 1500);
    if (at == 2) v.s.patch = [](Door &D) { uint8_t *x = D.L == 'A' ? sectionOf(D) : nullptr; if (x && x[7] == visit::P_OUT) x[7] = visit::P_ASK; };
    else homes[at].eng.on = false;
    v.until("B:idle", 30000); const int64_t turn = since(v, "A:g_recall", "B:idle"); const uint8_t why = homes[1].eng.lastWhy;
    v.run(v.s.t + 90000); v.s.patch = nullptr; homes[at & 1].eng.on = true; v.run(v.s.t + 60000);
    const std::string e = v.ledger(75000);
    fig += std::string(what) + fmt(": B took him in %lld, showed a guest on %lld frames", v.at("B:h_host") >= 0, v.guestFrames[1]) + (at ? "" : fmt(", turned back %lld ms after BACK", turn)) + "; ";
    if (!e.empty() || v.at("B:h_host") >= 0 || homes[1].eng.nHosted || v.guestFrames[1] || why != visit::Engine::W_GONE || (at == 0 && (turn < 0 || turn > 1000)))
      bad += std::string(what) + ": " + (e.empty() ? fmt("B took him in %lld, showed a guest on %lld frames, turned back %lld ms after BACK as ", v.at("B:h_host") >= 0, v.guestFrames[1], turn) + WHYN[why] : e) + "; ";
  }
  report("visit_s2", bad.empty(), bad.empty() ? fig : bad);
}

// a word for another visit between the same two doors (a late hello, an old SEEOFF or NO still on air, a door that
// restarted and numbers again) is not a word for this one: every phase the engines act on is taken only with the visit's
// own number. The other door's section is given another number for a while, in each phase where it matters: OK while
// he asks (he must not go on waiting: ASK_WAIT ends it), SEEOFF and NO while he is away (he is called home by the ABSENT
// rule, and must not walk in while the host still shows him), OUT while the host is at the window (it must not walk out
// for him) and OUT in the last hello before the host's door shuts (it must not take him in). Each must end with
// everyone at home and the ledger clean
static void scVid() {
  std::string bad, fig; using E = visit::Engine;
  auto end = [&](V &v, const char *what, int64_t unseenMax) { const std::string e = calm(v, unseenMax, false); if (!e.empty()) bad += std::string(what) + ": " + e + "; "; };
  { V v = pairUp(360); v.ask(0, 1);                                           // OK with another number while he asks
    if (v.until("A:g_ask", 150000)) { v.s.patch = [](Door &D) { uint8_t *x = D.L == 'B' ? sectionOf(D) : nullptr; if (x && (x[7] == visit::P_OK || x[7] == visit::P_READY)) x[6]++; };
      v.until("A:idle", 30000); const int64_t t = since(v, "A:g_ask", "A:idle"); v.s.patch = nullptr;
      fig += fmt("OK for another visit: A gave up %lld ms after ASK; ", t);
      if (v.at("A:g_wait") >= 0 || !within(t, 6000) || homes[0].eng.lastWhy != E::W_TIMEOUT) bad += fmt("OK for another visit: A waited %lld, gave up %lld ms after ASK as ", v.at("A:g_wait") >= 0, t) + WHYN[homes[0].eng.lastWhy] + "; ";
      end(v, "OK for another visit", 1000); } else bad += "OK for another visit: never asked; "; }
  for (uint8_t ph : { visit::P_SEEOFF, visit::P_NO }) {                       // SEEOFF or NO with an older number while he is away
    const char *what = ph == visit::P_SEEOFF ? "SEEOFF for another visit" : "NO for another visit"; V v = pairUp(361 + ph); v.ask(0, 1);
    if (!v.until("B:h_host", 150000)) { bad += std::string(what) + ": never arrived; "; continue; }
    v.run(v.s.t + 10000); static uint8_t fph; fph = ph;
    v.s.patch = [](Door &D) { uint8_t *x = D.L == 'B' ? sectionOf(D) : nullptr; if (x) { x[6]--; x[7] = fph; radio::put32(x + 9, 0); } };
    v.forget(); v.run(v.s.t + 4000); v.s.patch = nullptr; const bool early = v.at("A:g_return") >= 0, recalled = v.at("A:g_recall") >= 0;
    v.until("A:idle", 120000); v.run(v.s.t + 30000);
    const std::string e = v.ledger(30000); fig += std::string(what) + fmt(": called home %lld, walked in during it %lld; ", recalled, early);
    if (!e.empty() || early || !recalled || homes[0].eng.lastWhy != E::W_GONE) bad += std::string(what) + ": " + (e.empty() ? fmt("called home %lld, walked in during it %lld, as ", recalled, early) + WHYN[homes[0].eng.lastWhy] : e) + "; ";
  }
  { V v = pairUp(364); v.ask(0, 1);                                           // OUT with another number while the host is at the window
    if (v.until("B:h_ready", 150000)) { v.s.patch = [](Door &D) { uint8_t *x = D.L == 'A' ? sectionOf(D) : nullptr; if (x && x[7] == visit::P_OUT) x[6]++; };
      v.until("B:idle", 60000); v.s.patch = nullptr; const uint8_t why = homes[1].eng.lastWhy;
      fig += std::string("OUT for another visit at READY: ended as ") + WHYN[why] + "; ";
      if (v.at("B:h_arrive") >= 0 || why != E::W_GONE) bad += fmt("OUT for another visit at READY: the host walked out %lld, ended as ", v.at("B:h_arrive") >= 0) + WHYN[why] + "; ";
      end(v, "OUT for another visit at READY", 20000); } else bad += "OUT for another visit at READY: never ready; "; }
  { int64_t shut = -1;                                                        // OUT with another number in the last hello before the host's door shuts
    { V v = pairUp(365); v.ask(0, 1); if (v.until("B:h_host", 150000)) shut = v.at("B:h_host"); }      // (the same run, to learn when that is)
    V v = pairUp(365); v.ask(0, 1); static int64_t from; static int nPatched; from = shut - 520; nPatched = 0;      // (hellos are built every 500 ms: one in that window)
    if (shut > 0 && v.until("B:h_arrive", 150000)) { v.s.patch = [&v](Door &D) { uint8_t *x = D.L == 'A' && v.s.t >= from && v.s.t < from + 500 ? sectionOf(D) : nullptr; if (x && x[7] == visit::P_OUT) { x[6]++; nPatched++; } };
      v.until("B:idle", 30000); v.s.patch = nullptr; const uint8_t why = homes[1].eng.lastWhy;
      fig += fmt("OUT for another visit at the shut (%lld hellos): B idle %lld ms after the shut was due, as ", nPatched, v.at("B:idle") - shut) + WHYN[why];
      if (homes[1].eng.nHosted || v.guestFrames[1] || why != E::W_GONE || !within(v.at("B:idle") - shut, 0, 40, 100))
        bad += fmt("OUT for another visit at the shut (%lld hellos): took him in %lld, showed him on %lld frames, B idle %lld ms after the shut, as ", nPatched, homes[1].eng.nHosted, v.guestFrames[1], v.at("B:idle") - shut) + WHYN[why] + "; ";
      end(v, "OUT for another visit at the shut", 30000); } else bad += "OUT for another visit at the shut: never arrived; "; }
  report("visit_vid", bad.empty(), bad.empty() ? fig : bad);
}
// an old ASK heard again (a hello held up somewhere, or replayed) after the host has ended that visit: it must not take
// it up again (S2, the dead list). After a whole visit (SEEOFF), after a hard release in the middle of it (an update),
// after a NO while it was waiting at the window, and after a whole visit with another ask since (that one ended by a NO
// at the window: the list must keep both). A's hellos say ASK for that visit again for 8 s. B must not say OK (the
// ledger's S2 rule) nor be a host again
static void scReplay() {
  std::string bad, fig;
  for (int k = 0; k < 4; k++) {
    static const char *const W[] = { "after a whole visit", "after a hard release", "after a NO at the window", "after a whole visit and another ask" };
    const char *what = W[k]; V v = pairUp(370 + (uint32_t)k); if (k == 2) homes[1].port.stall = true; v.ask(0, 1);
    if (!v.until(k == 2 ? "B:h_oked" : "B:h_host", 150000)) { bad += std::string(what) + ": never got there; "; continue; }
    const uint8_t vid = homes[0].eng.vid;
    if (k == 0 || k == 3) { if (!v.until("A:idle", 420000)) { bad += std::string(what) + ": he never came home; "; continue; } }
    if (k == 3) { v.run(v.s.t + 30000); v.forget(); homes[1].port.stall = true; v.ask(0, 1);
      if (!v.until("B:h_oked", 150000)) { bad += std::string(what) + ": never asked again; "; continue; } }
    else if (k == 1) { v.run(v.s.t + 10000); homes[1].eng.hardRelease(v.now(1), homes[1].port); }
    if (k >= 2) { v.run(v.s.t + 1000); homes[1].eng.on = false; v.run(v.s.t + 500); homes[1].eng.on = true; homes[1].port.stall = false; }
    v.until("A:idle", 120000); v.run(v.s.t + 30000);
    if (!homes[1].eng.idle() || homes[1].eng.mineOn) { bad += std::string(what) + ": the host was not idle and quiet before the replay; "; continue; }
    const uint8_t *idB = v.id(1); static uint8_t rv; rv = vid; v.forget();
    v.s.patch = [idB](Door &D) { if (D.L == 'A') forge(D, idB, rv, visit::P_ASK); };
    v.run(v.s.t + 8000); v.s.patch = nullptr; v.run(v.s.t + 60000);
    const std::string e = v.ledger(75000); fig += std::string(what) + fmt(": B took it up %lld; ", v.at("B:h_oked") >= 0);
    if (!e.empty() || v.at("B:h_oked") >= 0) bad += std::string(what) + ": " + (e.empty() ? std::string("B said OK again") : e) + "; ";
  }
  report("visit_replay", bad.empty(), bad.empty() ? fig : bad);
}
// the last words, and how long each stays on air (section 7): HOME 10 s, DROP and NO 3 s; SEEOFF until HOME is heard
// (within a hello or so), or 20 s when it is not (the guest's door deaf to the host from the see-off on). A word kept
// too short can be missed by the other door; one kept too long holds both doors back from the next visit
struct Said { int64_t on = -1, off = -1; };
// run `ms`, noting when door i first says phase ph and when it stops (to 10 ms)
static void sayWatch(V &v, int64_t ms, std::initializer_list<std::pair<int, uint8_t>> what, Said *out) {
  const int64_t end = v.s.t + ms;
  while (v.s.t < end) { v.run(v.s.t + 10); int k = 0;
    for (const auto &w : what) { const visit::Engine &e = homes[w.first].eng; const bool on = e.mineOn && e.mine.phase == w.second; Said &o = out[k++];
      if (o.on < 0 && on) o.on = v.s.t; else if (o.on >= 0 && o.off < 0 && !on) o.off = v.s.t; } }
}
static void scWords() {
  std::string bad, fig;
  auto chk = [&](const char *what, const Said &w, int64_t want, int64_t lo, int64_t hi) { const int64_t t = w.on < 0 || w.off < 0 ? -1 : w.off - w.on;
    fig += std::string(what) + fmt(" %lld ms; ", t); if (t < 0 || t < want - lo || t > want + hi) bad += std::string(what) + fmt(" on air %lld ms (%lld); ", t, want); };
  { V v = pairUp(390); v.ask(0, 1);                                         // a whole visit: SEEOFF until HOME is heard, then HOME for 10 s
    if (v.until("B:h_host", 150000)) { Said w[2]; sayWatch(v, 420000, { { 1, visit::P_SEEOFF }, { 0, visit::P_HOME } }, w);
      Said s = w[0]; if (w[1].on >= 0 && s.on >= 0) s.on = w[1].on;            // (SEEOFF from the moment HOME is said)
      chk("SEEOFF after HOME", s, 0, 0, 1500); chk("HOME", w[1], 10000, 20, 40);
      const std::string e = v.ledger(20000); if (!e.empty()) bad += "a whole visit: " + e + "; "; }
    else bad += "a whole visit: never arrived; "; }
  { V v = pairUp(391); v.ask(0, 1);                                         // HOME never heard at the host's: SEEOFF 20 s
    if (v.until("B:h_leave", 420000)) { v.s.cut = [](int f, int t, int64_t) { return f == 0 && t == 1 && homes[1].eng.mineOn && homes[1].eng.mine.phase == visit::P_SEEOFF; };
      Said w[1]; sayWatch(v, 60000, { { 1, visit::P_SEEOFF } }, w); v.s.cut = nullptr; chk("SEEOFF, HOME not heard", w[0], 20000, 20, 40);
      v.run(v.s.t + 30000); const std::string e = v.ledger(20000); if (!e.empty()) bad += "HOME not heard: " + e + "; "; }
    else bad += "HOME not heard: never seen off; "; }
  { V v = pairUp(393); v.ask(0, 1);                                         // asked by hand again as soon as he is home: not while HOME is still on air
    if (v.until("A:idle", 420000)) { v.forget(); v.ask(0, 1); const int64_t t0 = v.s.t; v.until("A:g_park", 90000); const int64_t t = v.at("A:g_park") - t0;
      fig += fmt("asked again at once: set off %lld ms later; ", t); if (t < 10000 - 40 || t > 30000) bad += fmt("asked again as soon as he was home: set off %lld ms later (after HOME's 10 s); ", t);
      v.run(v.s.t + 200000); if (homes[0].eng.away()) v.until("A:idle", 420000); v.run(v.s.t + 30000); const std::string e = v.ledger(20000); if (!e.empty()) bad += "asked again at once: " + e + "; "; }
    else bad += "asked again at once: he never came home; "; }
  { V v = pairUp(392); homes[1].eng.on = false; v.run(v.s.t + 200); v.ask(0, 1);      // a plain no: NO 3 s, then the guest's DROP 3 s
    Said w[2]; sayWatch(v, 60000, { { 1, visit::P_NO }, { 0, visit::P_DROP } }, w);
    chk("NO", w[0], 3000, 20, 40); chk("DROP", w[1], 3000, 20, 40);
    const std::string e = v.ledger(1000); if (!e.empty()) bad += "a plain no: " + e + "; "; }
  report("visit_words", bad.empty(), bad.empty() ? fig : bad);
}

// a radio goodbye (a door about to restart, update or switch its radio off) from the other door of the visit ends it
// within a radio step: while he waits at the window (DROP, no 8 s of silence first), while he walks to the glass (he
// turns back, rather than set off to a door that is going away), and at the host's when the goodbye is the guest's
// door's (S4: out of view within 3.5 s, not 25 s of silence later). A goodbye from a third door changes nothing
static void scBye() {
  std::string bad, fig; using E = visit::Engine;
  for (int at = 0; at < 2; at++) {                                           // the host's goodbye while he waits, and while he walks
    const char *what = at ? "the host's goodbye while he walks" : "the host's goodbye while he waits"; V v = pairUp(395 + (uint32_t)at);
    homes[at ? 0 : 1].port.stall = !at; homes[0].port.stallGo = at; v.ask(0, 1);
    if (!v.until(at ? "A:g_walk" : "A:g_wait", 150000)) { bad += std::string(what) + ": never got there; "; continue; }
    v.run(v.s.t + 500); const int64_t t0 = v.s.t; v.s.bye(1, BYE_RESTART); v.s.d[1].mute = true; v.until("A:idle", 20000);
    const int64_t t = v.at("A:idle") - t0; v.s.d[1].mute = false; homes[1].port.stall = homes[0].port.stallGo = false;
    fig += std::string(what) + fmt(": A gave up %lld ms after it, as ", t) + WHYN[homes[0].eng.lastWhy] + "; ";
    // (the radio drops the row as it hears the goodbye, and hands the goodbye itself on at its next step, within 0.5 s:
    // so while he waits, "far" may come first. Either ends it; the walk has no "far" and waits for the goodbye)
    const uint8_t w = homes[0].eng.lastWhy;
    if (t < 0 || t > 600 || !(w == E::W_BYE || (!at && w == E::W_FAR)) || homes[0].eng.nWent) bad += std::string(what) + fmt(": A gave up %lld ms after it, as ", t) + WHYN[homes[0].eng.lastWhy] + "; ";
    v.reboot(1); const std::string e = calm(v, 1000, true); if (!e.empty()) bad += std::string(what) + ": " + e + "; ";
  }
  { V v = pairUp(397); v.ask(0, 1);                                           // the guest's door says goodbye (an update) while he is at the host's
    if (v.until("B:h_host", 150000)) { v.run(v.s.t + 10000); const int64_t t0 = v.s.t; v.s.bye(0, BYE_RESTART); v.s.d[0].mute = true;
      while (v.s.t - t0 < 30000 && v.seenAt(0, 1)) v.run(v.s.t + 10); const int64_t out = v.seenAt(0, 1) ? -1 : v.s.t - t0; const uint8_t why = homes[1].eng.lastWhy;
      v.run(t0 + 20000); v.s.d[0].mute = false; v.reboot(0); v.until("A:idle", 120000); v.run(v.s.t + 40000);
      fig += fmt("the guest's goodbye at the host's: out of view %lld ms after it, as ", out) + WHYN[why];
      const std::string e = v.ledger(75000);
      if (!e.empty() || out < 0 || out > 3550 || why != E::W_BYE) bad += "the guest's goodbye at the host's: " + (e.empty() ? fmt("out of view %lld ms after it, as ", out) + WHYN[why] : e) + "; "; }
    else bad += "the guest's goodbye: never arrived; "; }
  { V v = trio(398); v.ask(0, 1);                                             // a third door's goodbye while he is away: he stays
    if (v.until("B:h_host", 150000)) { v.run(v.s.t + 10000); v.forget(); v.s.bye(2, BYE_RESTART); v.reboot(2); v.run(v.s.t + 5000);
      const bool kept = v.at("A:g_recall") < 0 && v.at("A:g_return") < 0 && v.at("B:h_leave") < 0; v.until("A:idle", 420000); v.run(v.s.t + 40000);
      const std::string e = v.ledger(20000);
      if (!e.empty() || !kept || homes[0].eng.lastWhy || homes[1].eng.lastWhy) bad += "a third door's goodbye: " + (e.empty() ? fmt("the visit kept %lld, ended as ", kept) + WHYN[homes[0].eng.lastWhy] + ", " + WHYN[homes[1].eng.lastWhy] : e) + "; "; }
    else bad += "a third door's goodbye: never arrived; "; }
  report("visit_bye", bad.empty(), bad.empty() ? fig : bad);
}

// near, before he leaves: the two radios agree that the pair is near at slightly different moments, so an ask can reach
// a host whose own row does not (yet, or any longer) say near. It must say a plain NO, never OK first. And the pair
// carried apart (still heard) while the host is on its way to the window: the visit is off on both sides, at least one
// of them by its own "far" rule (the guest at the window, the host before it is ready; the other then hears DROP or
// NO), and nobody goes
static void scNearRule() {
  std::string bad, fig; using E = visit::Engine;
  { V v = pairUp(400); v.ask(0, 1);                                         // the host's row not near at the ask
    const int64_t end = v.s.t + 150000; const int k = v.s.row(1, 0);
    while (v.s.t < end && (homes[0].eng.st == E::IDLE || homes[0].eng.st == E::G_PARK || homes[0].eng.st == E::G_ASK) && homes[1].eng.idle() && !homes[1].eng.mineOn) {
      if (homes[0].eng.st != E::IDLE) v.s.d[1].r.p[k].agreed = false; v.run(v.s.t + 1); }
    const uint8_t mine = homes[1].eng.mineOn ? homes[1].eng.mine.phase : 0; v.run(v.s.t + 30000); const std::string e = v.ledger(1000);
    fig += fmt("the host's row not near at the ask: its answer %lld, ", mine) + WHYN[homes[0].eng.lastWhy] + "; ";
    if (!e.empty() || mine != visit::P_NO || v.at("B:h_oked") >= 0 || homes[0].eng.lastWhy != E::W_NO)
      bad += "the host's row not near at the ask: " + (e.empty() ? fmt("its answer %lld, OKed %lld, the guest ended as ", mine, v.at("B:h_oked") >= 0) + WHYN[homes[0].eng.lastWhy] : e) + "; "; }
  { V v = pairUp(401); homes[1].port.stall = true; v.ask(0, 1);              // carried apart while the host is OKED and he waits at the window
    if (v.until("A:g_wait", 150000)) { v.s.cm = [](int, int, int64_t) { return 200; }; v.until("A:idle", 60000); v.until("B:idle", 60000);
      const uint8_t a = homes[0].eng.lastWhy, b = homes[1].eng.lastWhy; homes[1].port.stall = false; const std::string e = calm(v, 1000, true);
      fig += std::string("carried apart before he leaves: ") + WHYN[a] + ", " + WHYN[b];
      if (!e.empty() || (a != E::W_FAR && a != E::W_NO) || (b != E::W_FAR && b != E::W_NO) || (a != E::W_FAR && b != E::W_FAR))
        bad += "carried apart before he leaves: " + (e.empty() ? std::string("the guest ended as ") + WHYN[a] + ", the host as " + WHYN[b] : e) + "; "; }
    else bad += "carried apart before he leaves: never OKed; "; }
  report("visit_nearrule", bad.empty(), bad.empty() ? fig : bad);
}

// a last word for another door (NO, SEEOFF, HOME or DROP, kept a few seconds after a visit has ended) is not a visit:
// it must neither keep a door from asking nor make an ask fail as "busy" (one visit at a time counts the visits that
// are under way). B's hellos carry a NO (then a SEEOFF) to a third door whenever B has nothing of its own to say; A
// asks B by hand and must go
static void scFinalWord() {
  std::string bad, fig;
  for (uint8_t ph : { visit::P_NO, visit::P_SEEOFF }) {
    V v = pairUp(405 + ph); static uint8_t fph; fph = ph;
    v.s.patch = [](Door &D) { if (D.L != 'B' || sectionOf(D)) return; const uint8_t far[6] = { 2, 9, 9, 9, 9, 9 }; forge(D, far, 7, fph); };
    v.ask(0, 1); const bool went = v.until("A:g_away", 120000); v.s.patch = nullptr;
    if (went) v.until("A:idle", 420000); v.run(v.s.t + 30000); const std::string e = v.ledger(20000);
    const std::string what = std::string(ph == visit::P_NO ? "a NO" : "a SEEOFF") + " to another door on air"; fig += what + fmt(": he went %lld; ", went);
    if (!e.empty() || !went || homes[0].eng.lastWhy) bad += what + ": " + (e.empty() ? std::string("he did not go, ") + WHYN[homes[0].eng.lastWhy] : e) + "; ";
  }
  report("visit_finalword", bad.empty(), bad.empty() ? fig : bad);
}

// an event lost on its way from the house to the engine: the engine must still end the visit by itself. The guest's
// "he is home" (EV_HOME): a minute after his way home began, with his record cleared and HOME said, so his next visit can
// happen. The host's "my door has shut" (EV_SHUT): the house comes up alone a second later and walks in, and the engine,
// seeing it free, ends the visit (NO) then, within 5 s of the shut, rather than when the guest's door gives up on IN 40 s
// later
static uint8_t lostEv; static int lostAt;
static void scEvLost() {
  std::string bad, fig;
  auto drop = [](int i) { Show &S = homes[i].show; if (i != lostAt) return; int k = 0; for (int j = 0; j < S.evN; j++) if (S.evq[j].kind != lostEv) S.evq[k++] = S.evq[j]; S.evN = (uint8_t)k; };
  { V v = pairUp(380); lostEv = Show::EV_HOME; lostAt = 0; v.after = drop; v.ask(0, 1);
    if (!v.until("A:g_return", 420000)) bad += "EV_HOME lost: he never came home; ";
    else { v.until("A:idle", 90000); const int64_t t = since(v, "A:g_return", "A:idle"); v.after = nullptr; v.run(v.s.t + 30000);
      const std::string e = v.ledger(20000); fig += fmt("EV_HOME lost: ended %lld ms after his way home began; ", t);
      if (!e.empty() || !within(t, 60000, 20, 60) || homes[0].eng.mine.phase != visit::P_HOME) bad += "EV_HOME lost: " + (e.empty() ? fmt("ended %lld ms after his way home began (60 s), saying %lld", t, homes[0].eng.mine.phase) : e) + "; "; } }
  { V v = pairUp(381); lostEv = Show::EV_SHUT; lostAt = 1; v.after = drop; v.ask(0, 1);
    if (!v.until("B:h_arrive", 150000)) bad += "EV_SHUT lost: never arrived; ";
    else { int64_t shut = -1; const int64_t end = v.s.t + 30000; while (v.s.t < end && v.at("B:idle") < 0) { v.run(v.s.t + 10); if (shut < 0 && homes[1].show.trip == Show::H_SHUT) shut = v.s.t; }
      const int64_t t = shut < 0 || v.at("B:idle") < 0 ? -1 : v.at("B:idle") - shut; v.after = nullptr; const std::string e = calm(v, 30000, false);
      fig += fmt("EV_SHUT lost: the host ended it %lld ms after its door shut", t);
      if (!e.empty() || t < 0 || t > 5000 || homes[1].eng.nHosted || v.guestFrames[1]) bad += "EV_SHUT lost: " + (e.empty() ? fmt("the host ended it %lld ms after its door shut, took him in %lld", t, homes[1].eng.nHosted) : e) + "; "; } }
  report("visit_evlost", bad.empty(), bad.empty() ? fig : bad);
}

// other houses: the scenarios above all run in the same two houses. Here each pair has its own; one ask by hand ends in
// a whole visit that ends normally (his whole stay, no reason on either side) or in a plain "no", and the ledger holds
static void scSweep() {
  std::string bad; int n = 0, visits = 0;
  for (uint32_t seed = 3000; seed < 3040 && bad.empty(); seed++, n++) {
    V v(seed); v.hseed = seed * 2654435761u; v.s.add('A'); v.s.add('B', 0, true); v.s.cm = near30; v.n = 2;
    for (int i = 0; i < 2; i++) { v.s.d[i].r.me.caps |= C_VISIT; homes[i].nvs = Nvs{}; homes[i].port.mem = true; homes[i].port.low = homes[i].port.failSave = false; homes[i].minute0 = 600; homes[i].eng.on = true; v.start(i, false); }
    v.settle(0, 1); v.run(v.s.t + 200); v.ask(0, 1); v.run(v.s.t + 60000);
    if (homes[0].eng.nWent) { visits++;
      if (!v.until("A:idle", 420000)) { bad = fmt("seed %lld: he never came home", seed); break; }
      v.run(v.s.t + 30000); const visit::Engine &A = homes[0].eng, &B = homes[1].eng;
      if (A.lastWhy || B.lastWhy || A.nWent != 1 || B.nHosted != 1 || v.at("B:h_leave") - v.at("B:h_host") < (int64_t)B.stay * 10000) bad = fmt("seed %lld: not a whole visit (", seed) + WHYN[A.lastWhy] + ", " + WHYN[B.lastWhy] + ")"; }
    else { v.run(v.s.t + 30000); if (homes[1].eng.nHosted || homes[0].eng.nAsked != 1 || homes[0].eng.lastWhy != visit::Engine::W_NO) bad = fmt("seed %lld: no visit, and not a plain no ('", seed) + WHYN[homes[0].eng.lastWhy] + "')"; }
    const std::string e = v.ledger(20000); if (bad.empty() && !e.empty()) bad = fmt("seed %lld: ", seed) + e;
  }
  report("visit_sweep", bad.empty() && visits >= n * 3 / 4, bad.empty() ? fmt("%lld pairs with their own houses: %lld visits, the rest a plain no", n, visits) : bad);
}
// Random storms: two, three or four doors near each other, visits by themselves (the engine's own timer, sometimes
// brought forward) and by hand, and faults: radio cuts one way or both, restarts, doors unplugged and plugged in
// again, visits switched off and on, updates (the guest let go, a goodbye, a restart), memory running short, a see-off
// asked for, the record that cannot be written, the clock set near bedtime or lost. Three intensities:
//   calm   the doors' own timers start the visits; one fault now and then, aimed at a moment of a visit (an engine
//          state on either side, then a random time into it), so that many visits run their whole stay untouched
//   mixed  rough stretches (a fault every 1 to 10 s; an unplugged or switched-off door is mostly back within 10 to
//          30 s) and calm stretches of 5 to 8 minutes that start with all well and one door asked, by hand or by its
//          timer brought forward; aimed faults throughout
//   wild   rough all the time, asks by hand and by the timer, aimed faults close together (half an hour)
// The ledger must hold throughout, with each spell out of sight under the limit for what went wrong (V::spellKind); at
// the end everything is put right, the doors are carried apart and ten minutes later everyone is at home.
enum Mix { CALM, MIXED, WILD };
static const char *const MIXN[] = { "calm", "mixed", "wild" };
static Cover cov;
// the floors for the fixed storms of visit_storm (about half of what they reach at the time of writing)
static const long FLOOR_WENT = 60, FLOOR_HOSTED = 60, FLOOR_NORMAL = 35, FLOOR_NATURAL = 80, FLOOR_HAND = 100, FLOOR_HIT = 5, FLOOR_AIMED = 3;
static std::string storm(uint32_t seed, int doors, int mix) {
  using E = visit::Engine;
  V v(seed); v.s.add('A'); v.s.add('B', 0, true); if (doors > 2) v.s.add('C'); if (doors > 3) v.s.add('D', 0, true); v.n = doors; v.s.cm = near30; v.natural = true;
  for (int i = 0; i < v.n; i++) { v.s.d[i].r.me.caps |= C_VISIT; homes[i].nvs = Nvs{}; homes[i].port.mem = true; homes[i].port.low = homes[i].port.failSave = false; homes[i].minute0 = 600; homes[i].eng.on = true; v.start(i, false); }
  Rng g; g.s = (seed * 2654435761u + (uint32_t)mix * 40503u) | 1;
  auto rnd = [&g](uint32_t k) { return (int64_t)(g.next() % k); };
  for (int i = 0; i < v.n; i++) v.s.d[i].nextStep += rnd(100);            // (the radio's step anywhere in its 100 ms: also between a hello and the engine's step)
  // (a cut armed for the moment door f says BACK: from its first BACK on, its frames to t are lost for `len` ms)
  struct RecallCut { int64_t len = 0, until = 0; } rc[4][4];
  v.s.cut = [&v, &rc](int f, int t, int64_t ts) { f &= 3; t &= 3;
    if (rc[f][t].len && ts < rc[f][t].until && homes[f].eng.st == visit::Engine::G_RECALL) { v.cutTo[f][t] = ts + rc[f][t].len; rc[f][t].len = 0; cov.faults[F_CUT1]++; cov.hit[visit::Engine::G_RECALL]++; cov.aimed[visit::Engine::G_RECALL]++; }
    return ts < v.cutTo[f][t]; };
  v.cv = &cov; v.spells = true; cov.storms++;
  const int64_t T = mix == WILD ? 1800000 : 3600000;
  const bool hand = mix == WILD || (mix == MIXED && seed % 2);             // asks by hand (else only the timer, brought forward)
  int64_t plugAt[4], onAt[4], memAt[4], saveAt[4], clockAt[4]; for (int i = 0; i < 4; i++) plugAt[i] = onAt[i] = memAt[i] = saveAt[i] = clockAt[i] = -1;
  int64_t nextEv = 40000, calmUntil = 0, pokeAt = -1, idleSince = -1, armAt = 40000, aimAt = -1, aimEnd = 0; int aimSt = -1, aimDoor = -1, pokeDoor = 0;
  auto partner = [&](int x) { for (int k = 0; k < v.n; k++) if (k != x && !homes[x].eng.idle() && !memcmp(homes[x].eng.other, v.id(k), 6)) return k; return (x + 1 + (int)rnd((uint32_t)v.n - 1)) % v.n; };
  auto poke = [&](int x) { homes[x].eng.askAt = (v.now(x) + 1000 + (uint32_t)rnd(20000)) | 1; };      // his timer brought forward (the natural ask, its rules)
  auto restore = [&]() {
    for (int k = 0; k < v.n; k++) { if (!v.s.d[k].plugged) v.plug(k); homes[k].eng.on = true; homes[k].port.low = homes[k].port.failSave = false; homes[k].minute0 = 600; plugAt[k] = onAt[k] = memAt[k] = saveAt[k] = clockAt[k] = -1; }
    for (auto &row : v.cutTo) for (auto &c : row) c = 0; for (auto &row : rc) for (auto &c : row) c = RecallCut{};
  };
  // one fault on door x (y: the other door of a cut); where it landed is counted by the engine states of both
  auto fault = [&](int x, int y, int kind, bool aimed) {
    const int64_t t = v.s.t; cov.faults[kind]++;
    if (v.s.d[x].plugged) { cov.hit[homes[x].eng.st]++; if (aimed) cov.aimed[homes[x].eng.st]++; }
    if (y != x && v.s.d[y].plugged && (!v.s.d[x].plugged || homes[y].eng.st != homes[x].eng.st)) { cov.hit[homes[y].eng.st]++; if (aimed) cov.aimed[homes[y].eng.st]++; }
    switch (kind) {
      case F_CUT1: v.cutTo[x][y] = t + 2000 + rnd(88000); break;
      case F_CUT2: v.cutTo[x][y] = v.cutTo[y][x] = t + 2000 + rnd(88000); break;
      case F_RESTART: if (v.s.d[x].plugged) v.reboot(x); break;
      case F_UNPLUG: if (v.s.d[x].plugged) { v.unplug(x); plugAt[x] = t + (rnd(5) ? 10000 + rnd(20000) : 40000 + rnd(120000)); } else { v.plug(x); plugAt[x] = -1; } break;
      case F_OFF: homes[x].eng.on = !homes[x].eng.on; onAt[x] = homes[x].eng.on ? -1 : t + (rnd(5) ? 10000 + rnd(20000) : 40000 + rnd(120000)); break;
      case F_UPDATE: if (v.s.d[x].plugged) { homes[x].eng.hardRelease(v.now(x), homes[x].port); v.s.bye(x, BYE_RESTART); v.reboot(x); } break;
      case F_MEM: homes[x].port.low = true; memAt[x] = t + 5000 + rnd(15000); break;
      case F_END: homes[x].eng.endNow(); break;
      case F_RECORD: homes[x].port.failSave = true; saveAt[x] = t + 5000 + rnd(20000); break;
      case F_CLOCK: homes[x].minute0 = rnd(3) ? homes[x].show.hs.bedMin - 1 - (int)rnd(12) : -1; clockAt[x] = t + 30000 + rnd(150000); break;      // (set 1 to 12 minutes before his bedtime, or lost; it stands)
    }
  };
  // how far into a state the aimed fault falls (the long states anywhere in the stay; the short ones in their first seconds)
  auto into = [&](int st) -> int64_t { switch (st) { case E::G_AWAY: case E::H_HOST: return rnd(200000); case E::G_RECALL: return rnd(28000); case E::G_RETURN: return rnd(14000);
                                                     case E::G_WAIT: case E::G_WALK: case E::H_ARRIVE: case E::H_LEAVE: return rnd(3500); case E::G_ASK: return rnd(400); default: return rnd(1200); } };
  v.run(40000);
  while (v.s.t < T) {
    v.run(v.s.t + 50); const int64_t t = v.s.t;
    for (int k = 0; k < v.n; k++) {                                         // faults that end by themselves
      if (plugAt[k] >= 0 && t >= plugAt[k]) { plugAt[k] = -1; if (!v.s.d[k].plugged) v.plug(k); }
      if (onAt[k] >= 0 && t >= onAt[k]) { onAt[k] = -1; homes[k].eng.on = true; }
      if (memAt[k] >= 0 && t >= memAt[k]) { memAt[k] = -1; homes[k].port.low = false; }
      if (saveAt[k] >= 0 && t >= saveAt[k]) { saveAt[k] = -1; homes[k].port.failSave = false; }
      if (clockAt[k] >= 0 && t >= clockAt[k]) { clockAt[k] = -1; homes[k].minute0 = 600; }
    }
    // the aimed fault: wait for some door in the chosen state (give up after a while), then strike a random time into it
    if (aimSt < 0 && armAt >= 0 && t >= armAt) { aimSt = 1 + (int)rnd(12); aimEnd = t + 300000; armAt = -1; }
    if (aimSt >= 0 && aimAt < 0) {
      for (int k = 0; k < v.n && aimAt < 0; k++) if (v.s.d[k].plugged && homes[k].eng.st == aimSt) { aimDoor = k; aimAt = t + into(aimSt); }
      if (aimAt < 0 && t >= aimEnd) { aimSt = -1; armAt = t; }
    }
    if (aimAt >= 0 && t >= aimAt) {
      const int a = aimDoor, b = partner(a), x = rnd(2) ? a : b, y = x == a ? b : a, kind = (int)rnd(F_N);
      fault(x, y, kind, true); aimSt = -1; aimAt = -1;
      // (now and then a second fault on top, aimed at the way out of the first: the recall, the way home, the see-off.
      // After a cut one way, half the time the other way too from the moment he is called home (the counterexample of
      // section 1 of VISITS.md: the BACK that would let the host go is never heard)
      if (kind == F_CUT1 && rnd(2)) rc[y][x] = { 2000 + rnd(88000), t + 90000 };
      if (!rnd(3)) { static const int OUTS[] = { E::G_RECALL, E::G_RETURN, E::H_LEAVE }; aimSt = OUTS[rnd(3)]; aimEnd = t + 60000; }
      else armAt = t + (mix == CALM ? rnd(360000) : mix == MIXED ? rnd(120000) : rnd(30000));
    }
    // the timer brought forward when all have been idle a while (calm, and mixed or wild without asks by hand)
    bool allIdle = true; for (int k = 0; k < v.n; k++) allIdle = allIdle && homes[k].eng.idle();
    if (!allIdle) idleSince = -1; else if (idleSince < 0) idleSince = t;
    if (allIdle && t - idleSince >= (mix == CALM ? 90000 : 30000) && (mix != MIXED || !hand)) { poke((int)rnd((uint32_t)v.n)); idleSince = t; }
    if (pokeAt >= 0 && t >= pokeAt) { pokeAt = -1; if (hand) v.ask(pokeDoor, (pokeDoor + 1 + (int)rnd((uint32_t)v.n - 1)) % v.n); else poke(pokeDoor); }
    if (mix != CALM && t >= nextEv) {                                       // the rough part
      nextEv = t + 1000 + rnd(9000);
      const int i = (int)rnd((uint32_t)v.n), j = (i + 1 + (int)rnd((uint32_t)v.n - 1)) % v.n;
      if (mix == MIXED && t >= calmUntil && !rnd(8)) {                       // a calm stretch begins: all is well, and someone is asked
        const int64_t len = 300000 + rnd(180000); calmUntil = t + len; restore();
        pokeDoor = i; pokeAt = t + (hand ? 5000 : 75000);                    // (the timer: after the minute near that a restart costs)
      }
      else if (t >= calmUntil) {
        const int k = (int)rnd(3 + F_N);                                    // (an ask in 3 of 13, else each fault alike)
        if (k >= 3) fault(i, j, k - 3, false); else if (v.s.d[i].plugged) { if (hand && k < 2) v.ask(i, j); else poke(i); }
        if (k == 0 && hand && v.n > 2) { const int i2 = (j + 1 + (int)rnd((uint32_t)v.n - 1)) % v.n; if (i2 != i && v.s.d[i2].plugged) v.ask(i2, j); }      // (now and then two ask the same door at once,
        if (k == 1 && hand && v.s.d[i].plugged && v.s.d[j].plugged) v.ask(j, i);                                                                     // or two ask each other)
      }
    }
    if (v.doubles) return fmt("seed %lld: an elf on two doors at %lld ms", seed, v.doubleAt) + " (" + MIXN[mix] + fmt(", %lld doors)", doors);
    if (!v.spellBad.empty()) return fmt("seed %lld: ", seed) + v.spellBad + " (" + MIXN[mix] + fmt(", %lld doors)", doors);
  }
  restore();
  v.s.cm = [](int, int, int64_t) { return 400; };                          // carried apart, so no new visit starts
  v.run(v.s.t + 600000);
  std::string e = v.ledger(85000);      // (a host that dies just before he comes up: 15 s on the way, 20 s of silence, RECALL_WAIT, his door)
  if (e.empty()) e = v.spellBad;
  cov.went += v.went; cov.hosted += v.hosted; cov.asked += v.asked;
  if (getenv("STORM_LOG") && !e.empty()) for (auto &l : v.log) fprintf(stderr, "%s\n", l.c_str());
  return e.empty() ? "" : fmt("seed %lld: ", seed) + e + " (" + MIXN[mix] + fmt(", %lld doors)", doors);
}
// what the storms reached, as text
static std::string coverText() {
  std::string s = fmt("%lld storms: %lld parks (%lld by the timer, %lld by hand), ", cov.storms, cov.natural + cov.byHand, cov.natural, cov.byHand) + fmt("%lld asks, %lld visits begun, %lld guests taken in, ", cov.asked, cov.went, cov.hosted)
                  + fmt("%lld seen off at the end of the stay, %lld ended normally", cov.stayOver, cov.normal);
  s += "; states:"; for (int k = 1; k < 13; k++) s += std::string(" ") + STN[k] + fmt(" %lld", cov.st[k]);
  s += "; ended early:"; for (int k = 1; k < 16; k++) if (cov.why[k]) s += std::string(" ") + WHYN[k] + fmt(" %lld", cov.why[k]);
  s += "; never:"; for (int k = 1; k < 16; k++) if (!cov.why[k]) s += std::string(" ") + WHYN[k];
  s += "; seen off:"; for (int u = 0; u < 2; u++) for (int k = 0; k < 16; k++) if (cov.seeOff[u][k]) s += std::string(u ? " urgent/" : " orderly/") + (k ? WHYN[k] : "over") + fmt(" %lld", cov.seeOff[u][k]);
  s += "; called home:"; for (int k = 1; k < 16; k++) if (cov.recall[k]) s += std::string(" ") + WHYN[k] + fmt(" %lld", cov.recall[k]);
  s += "; faults:"; for (int k = 0; k < F_N; k++) s += std::string(" ") + FN[k] + fmt(" %lld", cov.faults[k]);
  s += "; faults landed in (aimed of them):"; for (int k = 0; k < 13; k++) s += std::string(" ") + STN[k] + fmt(" %lld (%lld)", cov.hit[k], cov.aimed[k]);
  s += fmt("; out of sight (spells over 1 s): %lld with nothing wrong, at most %lld ms; ", cov.spells[0], cov.spellMax[0]) + fmt("%lld with a fault, at most %lld ms; ", cov.spells[1], cov.spellMax[1]) + fmt("%lld with another door restarted, at most %lld ms", cov.spells[2], cov.spellMax[2]);
  return s;
}
// eighteen fixed storms, every intensity twice with 2, 3 and 4 doors; and floors for what they must reach, so that a change
// that quietly stops visits (or the faults from landing where they should) is noticed
static void scStorm() {
  std::string bad; int n = 0;
  for (int k = 0; k < 18 && bad.empty(); k++, n++) bad = storm((uint32_t)(k + 1), 2 + k / 3 % 3, k % 3);
  if (bad.empty()) {
    using E = visit::Engine;
    if (cov.went < FLOOR_WENT || cov.hosted < FLOOR_HOSTED || cov.normal < FLOOR_NORMAL || cov.natural < FLOOR_NATURAL || cov.byHand < FLOOR_HAND)
      bad = fmt("too few visits: %lld begun, %lld taken in, %lld ended normally, ", cov.went, cov.hosted, cov.normal) + fmt("%lld asks by the timer, %lld by hand; ", cov.natural, cov.byHand);
    for (int k = 1; k < 13; k++) if (cov.hit[k] < FLOOR_HIT || cov.aimed[k] < FLOOR_AIMED) bad += fmt("%lld faults landed in ", cov.hit[k]) + STN[k] + fmt(" (%lld aimed); ", cov.aimed[k]);
    for (int w : { E::W_NO, E::W_TIMEOUT, E::W_SILENT, E::W_FAR, E::W_OFF, E::W_RECORD, E::W_CROSSED, E::W_GONE, E::W_BOOT, E::W_BYE, E::W_MEM, E::W_BED })
      if (!cov.why[w]) bad += std::string("never ended for '") + WHYN[w] + "'; ";
    for (int w : { E::W_SILENT, E::W_BOOT, E::W_OFF, E::W_BED }) if (!cov.recall[w]) bad += std::string("never called home for '") + WHYN[w] + "'; ";
    if (!bad.empty()) bad = "the storms do not reach enough: " + bad + "(" + coverText() + ")";
  }
  report("visit_storm", bad.empty(), bad.empty() ? coverText() : bad);
}

static void loadArt() {
  static std::vector<uint8_t> d; static pk::View v[1];
  FILE *f = fopen("packs/pack0.bin", "rb"); if (!f) { fprintf(stderr, "can't open packs/pack0.bin (run from the repository's top folder)\n"); exit(1); }
  uint8_t ch[65536]; size_t k; while ((k = fread(ch, 1, sizeof ch, f)) > 0) d.insert(d.end(), ch, ch + k); fclose(f);
  if (const char *e = pk::check(d.data(), (uint32_t)d.size(), v[0])) { fprintf(stderr, "%s\n", e); exit(1); }
  if (const char *e = bindAssets(v, 1)) { fprintf(stderr, "%s\n", e); exit(1); }
  house::loadExtras(v, 1); house::applyLook();
}
int main(int argc, char **argv) {
  const std::string cmd = argc > 1 ? argv[1] : "checks"; loadArt();
  if (cmd == "storm") { const int n = argc > 2 ? atoi(argv[2]) : 20, from = argc > 3 ? atoi(argv[3]) : 100; int bad = 0, mix = -1;
    for (int m = 0; m < 3; m++) if (argc > 4 && !strcmp(argv[4], MIXN[m])) mix = m;
    if (argc > 4 && mix < 0) { fprintf(stderr, "visittest storm N [first seed] [calm|mixed|wild]\n"); return 2; }
    for (int k = 0; k < n; k++) { const std::string e = mix >= 0 ? storm((uint32_t)(from + k), 2 + k % 3, mix) : storm((uint32_t)(from + k), 2 + k / 3 % 3, k % 3); if (!e.empty()) { printf("%s\n", e.c_str()); bad++; } }
    printf(bad ? "storm FAILS (%d of %d)\n" : "storm ok (%d of %d bad)\n", bad, n);
    printf("%s\n", coverText().c_str()); return bad ? 1 : 0; }
  if (cmd == "nightlog") { V v(200); v.s.add('A'); v.s.add('B', 0, true); v.s.cm = near30; v.n = 2; v.rate = 20; v.natural = true;
    for (int i = 0; i < 2; i++) { v.s.d[i].r.me.caps |= C_VISIT; homes[i].nvs = Nvs{}; homes[i].minute0 = 18 * 60; homes[i].eng.on = true; v.start(i, false); }
    v.run(1800000); for (auto &l : v.log) printf("%s\n", l.c_str()); for (int i = 0; i < 2; i++) printf("%c asked %u went %u failed %u why %s askAt in %d s minute %d\n", v.s.d[i].L, homes[i].eng.nAsked, homes[i].eng.nWent, homes[i].eng.nFailed, WHYN[homes[i].eng.lastWhy], (int)((int32_t)(homes[i].eng.askAt - v.now(i)) / 1000), homes[i].show.hs.minute); return 0; }
  if (cmd == "reok") {                   // looks for restarts that reach the case (for choosing REOK_CASES)
    for (uint32_t seed = 430; seed < 446; seed++) for (int64_t delay = 0; delay < 5000; delay += 97) { int d = 0, h = 0; const std::string e = reok(seed, delay, d, h);
      if (d || h) printf("seed %u delay %lld: hosted %d, two doors %d %s\n", seed, (long long)delay, h, d, e.c_str()); }
    return 0; }
  if (cmd == "dbg") { V v = trio(171); v.ask(0, 1); v.ask(1, 0); v.run(v.s.t + 100000); for (auto &l : v.log) printf("%s\n", l.c_str()); printf("%s\n", v.ledger(1000).c_str()); return 0; }
  if (cmd == "pair") {                   // the two houses side by side, as pictures: visittest pair [seconds] [stay s] [every nth frame]
    // Raw RGB frames, 2 S x S (Pip's door on the left, Juniper's on the right), 30 a second, to stdout. Pip visits
    // Juniper 3 s in. Each house is drawn in its own look right after its own step (the colours as lit are shared).
    const int secs = argc > 2 ? atoi(argv[2]) : 170, stayS = argc > 3 && atoi(argv[3]) >= 60 ? atoi(argv[3]) : 60, nth = argc > 4 ? atoi(argv[4]) : 1; const int S = house::S;
    struct L2 { uint8_t outfit, cat; const char *name; }; static const L2 L[2] = { { 1, 0, "Pip" }, { 2, 2, "Juniper" } };
    V v = pairUp(101);
    for (int i = 0; i < 2; i++) { radio::Me &m = v.s.d[i].r.me; m.outfit = L[i].outfit; m.cat = L[i].cat; memset(m.name, 0, sizeof m.name); strcpy(m.name, L[i].name); }
    static uint16_t buf[2][house::S * house::S]; static uint8_t px[2 * house::S * house::S * 3]; int frameNo = 0;
    v.before = [&](int i) { house::look.outfit = L[i].outfit; house::look.cat = L[i].cat; house::setName(L[i].name); house::applyLook(); house::palDirty = true; };
    v.after = [&](int i) {
      homes[i].show.render(buf[i], v.now(i)); if (i != 1 || frameNo++ % nth) return;
      for (int y = 0; y < S; y++) for (int h = 0; h < 2; h++) for (int x = 0; x < S; x++) { const uint16_t c = buf[h][y * S + x]; uint8_t *o = px + ((size_t)y * 2 * S + h * S + x) * 3;
        o[0] = (uint8_t)(((c >> 11) & 31) * 255 / 31); o[1] = (uint8_t)(((c >> 5) & 63) * 255 / 63); o[2] = (uint8_t)((c & 31) * 255 / 31); }
      fwrite(px, 1, sizeof px, stdout); };
    const int64_t t0 = v.s.t; v.run(t0 + 3000); v.ask(0, 1);
    while (v.s.t < t0 + (int64_t)secs * 1000) {
      v.run(v.s.t + 100); visit::Engine &e = homes[0].eng;
      if (e.st == visit::Engine::G_PARK) e.stay = (uint8_t)(stayS / 10);
      if (e.idle() && !e.mineOn && !e.force && !v.went) v.ask(0, 1);          // (Juniper was at her porthole and said no: he asks again)
    }
    for (auto &l : v.log) fprintf(stderr, "%s\n", l.c_str()); const std::string e = v.ledger(20000, false); fprintf(stderr, "ledger: %s\n", e.empty() ? "ok" : e.c_str());
    return 0;
  }
  if (cmd == "log") {
    { V v = pairUp(101); wholeVisit(v); printf("# a visit\n"); for (auto &l : v.log) printf("%s\n", l.c_str()); }
    { V v = pairUp(131); v.ask(0, 1); v.until("B:h_host", 120000); v.run(v.s.t + 15000); const int64_t t0 = v.s.t; v.s.cut = [t0](int, int, int64_t ts) { return ts - t0 < 60000; };
      v.until("A:idle", 420000); v.run(v.s.t + 40000); printf("# radio cut for a minute during the visit\n"); for (auto &l : v.log) printf("%s\n", l.c_str()); }
    { V v = pairUp(160); v.ask(0, 1); v.until("B:h_host", 120000); v.run(v.s.t + 10000); v.reboot(1); v.until("A:idle", 120000); v.run(v.s.t + 40000);
      printf("# the host restarts\n"); for (auto &l : v.log) printf("%s\n", l.c_str()); }
    return 0;
  }
  scAccept(); scDecline(); scLost(); scGuestUnplug(); scHostUnplug(); scThree(); scFar(); scSwitch(); scTimers(); scNight(); scWrap(); scClock(); scStorm();
  scAskTimers(); scAwayTimers(); scRelease(); scAbsent(); scS2();
  scGroup(); scPace(); scSweep();
  scVid(); scReplay(); scEvLost(); scWords(); scBye(); scNearRule(); scFinalWord();
  const bool verbose = cmd == "why";
  for (auto &r : results) printf("%s %s%s%s\n", r.name.c_str(), r.ok ? "ok" : "FAILS", (!r.ok || verbose) ? " " : "", (!r.ok || verbose) ? r.why.c_str() : "");
  return 0;
}
