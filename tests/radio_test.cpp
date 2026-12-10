// Off-door test of the radio link's engine (include/radio.h). Virtual elf doors in one
// program, run in 1 ms steps, each with its own Radio, clock (offset and drift), access point and channel. They time
// their hellos as the firmware does (radio_esp.h): wake events every 100 ms in step with their access point, a hello
// every 4 to 6 of them 1-8 ms in, bursts of 6 copies 17 ms apart while seeking; step() every 500 ms; a copy on the
// home Wi-Fi every 5 s. A copy is heard only when the receiver listens at that moment (20 ms of every 100, in step
// with its own access point), shares the channel, and the 3% base loss spares it. The signal follows the distance
// (a table, integers only) with noise, a weaker receiver on the XL, and now and then a hand or a body in the way.
// No floating point anywhere, so the transcript is the same on every computer (its md5 is a regression fingerprint).
//
//   radiotest checks          one line per scenario: radio_<name> ok | radio_<name> FAILS <why> (exit code 0 always)
//   radiotest log             the events of a few fixed scenarios, one line each
//   radiotest fuzz N          N random and damaged frames into heard() and step(); exits 1 on a broken rule
//   radiotest golden          the reference HELLO as hex (tests/radio/hello_v1.hex); goldenvisit: the one with a visit
//                             section (tests/radio/hello_visit.hex)
//   radiotest replay <file> [in out]   a measured trace through the engine's filter: per marked segment the
//                             pair's median and 75th percentile, and the thresholds they suggest
// Build: g++ -O2 -std=c++17 -Iinclude tests/radio_test.cpp -o radiotest
//
// Checked by breaking the engine on purpose: 24 of 26 deliberate bugs make a scenario fail. The two that
// don't: leaving out the 3 s wait before NEAR (the median over 10 s already needs about 5 s of strong samples) and
// comparing words without their epoch (a stale yes lingers for one step at most).
#include "vair.h"                       // the virtual air: doors, their clocks, who hears what
#include "greet.h"

static const char *EVN[] = { "?", "arrived", "near", "far", "wifi only", "gone", "said goodbye", "group", "newer door" };
static void printEvents(const char *title, const Sim &s, FILE *o) {
  fprintf(o, "# %s\n", title);
  for (auto &e : s.evs) fprintf(o, "%u.%02u %c: %c %s (%d)\n", (unsigned)(e.t / 1000), (unsigned)(e.t % 1000 / 10), e.door, e.other, EVN[e.kind < 9 ? e.kind : 0], e.pm);
}

// ---------------------------------------------------------------- scenarios
struct SegResult { std::string name; int changes; };
static std::vector<SegResult> segs; static int calNear, calFar;    // a replayed trace
static int replay(const char *path, int in, int out, bool quiet = false);
struct Result { std::string name; bool ok; std::string why; };
static std::vector<Result> results;
static void report(const char *name, bool ok, const std::string &why = "") { results.push_back({ name, ok, why }); }
static std::string fmt(const char *f, long a = 0, long b = 0, long c = 0) { char buf[160]; snprintf(buf, sizeof buf, f, a, b, c); return buf; }

static Sim approach(int64_t base = 0) {                         // small door and XL, same AP: 200 cm to 20 cm and back over 3 min
  Sim s(11); const int a = s.add('A'), b = s.add('B', 0, true); s.d[a].base = base; s.d[b].base = base + 123456;
  s.harsh = true;
  s.cm = [](int, int, int64_t t) { const int64_t q = t % 180000; return (int)(q < 90000 ? 200 - q * 180 / 90000 : 20 + (q - 90000) * 180 / 90000); };
  s.run(180000); return s;
}
// a leader that lies in its hellos: says NEAR (epoch 7) for its pair with `of` and echoes a strong signal
static void lie(Sim &s, char liar, int of) {
  const uint8_t *oid = s.d[of].r.me.id;
  s.patch = [liar, oid](Door &D) { if (D.L != liar) return;
    for (int k = 0; k < D.tx[O_NPAIRS]; k++) { uint8_t *e = D.tx + HLEN_HELLO + k * PLEN; if (!memcmp(e, oid, 6)) { e[6] = e[7] = (uint8_t)-20; e[9] = mkW(W_NEAR, 7); } } };
}
static void scApproach() {
  Sim s = approach();
  const int64_t nA = s.firstT('A', 'B', E_NEAR), nB = s.firstT('B', 'A', E_NEAR), fA = s.firstT('A', 'B', E_FAR), fB = s.firstT('B', 'A', E_FAR);
  // 40 cm is passed at 80 s, 150 cm at 155 s
  const bool once = s.count('A', 'B', E_NEAR) == 1 && s.count('B', 'A', E_NEAR) == 1 && s.count('A', 'B', E_FAR) == 1 && s.count('B', 'A', E_FAR) == 1;
  const bool ok = once && nA > 0 && nA <= 92000 && nB > 0 && nB <= 92000 && fA > 0 && fA <= 171000 && fB > 0 && fB <= 171000 && llabs(nA - nB) <= 2000 && llabs(fA - fB) <= 2000;
  report("radio_approach", ok, fmt("near %ld/%ld ms, far %ld", (long)nA, (long)nB, (long)fA) + fmt(" %ld ms, %ld changes", (long)fB, (long)(s.count('A', 'B', E_NEAR) + s.count('A', 'B', E_FAR))));
}
static void scWrap() {                                          // the same at any uptime: clocks in the upper half, and wrapping
  const Sim a = approach(0); bool same = true; long bad = 0;
  const int64_t bases[] = { 0x7FFF0000LL, 0x80001000LL, 0xC0000000LL, 0xFFFE0000LL, 0xFFFF0000LL };
  for (int64_t base : bases) {
    const Sim b = approach(base); bool eq = a.evs.size() == b.evs.size();
    for (size_t k = 0; eq && k < a.evs.size(); k++) eq = a.evs[k].t == b.evs[k].t && a.evs[k].kind == b.evs[k].kind && a.evs[k].door == b.evs[k].door;
    if (!eq && !bad) bad = (long)(base >> 16); same = same && eq;
  }
  // a near pair whose clocks cross 2^31 ms (24.8 days), then carried apart: it must still go far
  Sim c(31); const int x = c.add('A'), y = c.add('B', 0, true); c.d[x].base = c.d[y].base = 0x80000000LL - 60000;
  c.cm = [](int, int, int64_t t) { return t < 90000 ? 30 : 300; }; c.run(150000);
  const bool crossed = c.count('A', 'B', E_NEAR) == 1 && c.count('A', 'B', E_FAR) == 1 && !c.nearOf(x, y) && !c.d[x].r.seek;
  report("radio_wrap", same && crossed, fmt("first differing base %lx0000, crossing 2^31 then apart: far %d", bad, crossed));
}
static void scHover() {                                         // the pair right at the threshold for an hour
  Sim s(12); s.add('A'); s.add('B', 0, true); s.harsh = true;
  s.gain = [](int, int to, int64_t) { return -45 + (to == 1 ? 4 : 0); };   // both directions at `in` (the XL hears 4 dB less), +-3 dB noise
  s.run(3600000);
  const int ch = s.count('A', 'B', E_NEAR) + s.count('A', 'B', E_FAR);
  report("radio_hover", s.count('A', 'B', E_NEAR) >= 1 && ch <= 2, fmt("%ld changes in 1 h", ch));
}
static void scLoss() {                                          // 50 cm, half the hellos lost on top, for an hour
  Sim s(13); s.add('A'); s.add('B', 0, true); s.extraLoss = 50; s.cm = [](int, int, int64_t) { return 50; };
  s.run(3600000);
  const bool ok = s.count('A', 'B', E_NEAR) == 1 && s.count('A', 'B', E_FAR) == 0 && s.count('B', 'A', E_FAR) == 0;
  report("radio_loss", ok, fmt("near %ld, far %ld", s.count('A', 'B', E_NEAR), s.count('A', 'B', E_FAR)));
}
static void scRoam() {                                          // a near pair; B quiet 12 s; later quiet 25 s; later on another channel
  Sim s(14); const int a = s.add('A'), b = s.add('B', 0, true); s.cm = [](int, int, int64_t) { return 30; };
  s.run(60000); const bool n0 = s.nearOf(a, b);
  s.d[b].ch = 0; s.run(72000); s.d[b].ch = 6; s.run(120000);
  const bool held = s.count('A', 'B', E_FAR) == 0 && s.nearOf(a, b);
  s.d[b].ch = 0; s.run(150000); const uint8_t lan1 = s.shown(a, b); const bool far1 = s.count('A', 'B', E_FAR) == 1;
  s.d[b].ch = 6; s.run(200000);
  s.d[b].ch = 11; s.d[b].r.me.ch = 11; s.run(320000);
  const uint8_t lan2 = s.shown(a, b); const bool never = s.count('A', 'B', E_NEAR) == 2;    // the first, and once back on channel 6
  const int r = s.row(a, b); const bool otherCh = r >= 0 && s.d[a].r.p[r].ch == 11 && !(s.d[a].r.p[r].via & AIR);
  report("radio_roam", n0 && held && lan1 == S_LAN && far1 && lan2 == S_LAN && never && otherCh,
         fmt("near %d, held %d, after 25 s %d", n0, held, lan1) + fmt(", other channel %d, near events %ld", lan2, s.count('A', 'B', E_NEAR)));
}
static void scCrossAp(bool lanOn, FILE *log) {                  // 30 cm, on different access points of the same channel
  Sim s(15); const int a = s.add('A', 0), b = s.add('B', 1, true); s.cm = [](int, int, int64_t) { return 30; }; s.lanBlocked = !lanOn;
  s.run(lanOn ? 60000 : 240000);
  const int64_t n = s.firstT('A', 'B', E_NEAR);
  bool ok = n > 0 && n <= (lanOn ? 20000 : 40000) && s.d[a].r.seek && s.nearOf(a, b);
  if (log) printEvents(lanOn ? "crossap" : "crossap, no wifi", s, log);
  report(lanOn ? "radio_crossap" : "radio_crossap_nolan", ok, fmt("near at %ld ms, seek %d", (long)n, s.d[a].r.seek) + fmt(", %ld of %ld delivered", (long)s.delivered, (long)s.offered));
  (void)b;
}
static void scUnplug() {
  Sim s(16); const int a = s.add('A'), b = s.add('B', 0, true); s.cm = [](int, int, int64_t) { return 30; };
  s.run(60000); const bool n0 = s.nearOf(a, b); s.d[b].plugged = false; const int64_t t0 = s.t; s.run(t0 + 60000);
  const int64_t f = s.firstT('A', 'B', E_FAR, t0), g = s.firstT('A', 'B', E_GONE, t0);
  report("radio_unplug", n0 && f > 0 && f - t0 <= 21000 && g > 0 && g - t0 <= 46000, fmt("far after %ld ms, gone after %ld ms", (long)(f - t0), (long)(g - t0)));
}
static void scBye() {
  Sim s(17); const int a = s.add('A'), b = s.add('B', 0, true); s.cm = [](int, int, int64_t) { return 30; };
  s.run(60000); s.bye(b, BYE_OFF); s.d[b].plugged = false; const int64_t t0 = s.t; s.run(t0 + 600);
  const bool gone = s.shown(a, b) == S_GONE && s.count('A', 'B', E_BYE) == 1;
  // a goodbye over the home Wi-Fi alone (it could be forged): only ends the Wi-Fi presence
  Sim u(18); const int c = u.add('A'), e = u.add('B', 0, true); u.cm = [](int, int, int64_t) { return 30; };
  u.run(60000); uint8_t f[MAX_FRAME]; const int n = u.d[e].r.bye(f, BYE_OFF); u.inject(c, f, n, LAN, 0, nullptr); u.run(61000);
  const bool kept = u.nearOf(c, e) && u.count('A', 'B', E_BYE) == 0;
  report("radio_bye", gone && kept, fmt("gone %d, wifi-only goodbye kept %d", gone, kept));
}
static void scReboot(FILE *log, int seqJump = 0) {              // the leader restarts while near, later the follower; a third door watches
  Sim s(19); const int a = s.add('A'), b = s.add('B', 0, true), c = s.add('C');
  s.cm = [](int x, int y, int64_t) { return (x == 2 || y == 2) ? 300 : 30; };
  s.run(60000); const bool n0 = s.nearOf(a, b);
  auto edgeAt = [&](int at) { const int x = s.row(at, a), y = s.row(at, b); return x >= 0 && y >= 0 && s.d[at].r.edge(s.d[at].r.p[x], s.d[at].r.p[y]); };
  const bool c0 = edgeAt(c);
  int cBreaks = 0; auto watch = [&](int64_t until) { bool was = edgeAt(c); while (s.t < until) { s.tick(); s.t++; if (s.t % 500 == 0) { const bool now = edgeAt(c); if (was && !now) cBreaks++; was = now; } } };
  const int rb = s.row(b, a); const uint32_t lost0 = s.d[b].r.p[rb].lost; const uint16_t oldSeq = s.d[a].seq;
  const int64_t t0 = s.t; s.d[a].plugged = false; watch(t0 + 10000); s.reboot(a); if (seqJump) s.d[a].seq = (uint16_t)(oldSeq + seqJump);
  s.d[a].plugged = true; watch(t0 + 30000);
  const int64_t back = s.firstT('A', 'B', E_NEAR, t0);
  const uint32_t lostJump = s.d[b].r.p[rb].lost - lost0; const uint32_t seen = s.d[b].r.st.reboots;
  const int64_t t1 = s.t; s.d[b].plugged = false; watch(t1 + 10000); s.reboot(b); s.d[b].plugged = true; watch(t1 + 40000);
  const int bFar = s.count('B', 'A', E_FAR), aFar = s.count('A', 'B', E_FAR);
  if (log) printEvents("reboot", s, log);
  const bool ok = n0 && c0 && bFar == 0 && aFar == 0 && cBreaks == 0 && back > 0 && back - (t0 + 10000) <= 8000 && s.nearOf(a, b) && s.nearOf(b, a) && lostJump <= 5 && seen == 1;
  report(seqJump > 0 ? "radio_reboot_sequp" : seqJump < 0 ? "radio_reboot_seqdown" : "radio_reboot", ok, fmt("other door's far events %ld/%ld, third door saw %ld breaks", bFar, aFar, cBreaks) + fmt(", leader near again after %ld ms, lost %ld", (long)(back - t0 - 10000), (long)lostJump));
}
static void scAsym() {                                          // 6 dB between the directions: both agree; swapping ids barely matters
  int64_t when[2] = { 0, 0 }; bool agree = true;
  for (int sw = 0; sw < 2; sw++) {
    Sim s(20); const int a = s.add(sw ? 'B' : 'A'), b = s.add(sw ? 'A' : 'B', 0, true);
    s.cm = [](int, int, int64_t t) { return (int)(t < 30000 ? 200 : t < 120000 ? 200 - (t - 30000) * 170 / 90000 : 30); };
    s.run(150000); agree = agree && s.nearOf(a, b) && s.nearOf(b, a);
    when[sw] = s.firstT(s.d[a].L, s.d[b].L, E_NEAR);
  }
  report("radio_asym", agree && when[0] > 0 && when[1] > 0 && llabs(when[0] - when[1]) <= 3000, fmt("near at %ld and %ld ms", (long)when[0], (long)when[1]));
}
static void scChain(FILE *log) {                                // A-B and B-C close, A-C further: one group, the same leader everywhere
  Sim s(21); s.add('A'); s.add('B', 0, true); s.add('C');
  s.gain = [](int x, int y, int64_t) { const int lo = x < y ? x : y, hi = x < y ? y : x; return (lo == 0 && hi == 2) ? -55 : -38; };
  s.run(90000);
  bool ok = true; for (int k = 0; k < 3; k++) ok = ok && s.d[k].r.grpN == 3 && !memcmp(s.d[k].r.grpLead, s.d[0].r.me.id, 6);
  ok = ok && !s.nearOf(0, 2);
  if (log) printEvents("chain", s, log);
  report("radio_chain", ok, fmt("groups %d %d %d", s.d[0].r.grpN, s.d[1].r.grpN, s.d[2].r.grpN));
}
static void scCrowd() {                                         // 20 strangers 3-10 m away, a friend at 30 cm
  Sim s(22); const int me = s.add('A'), fr = s.add('B', 0, true);
  for (int k = 0; k < 20; k++) s.add((char)('C' + k));
  s.cm = [](int x, int y, int64_t) { if ((x == 0 && y == 1) || (x == 1 && y == 0)) return 30; return 300 + (x * 37 + y * 53) % 700; };
  s.run(120000); const uint32_t ev0 = s.d[me].r.st.evicted; const int row0 = s.row(me, fr); s.run(300000);
  const bool ok = s.nearOf(me, fr) && s.row(me, fr) == row0 && s.count('A', 'B', E_FAR) == 0 && s.d[me].r.st.admDrop > 0 && (s.d[me].r.st.evicted - ev0) <= 6 * 3;
  report("radio_crowd", ok, fmt("near %d, adm_drop %ld, evicted in 3 min %ld", s.nearOf(me, fr), (long)s.d[me].r.st.admDrop, (long)(s.d[me].r.st.evicted - ev0)));
  (void)fr;
}
static void scFlood() {                                         // 1000 made-up doors a second, and a spoofer counting fast
  Sim s(23); const int a = s.add('A'), b = s.add('B', 0, true); s.cm = [](int, int, int64_t) { return 30; };
  s.run(60000); Rng r; r.s = 99; const int row0 = s.row(a, b);
  for (int64_t t = s.t; s.t < t + 60000;) {
    s.tick(); s.t++;
    Me m; m.id[0] = 0x02; for (int k = 1; k < 6; k++) m.id[k] = (uint8_t)r.next(); m.boot = (uint16_t)r.next();
    uint8_t f[MAX_FRAME]; const int n = writeHello(m, nullptr, 0, f); stamp(f, (uint16_t)r.next(), (uint32_t)r.next(), false);
    s.inject(a, f, n, AIR, -20 - (int)(r.next() % 40), m.id);
  }
  const bool held = s.nearOf(a, b) && s.count('A', 'B', E_FAR) == 0 && s.row(a, b) == row0;
  // someone forging B's own address (unencrypted broadcast can't stop that): A may lose B, but nothing else breaks
  for (int64_t t = s.t; s.t < t + 60000;) {
    s.tick(); s.t++;
    uint8_t f[MAX_FRAME]; Me sp = s.d[b].r.me; sp.boot = 7; const int n2 = writeHello(sp, nullptr, 0, f); stamp(f, (uint16_t)(s.t * 3), 0, false);
    s.inject(a, f, n2, AIR, -90, s.d[b].r.me.id);
  }
  s.run(s.t + 60000); const bool back = s.nearOf(a, b);           // the forger stops: B is near again
  report("radio_flood", held && back, fmt("near through the flood (same row) %d, near again after the forger %d", held, back));
}
static void scLan() {                                           // heard both ways: one row; over Wi-Fi alone: present, never near
  Sim s(24); const int a = s.add('A'), b = s.add('B', 0, true); s.cm = [](int, int, int64_t) { return 30; };
  s.run(60000); int rows = 0; for (auto &q : s.d[a].r.p) if (q.shown != S_EMPTY) rows++;
  const int r = s.row(a, b); const bool both = r >= 0 && s.d[a].r.p[r].via == (AIR | LAN);
  const uint32_t lost0 = s.d[a].r.p[r].lost, got0 = s.d[a].r.p[r].got;
  Sim u(25); const int c = u.add('A'), e = u.add('B', 0, true); u.cm = [](int, int, int64_t) { return 30; }; u.d[e].ch = 11; u.run(120000);
  const int r2 = u.row(c, e); const bool lanOnly = u.shown(c, e) == S_LAN && r2 >= 0 && u.d[c].r.p[r2].gn == 0 && !u.nearOf(c, e);
  report("radio_lan", rows == 1 && both && lanOnly && got0 > 50 && lost0 < got0 / 5, fmt("rows %d, both ways %d, wifi only %d", rows, both, lanOnly));
}
static void scLanForge() {                                      // a frame on the Wi-Fi with B's id, claiming B says NEAR to A
  Sim s(26); const int a = s.add('A'), b = s.add('B', 0, true); s.cm = [](int, int, int64_t) { return 400; };
  s.run(60000);
  int changed = 0;
  for (int k = 0; k < 400; k++) {                             // B's words for A forged at A, then A's words for B forged at B
    const int to = k < 200 ? a : b, as = k < 200 ? b : a; Me m = s.d[as].r.me; Pair p; memcpy(p.id, s.d[to].r.me.id, 6);
    p.med = -20; p.p75 = -20; p.heard = 20; p.word = mkW(W_NEAR, 9);
    uint8_t f[MAX_FRAME]; const int n = writeHello(m, &p, 1, f); stamp(f, (uint16_t)(1000 + k), 0, false);
    const int r = s.row(to, as); Peer before; if (r >= 0) before = s.d[to].r.p[r];
    s.inject(to, f, n, LAN, 0, nullptr);
    if (r >= 0) { const Peer &q = s.d[to].r.p[r]; if (q.eT != before.eT || q.eMed != before.eMed || q.nWords != before.nWords || memcmp(q.words, before.words, sizeof q.words)) changed++; }
    s.run(s.t + 300);
  }
  report("radio_lanforge", !changed && !s.nearOf(a, b) && s.count('A', 'B', E_NEAR) == 0 && s.count('B', 'A', E_NEAR) == 0, fmt("frames that changed words or echoes %ld, near events %ld", changed, s.count('A', 'B', E_NEAR)));
}
static void scSpoof() {
  Sim s(27); const int a = s.add('B'); s.run(5000);             // a radio frame whose sender differs from its id
  Me m; m.id[0] = 0x02; m.id[5] = 0x55; uint8_t f[MAX_FRAME]; const int n = writeHello(m, nullptr, 0, f); uint8_t other[6] = { 0x02, 0, 0, 0, 0, 0x66 };
  s.inject(a, f, n, AIR, -30, other); const bool counted = s.d[a].r.st.spoof == 1 && s.d[a].r.find(m.id) < 0;
  // a far door with a lower id says we are near: B (the follower) hears it far away and says no
  Sim u(28); const int fa = u.add('A'), b = u.add('B', 0, true); u.cm = [](int, int, int64_t) { return 600; };
  lie(u, 'A', b); u.run(140000);                               // A lies: it claims B's signal is strong and decides NEAR
  report("radio_spoof", counted && !u.nearOf(b, fa) && u.count('B', 'A', E_NEAR) == 0, fmt("spoof counted %d, near at B %ld", counted, u.count('B', 'A', E_NEAR)));
}
static void scTouch() {
  Sim s(29); const int a = s.add('A'), b = s.add('B', 0, true); s.cm = [](int, int, int64_t) { return 30; };
  s.run(20000); const int r = s.row(a, b);
  // B's hand on its glass: B's hellos say TOUCHED; A takes no samples from them
  s.d[b].r.quiet(s.d[b].local(s.t)); s.run(s.d[b].nextStep + 1);           // B's next hello says TOUCHED
  uint32_t ls = s.d[a].r.p[r].lastSample, g0 = s.d[a].r.p[r].got; s.run(s.t + 1500);
  const bool none1 = s.d[a].r.p[r].got > g0 && s.d[a].r.p[r].lastSample == ls;
  s.run(s.t + 3000);                                            // and later it measures again
  const bool again = s.d[a].r.p[r].lastSample != ls;
  // A's own hand: A drops its last 2 s of samples and takes none for 2 s
  s.d[a].r.quiet(s.d[a].local(s.t)); ls = s.d[a].r.p[r].lastSample; g0 = s.d[a].r.p[r].got; s.run(s.t + 1800);
  const bool none2 = s.d[a].r.p[r].got > g0 && s.d[a].r.p[r].lastSample == ls;
  (void)again;
  report("radio_touch", none1 && none2 && again, fmt("sender touched %d, receiver touched %d", none1, none2));
}
static void scClock() {                                          // +-60 ppm, random offsets: the offset estimate is close
  Sim s(30); const int a = s.add('A'), b = s.add('B', 0, true); s.cm = [](int, int, int64_t) { return 30; };
  s.d[a].base = 123456789; s.d[a].ppm = 60; s.d[b].base = 987654; s.d[b].ppm = -60; s.latMax = 10;   // copies 1-10 ms on the way
  s.run(20000); long worst = 0, worstSum = 0; bool ok = true;
  for (int k = 0; k < 120; k++) {                                // every half second for a minute: the copy that took least time wins
    s.run(s.t + 500); const int ra = s.row(a, b), rb = s.row(b, a);
    const int32_t truth = (int32_t)(s.d[b].local(s.t) - s.d[a].local(s.t));    // B's clock minus A's, now
    const int32_t ab = (int32_t)s.d[a].r.p[ra].off, ba = (int32_t)s.d[b].r.p[rb].off;
    const long err = (long)ab - truth, sum = (long)ab + ba; if (labs(err) > labs(worst)) worst = err; if (sum < worstSum) worstSum = sum;
    ok = ok && labs(err) <= 6 && sum >= -10 && sum <= 1;      // (taking the latest copy: errors to -10, sums to -20)
  }
  report("radio_clock", ok, fmt("worst error %ld ms, worst sum %ld ms", worst, worstSum));
}

static void scGroups(FILE *log) {
  auto chain = [](Sim &s, int bc) { s.add('A'); s.add('B', 0, true); s.add('C');
    s.gain = [bc](int x, int y, int64_t) { const int lo = x < y ? x : y, hi = x < y ? y : x; return (lo == 0 && hi == 2) ? -55 : (lo == 1 && hi == 2) ? bc : -38; }; };
  // heard but not near: B-C weak. A and B are a group, C is alone and leads itself
  Sim s(40); chain(s, -70); s.run(90000);
  const bool split = s.d[0].r.grpN == 2 && s.d[1].r.grpN == 2 && s.d[2].r.grpN == 1 && !memcmp(s.d[2].r.grpLead, s.d[2].r.me.id, 6);
  // the middle door leaves a chain: the two ends are alone again within the radio-lost time
  Sim u(41); chain(u, -38); u.run(90000); const bool whole = u.d[0].r.grpN == 3 && u.d[2].r.grpN == 3;
  u.d[1].plugged = false; const int64_t t0 = u.t; u.run(t0 + 21000);
  const bool apart = u.d[0].r.grpN == 1 && u.d[2].r.grpN == 1 && u.firstT('A', '-', E_GROUP, t0) > 0 && u.firstT('C', '-', E_GROUP, t0) > 0;
  // a chain in a crowd of 7 doors in the middle band: all three still see the same group with the same leader
  Sim w(42); w.add('A'); w.add('B', 0, true); w.add('C'); for (int k = 0; k < 7; k++) w.add((char)('D' + k));
  w.gain = [](int x, int y, int64_t) { const int lo = x < y ? x : y, hi = x < y ? y : x; if (hi >= 3) return -48; return (lo == 0 && hi == 2) ? -55 : -38; };
  bool crowd = true; for (int64_t t = 60000; t <= 300000; t += 30000) { w.run(t); for (int k = 0; k < 3; k++) crowd = crowd && w.d[k].r.grpN == 3 && !memcmp(w.d[k].r.grpLead, w.d[0].r.me.id, 6); }
  if (log) printEvents("chain, middle leaves", u, log);
  report("radio_groups", split && whole && apart && crowd, fmt("heard-not-near split %d, middle leaves %d, chain in a crowd %d", split, whole && apart, crowd));
}
static void scLateNo() {                                        // the follower takes back its yes when carried away
  Sim s(43); const int a = s.add('A'), b = s.add('B', 0, true); s.d[a].r.tune.out = -127;      // A would never leave by itself
  s.cm = [](int, int, int64_t t) { return t < 60000 ? 30 : 600; }; s.run(120000);
  const int64_t fb = s.firstT('B', 'A', E_FAR), fa = s.firstT('A', 'B', E_FAR);
  // a lying leader with B 250 cm away: B's own median there is below in - veto (but above in - 2 x veto): B says no
  Sim u(44); const int la = u.add('A'), lb = u.add('B', 0, true); u.cm = [](int, int, int64_t) { return 250; };
  lie(u, 'A', lb); u.run(140000);
  const int br = u.row(lb, la); const int own = br >= 0 ? u.d[lb].r.p[br].med : 0;
  report("radio_lateno", fb > 0 && fb - 60000 <= 17000 && fa > 0 && fa - fb <= 7000 && !u.nearOf(lb, la) && own < -55 && own > -65,
         fmt("B no after %ld ms, A far %ld ms later; liar at 250 cm (B's own %ld)", (long)(fb - 60000), (long)(fa - fb), own));
}
static void scLiar() {                                          // a far stranger with a higher id echoes a made-up strong signal of me
  int nears = 0;
  const int lies[] = { 127, -2, -20 };
  for (int lie : lies) {
    Sim s(45); const int a = s.add('A'), x = s.add('Z', 0, true); s.cm = [](int, int, int64_t) { return 1000; };
    const uint8_t *aid = s.d[a].r.me.id;
    s.patch = [aid, lie](Door &D) {
      if (D.L != 'Z') return; const int r = D.r.find(aid); if (r < 0) return;
      for (int k = 0; k < D.tx[O_NPAIRS]; k++) { uint8_t *e = D.tx + HLEN_HELLO + k * PLEN; if (!memcmp(e, aid, 6)) { e[6] = e[7] = (uint8_t)lie; e[9] = Radio::held(D.r.p[r], D.r.me.id); } }
    };
    s.run(180000); if (s.nearOf(a, x) || s.count('A', 'Z', E_NEAR)) nears++;
  }
  report("radio_liar", nears == 0, fmt("lies believed %ld of 3", nears));
}
static void scLate() {                                          // a frame stamped a few ms after the loop read the clock
  Sim s(46); const int a = s.add('A'), b = s.add('B', 0, true); s.cm = [](int, int, int64_t) { return 30; }; s.lanBlocked = true;
  s.run(60000); const bool n0 = s.nearOf(a, b);
  uint8_t f[MAX_FRAME]; memcpy(f, s.d[b].tx, s.d[b].txN); stamp(f, (uint16_t)(s.d[b].seq + 1), s.d[b].local(s.t), false); s.d[b].seq++;
  s.d[a].r.heard(f, s.d[b].txN, AIR, -40, s.d[b].r.me.id, 0, s.d[a].local(s.t) + 3); s.d[a].r.step(s.d[a].local(s.t));
  const int64_t t0 = s.t; s.run(t0 + 15000);
  report("radio_late", n0 && s.count('A', 'B', E_FAR) == 0 && s.count('B', 'A', E_FAR) == 0 && s.count('A', 'B', E_GONE) == 0, fmt("far events %ld/%ld", s.count('A', 'B', E_FAR), s.count('B', 'A', E_FAR)));
}
static void scLanAdmit() {                                      // a host on the home Wi-Fi sends 80 made-up doors a second
  Sim s(47); const int a = s.add('A'), b = s.add('B', 0, true); s.cm = [](int, int, int64_t) { return 30; };
  s.d[b].plugged = false; s.run(20000); s.d[b].plugged = true; const int64_t t0 = s.t; Rng r; r.s = 5; int64_t seen = -1;
  while (s.t < t0 + 60000) {
    s.tick(); s.t++;
    if (s.t % 12 == 0) { Me m; m.id[0] = 0x02; for (int k = 1; k < 6; k++) m.id[k] = (uint8_t)r.next(); uint8_t f[MAX_FRAME]; const int n = writeHello(m, nullptr, 0, f); s.inject(a, f, n, LAN, 0, nullptr); }
    if (seen < 0) { const uint8_t sh = s.shown(a, b); if (sh == S_FAR || sh == S_NEAR) seen = s.t - t0; }
  }
  report("radio_lanadmit", seen >= 0 && seen <= 5000, fmt("the door 30 cm away counted after %ld ms", (long)seen));
}
static void scByeNew() {                                        // a goodbye from a door never announced: no event, row freed
  Sim s(48); const int a = s.add('A'), b = s.add('B', 0, true); s.lanBlocked = true; s.d[b].plugged = false; s.run(5000);
  uint8_t f[MAX_FRAME]; Me m = s.d[b].r.me; int n = writeHello(m, nullptr, 0, f); stamp(f, 1, 0, false); s.inject(a, f, n, AIR, -40, m.id);
  n = writeBye(m, BYE_RESTART, f); stamp(f, 1, 0, false); s.inject(a, f, n, AIR, -40, m.id); s.run(6000);
  report("radio_byenew", s.evs.size() == 0 && s.row(a, b) < 0, fmt("events %ld", (long)s.evs.size()));
}
static void scMute() {                                          // B stops sending (it still listens): it stops claiming near too
  Sim s(49); const int a = s.add('A'), b = s.add('B', 0, true), c = s.add('C');
  s.cm = [](int x, int y, int64_t) { return (x == 2 || y == 2) ? 300 : 30; };
  s.run(60000); s.d[b].mute = true; s.run(110000);
  const int r = s.row(b, a); const bool dropped = r >= 0 && wSt(s.d[b].r.p[r].mine) != W_NEAR && !s.d[b].r.isProtected(s.d[b].r.p[r]);
  s.d[b].mute = false; s.run(200000);
  report("radio_mute", dropped && s.nearOf(a, b) && s.nearOf(b, a), fmt("B stopped claiming near %d, near again %d", dropped, s.nearOf(a, b)));
  (void)c;
}
static void scBlock() {                                        // a near pair, someone stands between them for 9 s every 2 minutes
  Sim s(51); s.add('A'); s.add('B', 0, true);
  s.gain = [](int, int to, int64_t t) { const int g = -40 + (to == 1 ? 4 : 0); return (t > 60000 && t % 120000 < 9000) ? g - 20 : g; };
  s.run(1260000);
  report("radio_block", s.count('A', 'B', E_NEAR) == 1 && s.count('A', 'B', E_FAR) == 0, fmt("near %ld, far %ld in 20 min", s.count('A', 'B', E_NEAR), s.count('A', 'B', E_FAR)));
}
static void scVisit() {                                         // 150 cm apart; carried past each other at 20 cm for 4 s every 2 minutes
  // (from about 5 s on a pass counts: the median over 10 s then stays strong for longer than the 3 s wait)
  Sim s(52); s.add('A'); s.add('B', 0, true);
  s.cm = [](int, int, int64_t t) { return (t > 60000 && t % 120000 < 4000) ? 20 : 150; };
  s.run(1260000);
  report("radio_visit", s.count('A', 'B', E_NEAR) == 0, fmt("near %ld in 20 min", s.count('A', 'B', E_NEAR)));
}
static void scBackoff() {                                       // the leader thinks near, the follower doesn't: no rapid re-asking
  Sim s(53); const int a = s.add('A'), b = s.add('B', 0, true); s.d[a].r.tune.in = -62; s.d[a].r.tune.out = -70;    // A's own, looser line
  s.gain = [](int, int to, int64_t) { return to == 0 ? -42 : -58; };   // A hears B well, B hears A badly (B says no below -55)
  s.run(30000); const int r = s.row(a, b); int changes = 0; uint8_t last = s.d[a].r.p[r].mine;
  while (s.t < 330000) { s.tick(); s.t++; if (s.d[a].r.p[r].mine != last) { changes++; last = s.d[a].r.p[r].mine; } }
  report("radio_backoff", changes <= 25 && changes >= 4 && s.count('A', 'B', E_NEAR) == 0, fmt("A changed its word %ld times in 5 min, near %ld", changes, s.count('A', 'B', E_NEAR)));
}
static void scReturn() {                                        // a near pair; B silent for 25 s, back 100 cm away: not near
  Sim s(54); const int a = s.add('A'), b = s.add('B', 0, true); s.lanBlocked = true;
  s.gain = [](int, int to, int64_t t) { return (t < 60000 ? -38 : -49) + (to == 1 ? 4 : 0); };   // after: between in and out
  s.run(60000); const bool n0 = s.nearOf(a, b); s.d[b].ch = 0; s.run(85000); s.d[b].ch = 6; s.run(160000);
  report("radio_return", n0 && !s.nearOf(a, b) && !s.nearOf(b, a) && s.count('A', 'B', E_NEAR) == 1, fmt("near before %d, near after %d", n0, s.nearOf(a, b)));
}
static void scProtect() {                                      // a near friend weaker than strangers that don't pair: it keeps its place
  Sim s(55); const int a = s.add('A'), b = s.add('B', 0, true);
  for (int k = 0; k < 12; k++) { const int x = s.add((char)('C' + k)); s.d[x].r.me.caps = 0; if (k >= 6) s.d[x].plugged = false; }
  s.gain = [](int x, int y, int64_t) { const int lo = x < y ? x : y, hi = x < y ? y : x; if (lo == 0 && hi == 1) return y == 1 ? -38 : -42; return hi >= 8 ? -30 : -38; };
  s.run(60000); const bool n0 = s.nearOf(a, b); const int row0 = s.row(a, b);
  for (int k = 8; k < 14; k++) s.d[k].plugged = true;          // stronger strangers arrive
  s.run(240000);
  report("radio_protect", n0 && s.nearOf(a, b) && s.row(a, b) == row0 && s.count('A', 'B', E_FAR) == 0 && s.d[a].r.st.evicted > 0,
         fmt("friend kept its row %d, evicted strangers %ld", s.row(a, b) == row0, (long)s.d[a].r.st.evicted));
}
static void scCal(const char *trace) {                         // the measured session through the shipped thresholds
  segs.clear(); calNear = calFar = 0; const Tune t;
  if (replay(trace, t.in, t.out, true)) { report("radio_cal", false, "no trace"); return; }
  bool still = true; for (auto &g : segs) if (g.name.rfind("at_", 0) == 0 && g.name != "at_200" && g.changes) still = false;   // (at 200 they were carried back early)
  report("radio_cal", still && calNear == 2 && calFar == 1, fmt("near %ld, far %ld, still at every distance %d", calNear, calFar, still));
}
// hello and goodbye (greet.h) driven by the doors' own events: each door gets one hello when they come near, the
// lower id first and the other 1.5 s later; one goodbye when carried apart after staying; nothing for a short pass;
// no second hello within 10 minutes
struct GreetLog { char door; uint8_t kind; int64_t t; };
static std::vector<GreetLog> greetRun(Sim &s, int64_t until) {
  std::vector<greet::Greeter> g(s.d.size()); std::vector<GreetLog> out; size_t seen = 0;
  while (s.t < until) {
    s.tick(); s.t++;
    for (; seen < s.evs.size(); seen++) {
      const Ev2 &e = s.evs[seen]; const int i = (int)(std::string("ABCDEFGHIJ").find(e.door)), o = (int)(std::string("ABCDEFGHIJ").find(e.other));
      if (i < 0 || o < 0 || o >= (int)s.d.size()) continue;
      if (e.kind == E_NEAR) g[i].nearNow(s.d[o].r.me.id, s.d[i].r.grpRank, memcmp(s.d[i].r.me.id, s.d[o].r.me.id, 6) < 0, (uint32_t)s.t);
      else if (e.kind == E_FAR || e.kind == E_GONE || e.kind == E_BYE) g[i].farNow(s.d[o].r.me.id, (uint32_t)s.t);
    }
    for (size_t i = 0; i < s.d.size(); i++) if (const uint8_t k = g[i].due((uint32_t)s.t)) out.push_back({ s.d[i].L, k, s.t });
  }
  return out;
}
static void scGreet() {
  // carried together at 60 s, apart at 150 s
  Sim s(56); s.add('A'); s.add('B', 0, true); s.cm = [](int, int, int64_t t) { return t > 60000 && t < 150000 ? 30 : 300; };
  const auto L = greetRun(s, 200000);
  int64_t hA = -1, hB = -1, bA = -1, bB = -1; int n = 0;
  for (auto &x : L) { n++; if (x.kind == greet::HELLO) (x.door == 'A' ? hA : hB) = x.t; else (x.door == 'A' ? bA : bB) = x.t; }
  const bool pair = n == 4 && hA > 0 && hB > 0 && hB - hA >= 1000 && hB - hA <= 2500 && bA > 150000 && bB > 150000;
  // a short pass at 60 s (8 s close): a hello may come, no goodbye
  Sim u(57); u.add('A'); u.add('B', 0, true); u.cm = [](int, int, int64_t t) { return t > 60000 && t < 68000 ? 20 : 300; };
  int byes = 0; for (auto &x : greetRun(u, 120000)) if (x.kind == greet::BYE) byes++;
  // together, apart, together again within 10 minutes: one hello each
  Sim w(58); w.add('A'); w.add('B', 0, true); w.cm = [](int, int, int64_t t) { return (t > 30000 && t < 120000) || t > 200000 ? 30 : 300; };
  int hellos = 0; for (auto &x : greetRun(w, 300000)) if (x.kind == greet::HELLO) hellos++;
  report("radio_greet", pair && byes == 0 && hellos == 2, fmt("hello A %ld ms, B after A %ld ms; pass-by goodbyes %ld", (long)hA, (long)(hB - hA), byes) + fmt("; hellos when back within 10 min %ld", hellos));
}
static void scEdge() {                                          // two doors at the edge of radio range for an hour, Wi-Fi on
  Sim s(50); s.add('A'); s.add('B', 0, true); s.cm = [](int, int, int64_t) { return 900; }; s.extraLoss = 93; s.run(3600000);
  const int lanEv = s.count('A', 'B', E_LAN) + s.count('B', 'A', E_LAN);
  report("radio_edge", lanEv <= 20 && s.count('A', 'B', E_NEAR) == 0, fmt("'wifi only' events in 1 h %ld", lanEv));
}

// ---------------------------------------------------------------- wire format
static int golden(uint8_t *f) {
  Me m; const uint8_t id[6] = { 0x02, 0, 0, 0, 0, 0x01 }; memcpy(m.id, id, 6); m.boot = 0x0102; strcpy(m.name, "Juniper");
  m.outfit = 2; m.cat = 1; m.size = 240; m.ch = 6; m.bss = 0x3f2a; m.txq = 80; m.trim = 0; m.caps = C_NEAR;
  Pair p; const uint8_t pid[6] = { 0x02, 0, 0, 0, 0, 0x02 }; memcpy(p.id, pid, 6); p.med = -44; p.p75 = -41; p.heard = 19; p.word = mkW(W_NEAR, 5);
  const int n = writeHello(m, &p, 1, f); stamp(f, 0x1234, 0x89abcdef, false); return n;
}
static std::string hexOf(const uint8_t *f, int n) { std::string s; char b[4]; for (int i = 0; i < n; i++) { snprintf(b, sizeof b, "%02x", f[i]); s += b; if (i % 32 == 31 || i == n - 1) s += "\n"; } return s; }
static void scWire(const char *goldenPath) {
  uint8_t f[MAX_FRAME]; const int n = golden(f); const std::string h = hexOf(f, n);
  std::string want; if (FILE *g = fopen(goldenPath, "r")) { char b[256]; while (fgets(b, sizeof b, g)) want += b; fclose(g); }
  Frame fr; const bool back = readFrame(f, n, fr) == FR_OK && fr.npairs == 1 && !strcmp(fr.name, "Juniper") && fr.pairs[0].med == -44 && fr.seq == 0x1234 && fr.clk == 0x89abcdefu;
  report("radio_wire", h == want && back, h != want ? "differs from tests/radio/hello_v1.hex" : back ? "" : "read back wrong");
}
// the visit section in the tail (docs/VISITS.md section 7; visit.h gives the 14 bytes their meaning)
static int goldenVisit(uint8_t *f) {
  Me m; const uint8_t id[6] = { 0x02, 0, 0, 0, 0, 0x01 }; memcpy(m.id, id, 6); m.boot = 0x0102; strcpy(m.name, "Juniper");
  m.outfit = 2; m.cat = 1; m.size = 240; m.ch = 6; m.bss = 0x3f2a; m.txq = 80; m.trim = 0; m.caps = C_NEAR | C_VISIT;
  Pair p; const uint8_t pid[6] = { 0x02, 0, 0, 0, 0, 0x02 }; memcpy(p.id, pid, 6); p.med = -44; p.p75 = -41; p.heard = 19; p.word = mkW(W_NEAR, 5);
  uint8_t tail[TAIL_MAX] = { SEC_VISIT, VIS_LEN, 0x02, 0, 0, 0, 0, 0x02, 7, 2, 1 }; put32(tail + 2 + 9, 0x89abe000u); tail[2 + 13] = 18;   // OUT, visit 7, to door 2
  const int n = writeHello(m, &p, 1, f, tail, TAIL_MAX); stamp(f, 0x1234, 0x89abcdef, false); return n;
}
static void scVisitWire(const char *goldenPath) {
  uint8_t f[MAX_FRAME]; const int n = goldenVisit(f); const std::string h = hexOf(f, n);
  std::string want; if (FILE *g = fopen(goldenPath, "r")) { char b[256]; while (fgets(b, sizeof b, g)) want += b; fclose(g); }
  const uint8_t me[6] = { 0x02, 0, 0, 0, 0, 0x02 }, from[6] = { 0x02, 0, 0, 0, 0, 0x01 };
  auto hear = [&](const uint8_t *fr, int len, uint8_t via, Peer &out) {      // the frame four times (new numbers), as the door would hear it
    Radio r; r.begin(me, 1, 1, 0); uint8_t b[MAX_FRAME + 40]; memcpy(b, fr, len);
    for (int k = 0; k < 4; k++) { put16(b + O_SEQ, (uint16_t)(0x1234 + k)); r.heard(b, len, via, -40, via == AIR ? from : nullptr, 0, 1000 + k * 500); }
    const int i = r.find(from); if (i < 0) return false; out = r.p[i]; return true;
  };
  Peer q; std::string bad;
  if (h != want) bad += "differs from tests/radio/hello_visit.hex; ";
  // read back: the section, and its moment in my clock (the sender's clock was 0x89abcdef when I heard it at 1000)
  if (!hear(f, n, AIR, q) || !q.visOn || q.vis[6] != 7 || q.vis[7] != 2 || q.visAt != (((0x89abe000u - q.off)) | 1) || (int32_t)(q.visAt - 1000) != (int32_t)(0x89abe000u - 0x89abcdefu)) bad += "read back wrong; ";
  if (!hear(f, n, LAN, q) || q.visOn) bad += "read from the home Wi-Fi; ";
  { uint8_t g[MAX_FRAME]; memcpy(g, f, n); put32(g + n - 5, 0x89abcdefu + 61000); if (!hear(g, n, AIR, q) || !q.visOn || q.visAt) bad += "a moment over a minute away believed; "; }
  { uint8_t g[MAX_FRAME]; memcpy(g, f, n); g[n - VIS_LEN - 1] = 30; if (!hear(g, n, AIR, q) || q.visOn) bad += "a section longer than the frame read; "; }
  { uint8_t g[MAX_FRAME]; memcpy(g, f, n); if (!hear(g, n - 3, AIR, q) || q.visOn) bad += "a section cut short read; "; }
  { uint8_t g[MAX_FRAME]; memcpy(g, f, n - TAIL_MAX); int k = n - TAIL_MAX; g[k++] = 9; g[k++] = 3; g[k++] = 1; g[k++] = 2; g[k++] = 3;       // an unknown section first, then a longer visit section
    g[k++] = SEC_VISIT; g[k++] = VIS_LEN + 4; memcpy(g + k, f + n - VIS_LEN, VIS_LEN); k += VIS_LEN; memset(g + k, 0xEE, 4); k += 4;
    if (!hear(g, k, AIR, q) || !q.visOn || q.vis[6] != 7 || q.vis[13] != 18) bad += "after an unknown section, or longer: not read; "; }
  { // ten pairs listed (this door reads eight): the tail is after the tenth
    uint8_t g[MAX_FRAME]; memcpy(g, f, HLEN_HELLO); g[O_NPAIRS] = 10; int k = HLEN_HELLO;
    for (int i = 0; i < 10; i++) { memcpy(g + k, f + HLEN_HELLO, PLEN); g[k + 5] = (uint8_t)(0x10 + i); k += PLEN; }
    memcpy(g + k, f + n - TAIL_MAX, TAIL_MAX); k += TAIL_MAX;
    Frame fr; if (readFrame(g, k, fr) != FR_OK || fr.npairs != 8 || fr.tailLen != TAIL_MAX || !hear(g, k, AIR, q) || !q.visOn || q.vis[6] != 7) bad += "ten pairs: tail not found; "; }
  { // the pairs are the ones the hello lists, not as many as fit: a section of a later type (2, even, so its first bytes
    // would pass for a door's id) after the one pair is not read as a second pair
    uint8_t g[MAX_FRAME]; memcpy(g, f, n - TAIL_MAX); int k = n - TAIL_MAX; g[k++] = 2; g[k++] = 14; for (int i = 0; i < 14; i++) g[k++] = (uint8_t)(0x20 + i);
    Frame fr; if (readFrame(g, k, fr) != FR_OK || fr.npairs != 1 || fr.tailLen != TAIL_MAX) bad += "a section after the pairs read as a pair; "; }
  { // three pairs listed, the frame cut inside the third: two pairs, no tail (its bytes are not taken for sections)
    uint8_t g[MAX_FRAME]; memcpy(g, f, HLEN_HELLO); g[O_NPAIRS] = 3; int k = HLEN_HELLO;
    for (int i = 0; i < 3; i++) { memcpy(g + k, f + HLEN_HELLO, PLEN); g[k + 5] = (uint8_t)(0x10 + i); k += PLEN; }
    g[k - 6] = SEC_VISIT; Frame fr; if (readFrame(g, k - 4, fr) != FR_OK || fr.npairs != 2 || fr.tailLen != 0) bad += "a pair cut short: read as a tail; "; }
  { Radio r; r.begin(me, 1, 1, 0); uint8_t v[VIS_LEN] = { 2, 0, 0, 0, 0, 1, 9, 1, 1 }; const bool c1 = r.setVisit(v), c2 = r.setVisit(v); uint8_t o[MAX_FRAME]; const int on = r.hello(o, 0);
    const bool c3 = r.setVisit(nullptr); const int off = r.hello(o, 0);
    if (!c1 || c2 || !c3 || on != HLEN_HELLO + TAIL_MAX || off != HLEN_HELLO) bad += "setVisit; ";
    // begin (a restart of the radio) leaves no section behind: the hellos after it carry none until setVisit is called again
    r.setVisit(v); r.begin(me, 2, 1, 0); if (r.hello(o, 0) != HLEN_HELLO) bad += "a section kept through begin; "; }
  // the minute around the frame's own clock, both ways and at its edges; a moment of 0 is none (the section still counts)
  for (int32_t d : { -60001, -60000, -59000, 59000, 60000, 60001 }) {
    uint8_t g[MAX_FRAME]; memcpy(g, f, n); put32(g + n - 5, 0x89abcdefu + (uint32_t)d); const bool want = d >= -60000 && d <= 60000;
    if (!hear(g, n, AIR, q) || !q.visOn || (q.visAt != 0) != want || (want && q.visAt != ((uint32_t)(1000 + d) | 1))) { bad += fmt("a moment %ld ms from the frame's clock ", d) + (want ? "not believed; " : "believed; "); break; } }
  { uint8_t g[MAX_FRAME]; memcpy(g, f, n); put32(g + n - 5, 0); if (!hear(g, n, AIR, q) || !q.visOn || q.visAt) bad += "a moment of 0 taken as one; "; }
  { // type 0 ends the sections: a visit section after the end mark is not read
    uint8_t g[MAX_FRAME]; memcpy(g, f, n - TAIL_MAX); int k = n - TAIL_MAX; g[k++] = 0; g[k++] = 0; memcpy(g + k, f + n - TAIL_MAX, TAIL_MAX); k += TAIL_MAX;
    if (!hear(g, k, AIR, q) || q.visOn) bad += "a section after the end mark read; "; }
  { // two visit sections in one hello: the first is the one, and the hello counts once
    uint8_t g[MAX_FRAME]; memcpy(g, f, n); memcpy(g + n, f + n - TAIL_MAX, TAIL_MAX); g[n + 2 + 6] = 99; g[n + 2 + 7] = 3;
    if (!hear(g, n + TAIL_MAX, AIR, q) || !q.visOn || q.vis[6] != 7 || q.vis[7] != 2 || q.visN != 4) bad += "two visit sections: not the first, or counted twice; "; }
  { // a visit section one byte too short (13): not read, though it is whole
    uint8_t g[MAX_FRAME]; memcpy(g, f, n - 1); g[n - TAIL_MAX + 1] = VIS_LEN - 1; if (!hear(g, n - 1, AIR, q) || q.visOn) bad += "a 13-byte visit section read; "; }
  { // writeHello takes at most TAIL_MAX bytes of tail: a longer one is left out whole, not cut
    Me m; m.id[0] = 2; m.id[5] = 1; uint8_t big[32] = { SEC_VISIT, 30 }; uint8_t o[MAX_FRAME + 64];
    if (writeHello(m, nullptr, 0, o, big, 32) != HLEN_HELLO || writeHello(m, nullptr, 0, o, big, TAIL_MAX) != HLEN_HELLO + TAIL_MAX) bad += "a tail over TAIL_MAX written; "; }
  { // eight pairs and the section: 144 bytes from hello(), and another door reads all eight and the section
    Radio r; r.begin(from, 1, 3, 0); uint32_t t = 1000;
    for (int d = 0; d < MAX_PEERS; d++) { Me m; m.id[0] = 2; m.id[5] = (uint8_t)(0x20 + d); m.caps = C_NEAR | C_VISIT; uint8_t o[MAX_FRAME];
      const int len = writeHello(m, nullptr, 0, o); for (int k = 0; k < 4; k++, t += 500) { stamp(o, (uint16_t)k, t, false); r.heard(o, len, AIR, -50 - d, m.id, 0, t); }
      r.step(t); }
    uint8_t v[VIS_LEN] = { 2, 0, 0, 0, 0, 0x20, 5, 1, 0 }; r.setVisit(v); uint8_t o[MAX_FRAME]; const int len = r.hello(o, t); stamp(o, 1, t, false);
    Frame fr; const bool rd = readFrame(o, len, fr) == FR_OK && fr.npairs == MAX_PAIRS && fr.tailLen == TAIL_MAX;
    Radio x; x.begin(me, 1, 4, 0); for (int k = 0; k < 4; k++) { stamp(o, (uint16_t)(1 + k), t + k * 500, false); x.heard(o, len, AIR, -40, from, 0, 5000 + k * 500); }
    const int i = x.find(from);
    if (len != HLEN_HELLO + MAX_PAIRS * PLEN + TAIL_MAX || !rd || i < 0 || !x.p[i].visOn || memcmp(x.p[i].vis, v, VIS_LEN) || x.p[i].nWords != MAX_PAIRS) bad += fmt("eight pairs and the section: %ld bytes, read %d; ", len, rd); }
  report("radio_visitwire", bad.empty(), bad);
}
// The other door's section as a row keeps it, through the whole path the doors use: A's setVisit, A's hello(), stamp,
// B's heard(). visit.h reads visOn, vis and visAt, and every "the guest has gone" rule there rests on visOn going false
// again: after a hello without the section, when the radio is lost, after a goodbye. Sections come only from radio
// hellos, after the duplicate and late filter, and after the offset update (docs/VISITS.md section 7), so a copy or a
// late hello never changes them, and visAt is the moment in B's clock through the offset of the fastest hello so far.
struct VisLink {                                                // B's clock is t; A's is t + C; a hello takes `lat` ms
  Radio a, b; uint32_t C; uint16_t seq = 100; uint8_t o[MAX_FRAME]; int len = 0;
  VisLink(uint32_t c, uint32_t t0) : C(c) { const uint8_t ia[6] = { 0x02, 0, 0, 0, 0, 0x01 }, ib[6] = { 0x02, 0, 0, 0, 0, 0x02 }; a.begin(ia, 1, 1, t0 + c); b.begin(ib, 1, 2, t0); }
  const Peer *row() const { const int i = b.find(a.me.id); return i < 0 ? nullptr : &b.p[i]; }
  const Peer *hear(const uint8_t *f, int n, uint32_t at, uint8_t via = AIR) { b.heard(f, n, via, -40, via == AIR ? a.me.id : nullptr, 0, at); return row(); }
  const Peer *send(uint32_t t, uint32_t lat = 5, uint8_t via = AIR) { len = a.hello(o, t + C); stamp(o, ++seq, t + C, false); return hear(o, len, t + lat, via); }
  // my section: other door, visit number, phase, then `at` (a moment in A's clock) and one more byte
  bool set(uint8_t vid, uint8_t phase, uint32_t at, uint8_t last = 0) { uint8_t v[VIS_LEN] = { 2, 0, 0, 0, 0, 2, vid, phase, 1 }; put32(v + 9, at); v[13] = last; return a.setVisit(v); }
};
static void scVisitRow() {
  std::string bad; auto fail = [&](const std::string &w) { if (bad.find(w) == std::string::npos) bad += w + "; "; };
  auto same = [](const Peer &x, const Peer &y) { return x.visOn == y.visOn && !memcmp(x.vis, y.vis, VIS_LEN) && x.visAt == y.visAt && x.visN == y.visN && x.visT == y.visT; };
  { // the path, first hellos: the bytes setVisit gives are the bytes B keeps; the moment in B's clock is at - C plus the
    // fastest hello's time on the way (the offset is the copy that took least), from the very first hello on
    VisLink L(0x40000000u, 1000); const uint32_t at = L.C + 4000; L.set(9, 1, at, 0x5A);
    const uint32_t lats[] = { 20, 8, 30, 8, 3 }; uint32_t t = 1000, minLat = ~0u;
    for (int k = 0; k < 5; k++, t += 500) {
      const Peer *q = L.send(t, lats[k]); if (lats[k] < minLat) minLat = lats[k];
      if (!k && (L.len != HLEN_HELLO + TAIL_MAX || L.o[HLEN_HELLO] != SEC_VISIT || L.o[HLEN_HELLO + 1] != VIS_LEN || memcmp(L.o + HLEN_HELLO + 2, L.a.tail + 2, VIS_LEN))) fail("hello() does not end in the section setVisit was given");
      if (!q || !q->visOn || memcmp(q->vis, L.a.tail + 2, VIS_LEN) || q->vis[13] != 0x5A) { fail("setVisit's section not read back by another door"); break; }
      if (q->visAt != ((at - L.C + minLat) | 1)) fail(fmt("hello %ld: the moment not in my clock (%ld ms off)", k, (long)(int32_t)(q->visAt - (at - L.C + minLat))));
      if (q->visN != k + 1 || q->visT != ((t + lats[k]) | 1)) fail("visN or visT not counted per hello");
    }
    // a new phase at the same length is a change, and is sent; so is a change in the last byte alone
    const bool c1 = L.set(9, 2, at, 0x5A); const Peer *q = L.send(t, 4); t += 500;
    if (!c1 || !q || !q->visOn || q->vis[7] != 2 || q->visN != 6) fail("a new phase in setVisit not sent");
    { uint8_t v[VIS_LEN]; memcpy(v, L.a.tail + 2, VIS_LEN); v[13] = 0x5B; const bool c = L.a.setVisit(v); q = L.send(t, 4); t += 500;
      if (!c || !q || q->vis[13] != 0x5B) fail("a change in the section's last byte not sent"); }
    // no section: gone from B's row at the next hello (and not counted); back again: counted
    const uint16_t n0 = q ? q->visN : 0; L.a.setVisit(nullptr); q = L.send(t, 4); t += 500;
    if (!q || q->visOn || q->visN != n0) fail("a hello without the section does not clear it");
    q = L.send(t, 4); t += 500; if (!q || q->visOn) fail("a hello without the section does not clear it");
    L.set(9, 3, at, 0); q = L.send(t, 4); t += 500; if (!q || !q->visOn || q->vis[7] != 3 || q->visN != n0 + 1) fail("a section back again not read");
  }
  { // a moment that lands on 0 in my clock still reads as one (0 is "none")
    VisLink L(0x10000u, 1000); L.set(1, 2, L.C - 7); const Peer *q = L.send(1000, 7);
    if (!q || !q->visOn || q->visAt != 1) fail("a moment at my clock's 0 lost"); }
  { // copies and late copies: another copy of the same hello (same number) with no section or another phase, and a
    // late copy (an older number), never change the row; a late copy of an older section does not bring it back
    VisLink L(0x2000u, 1000); uint32_t t = 1000; const uint32_t at = 0x2000u + 9000; L.set(4, 2, at);
    for (int k = 0; k < 4; k++, t += 500) L.send(t, 5);
    uint8_t old[MAX_FRAME]; const int oldN = L.len; memcpy(old, L.o, oldN); const uint16_t oldSeq = L.seq;
    Peer was = *L.row();
    const Peer *q = L.hear(L.o, L.len - TAIL_MAX, t); if (!q || !same(*q, was)) fail("a copy of the same hello without the section changed the row");
    { uint8_t g[MAX_FRAME]; memcpy(g, L.o, L.len); g[HLEN_HELLO + 2 + 7] = 5; q = L.hear(g, L.len, t + 1); if (!q || !same(*q, was)) fail("a copy of the same hello with another phase changed the row"); }
    L.set(4, 3, at); q = L.send(t, 5); t += 500; was = *q;                       // a newer phase
    q = L.hear(old, oldN, t); if (!q || !same(*q, was) || q->vis[7] != 3) fail("a late copy brought an older phase back");
    { uint8_t g[MAX_FRAME]; memcpy(g, old, oldN); put16(g + O_SEQ, (uint16_t)(oldSeq - 3)); q = L.hear(g, oldN - TAIL_MAX, t + 2); if (!q || !same(*q, was)) fail("a late copy without the section cleared it"); }
    L.a.setVisit(nullptr); q = L.send(t, 5); t += 500; was = *q;                 // the section goes away; then late copies of it
    q = L.hear(old, oldN, t); if (!q || q->visOn || !same(*q, was)) fail("a late copy brought a section back");
    { uint8_t g[MAX_FRAME]; L.set(4, 3, at); const int n = L.a.hello(g, t + L.C); stamp(g, L.seq, t + L.C, false);   // the same number, with a section
      q = L.hear(g, n, t + 3); if (!q || q->visOn || !same(*q, was)) fail("a copy of the same hello brought a section back"); }
    // over the home Wi-Fi: the same hello, a newer number, with or without a section, changes nothing
    L.set(4, 4, at); q = L.send(t + 1200, 5, LAN); if (!q || q->visOn || !same(*q, was)) fail("a section read from the home Wi-Fi");
  }
  { // the sender restarts: a new boot, its clock back near 0, its numbers from 1. The first hello after it gives the
    // moment in the new clock (the old offsets are dropped), then more hellos keep it
    VisLink L(0x40000000u, 1000); uint32_t t = 1000; L.set(6, 2, L.C + 30000);
    for (int k = 0; k < 4; k++, t += 500) L.send(t, 5);
    t += 3000; const uint8_t id[6] = { 0x02, 0, 0, 0, 0, 0x01 }; L.a.begin(id, 2, 7, 400); L.C = 400 - t; L.seq = 0;   // A's clock reads 400 now
    const uint32_t at = 400 + 6000; L.set(6, 3, at);
    for (int k = 0; k < 3; k++, t += 500) { const Peer *q = L.send(t, 9 - k);
      if (!q || !q->visOn || q->vis[7] != 3 || q->visAt != ((at - L.C + 9 - k) | 1)) { fail(fmt("after a restart: hello %ld, the moment %ld ms off", k, q ? (long)(int32_t)(q->visAt - (at - L.C + 9 - k)) : 0)); break; } }
  }
  { // across the 32-bit wrap, and with clocks 2^31 apart: both clocks cross 0 during the hellos, the moments too
    const uint32_t cs[] = { 0x800u, 0x80000000u, 0xFFFFF000u };
    for (uint32_t c : cs) {
      VisLink L(c, 0xFFFFE000u); uint32_t t = 0xFFFFE000u, minLat = ~0u;
      for (int k = 0; k < 14; k++, t += 500) {
        const uint32_t lat = 4 + (k * 7) % 11; if (lat < minLat) minLat = lat;
        const uint32_t at = t + c + (k % 2 ? 50000 : (uint32_t)-50000); L.set(2, 2, at);
        const Peer *q = L.send(t, lat);
        if (!q || !q->visOn || q->visAt != ((at - c + minLat) | 1)) { fail(fmt("across the wrap (C %lx): hello %ld, the moment %ld ms off", (long)c, k, q ? (long)(int32_t)(q->visAt - (at - c + minLat)) : 0)); break; }
      }
      // a minute and a bit either way, across the wrap: not believed
      L.set(2, 2, t + c - 61000); const Peer *q = L.send(t, 5); t += 500; if (!q || !q->visOn || q->visAt) fail("across the wrap: a moment 61 s back believed");
      L.set(2, 2, t + c + 61000); q = L.send(t, 5); if (!q || !q->visOn || q->visAt) fail("across the wrap: a moment 61 s ahead believed");
    }
  }
  { // the radio lost: A's hellos come only over the home Wi-Fi. The row keeps the section of A's last radio hello until
    // the radio counts as lost (20 s), then has none, though A is still shown
    VisLink L(0x5000u, 1000); uint32_t t = 1000; L.set(3, 18, L.C + 5000);
    for (int k = 0; k < 6; k++, t += 500) { L.send(t, 5); L.b.step(t); }
    const uint32_t lastAir = t - 500 + 5; bool kept = true, cleared = false, shown = true;
    for (; t - lastAir < 26000; t += 500) {
      if ((t - 1000) % 1500 == 0) L.send(t, 5, LAN);
      L.b.step(t); const Peer *q = L.row(); if (!q) { shown = false; break; }
      if (t - lastAir < 19000 && !q->visOn) kept = false;
      if (t - lastAir >= 21000) { cleared = !q->visOn && !(q->via & AIR); if (!cleared) break; if (!Radio::confirmed(*q)) shown = false; }
    }
    if (!kept) fail("the section dropped while the radio was still fresh");
    if (!cleared) fail("the section kept after the radio was lost");
    if (!shown) fail("the row itself gone when only the radio was lost");
    // the radio back: its section again from the first radio hello
    const Peer *q = L.send(t, 5); if (!q || !q->visOn || q->vis[7] != 18) fail("the section not back with the radio");
  }
  { // a goodbye: over the home Wi-Fi (it could be forged) it leaves the section; by radio the row goes and the section with it
    VisLink L(0x5000u, 1000); uint32_t t = 1000; L.set(3, 18, L.C + 5000);
    for (int k = 0; k < 6; k++, t += 500) { L.send(t, 5); L.b.step(t); }
    uint8_t g[MAX_FRAME]; const int n = L.a.bye(g, BYE_OFF);
    const Peer *q = L.hear(g, n, t, LAN); if (!q || !q->visOn) fail("a goodbye over the home Wi-Fi cleared the section");
    q = L.hear(g, n, t + 10); if (!q || q->shown != S_GONE || q->visOn) fail("the section kept after a goodbye");
  }
  report("radio_visitrow", bad.empty(), bad);
}
static void scVersions() {
  Radio r; const uint8_t me[6] = { 0x02, 0, 0, 0, 0, 0x02 }; r.begin(me, 1, 1, 0);
  // a later minor version: 4 more fixed bytes, 12-byte pairs, a section of an unknown type
  uint8_t f[MAX_FRAME]; Me m; m.id[0] = 0x02; m.id[5] = 0x01; strcpy(m.name, "Pip");
  Pair p; memcpy(p.id, me, 6); p.med = -40; p.p75 = -38; p.heard = 18; p.word = mkW(W_NEAR, 3);
  uint8_t g[MAX_FRAME]; writeHello(m, &p, 1, g); stamp(g, 5, 0, false);
  memcpy(f, g, HLEN_HELLO); f[O_HLEN] = HLEN_HELLO + 4; memset(f + HLEN_HELLO, 0xAB, 4); f[O_PLEN] = 12; f[O_NPAIRS] = 1;
  memcpy(f + 52, g + HLEN_HELLO, PLEN); f[62] = 0xCD; f[63] = 0xEF; f[64] = 77; f[65] = 3; f[66] = 1; f[67] = 2; f[68] = 3; f[69] = 0;
  for (int k = 0; k < 4; k++) { stamp(f, (uint16_t)(5 + k), 0, false); r.heard(f, 70, AIR, -40, m.id, 0, 100 + k * 500); }
  const int i = r.find(m.id); const bool v11 = i >= 0 && r.p[i].eMed == -40 && wSt(Radio::held(r.p[i], me)) == W_NEAR && !strcmp(r.p[i].name, "Pip");
  uint8_t k9[24]; memcpy(k9, g, 24); k9[O_KIND] = 9; k9[O_HLEN] = 24; r.heard(k9, 24, AIR, -40, m.id, 0, 3000);
  uint8_t p2[40]; memcpy(p2, g, 40); p2[O_PROTO] = 2; m.id[5] = 0x07; memcpy(p2 + O_ID, m.id, 6); r.heard(p2, 40, AIR, -40, m.id, 0, 3100);
  const bool kinds = r.st.kinds == 1, newer = r.st.newer == 1 && r.find(m.id) < 0;
  Frame fr; writeHello(m, nullptr, 0, g); Pair two[2]; memcpy(two, &p, sizeof p); memcpy(two + 1, &p, sizeof p); two[1].id[5] = 9;
  const int n = writeHello(m, two, 2, g); const bool trunc = readFrame(g, n - 3, fr) == FR_OK && fr.npairs == 1;
  report("radio_versions", v11 && kinds && newer && trunc, fmt("v1.1 %d, kind 9 %d, proto 2 %d", v11, kinds, newer) + fmt(", truncated %d", trunc));
}

// ---------------------------------------------------------------- fuzz
static bool nameOk(const char *s) { for (; *s; s++) if (*s < 32 || *s > 126 || *s == '"' || *s == '\\') return false; return true; }
static int fuzz(long N) {
  Radio r; const uint8_t me[6] = { 0x02, 0, 0, 0, 0, 0x01 }; r.begin(me, 1, 5, 0); Rng g; g.s = 12345; uint32_t t = 0xFFFFF000u;
  uint8_t f[MAX_FRAME + 20];
  for (long k = 0; k < N; k++) {
    int n;
    if (g.next() % 3 == 0) { n = (int)(g.next() % (MAX_FRAME + 20)); for (int i = 0; i < n; i++) f[i] = (uint8_t)g.next(); if (g.next() % 2) { f[0] = 'E'; f[1] = 'L'; f[2] = 'F'; f[3] = 1; } }
    else {
      Me m; m.id[0] = 0x02; m.id[5] = (uint8_t)(g.next() % 24); m.boot = (uint16_t)(g.next() % 3);
      Pair p[MAX_PAIRS]; const int np = (int)(g.next() % 9);
      for (int i = 0; i < np; i++) { p[i].id[0] = 0x02; for (int b = 1; b < 6; b++) p[i].id[b] = b == 5 ? (uint8_t)(g.next() % 24) : 0; p[i].med = (int8_t)g.next(); p[i].p75 = (int8_t)g.next(); p[i].heard = (uint8_t)g.next(); p[i].word = (uint8_t)g.next(); }
      uint8_t tl[TAIL_MAX]; for (uint8_t &b : tl) b = (uint8_t)g.next(); if (g.next() % 2) { tl[0] = SEC_VISIT; tl[1] = (uint8_t)(g.next() % 3 ? VIS_LEN : g.next()); }
      const uint32_t ck = g.next();                             // half the visit sections carry a moment near the frame's clock
      if (tl[0] == SEC_VISIT && g.next() % 2) put32(tl + 2 + 9, ck + (uint32_t)((int32_t)(g.next() % 140001) - 70000));
      n = writeHello(m, p, np, f, tl, g.next() % 3 ? TAIL_MAX : 0); stamp(f, (uint16_t)(g.next() % 64), ck, g.next() % 2);
      const int muts = (int)(g.next() % 4); for (int i = 0; i < muts; i++) f[g.next() % (n + 1)] = (uint8_t)g.next();
      if (g.next() % 5 == 0) n = (int)(g.next() % (n + 1));
    }
    const uint8_t *src = g.next() % 4 ? f + O_ID : nullptr; if (n > MAX_FRAME) n = MAX_FRAME;
    // the sender's visit section in my row, against the frame as read: if heard() took it in as a new radio hello, the
    // row holds the first whole visit section of at least 14 bytes before any end mark (or none), its moment in my
    // clock or 0; if not (the home Wi-Fi, a copy, a late copy, a frame refused), the row's section is as it was
    Frame pf; const bool pok = readFrame(f, n, pf) == FR_OK && pf.kind == HELLO; int ri = pok ? r.find(pf.id) : -1;
    const bool had = ri >= 0 && r.p[ri].shown != S_GONE; Peer was; if (had) was = r.p[ri];
    const uint8_t via = g.next() % 3 ? AIR : LAN;
    r.heard(f, n, via, -(int)(g.next() % 110), src, g.next(), t);
    if (pok && (ri = r.find(pf.id)) >= 0) {
      const Peer &q = r.p[ri]; const bool taken = via == AIR && (!had || q.got != was.got);
      const uint8_t *sec = nullptr;
      for (int i = 0; i + 2 <= pf.tailLen && pf.tail[i] && i + 2 + pf.tail[i + 1] <= pf.tailLen; i += 2 + pf.tail[i + 1])
        if (pf.tail[i] == SEC_VISIT && pf.tail[i + 1] >= VIS_LEN) { sec = pf.tail + i + 2; break; }
      if (taken) {
        const uint16_t n0 = had ? was.visN : 0;
        if (q.visOn != !!sec || q.visN != n0 + !!sec) { printf("frame %ld: visOn %d visN %u, the hello's section %d\n", k, q.visOn, q.visN, !!sec); return 1; }
        if (sec) { const uint32_t at = get32(sec + 9); const int32_t d = (int32_t)(at - pf.clk);
          if (memcmp(q.vis, sec, VIS_LEN) || q.visT != (t | 1) || q.visAt != ((at && d >= -60000 && d <= 60000) ? (at - q.off) | 1 : 0)) { printf("frame %ld: the section or its moment read wrong\n", k); return 1; } }
      } else if (had ? q.visOn != was.visOn || q.visN != was.visN || q.visAt != was.visAt || q.visT != was.visT || memcmp(q.vis, was.vis, VIS_LEN) : q.visOn) {
        printf("frame %ld: the section changed without a new radio hello\n", k); return 1; }
    }
    t += g.next() % 400; if (g.next() % 3 == 0) r.step(t);
    if (g.next() % 50 == 0) { uint8_t h[MAX_FRAME]; const int hn = r.hello(h, t); Frame fr; if (hn > MAX_FRAME || readFrame(h, hn, fr) != FR_OK || fr.tailLen != r.tailLen || memcmp(fr.tail, r.tail, r.tailLen)) { printf("own hello unreadable\n"); return 1; } }
    if (g.next() % 200 == 0) { uint8_t v[VIS_LEN]; for (uint8_t &b : v) b = (uint8_t)g.next(); r.setVisit(g.next() % 4 ? v : nullptr); }       // my own section comes and goes
    if (g.next() % 500 == 0) r.quiet(t);
    Event e; while (r.popEvent(e)) {}
    int used = 0;
    for (const Peer &q : r.p) {
      if (q.shown == S_EMPTY) continue; used++;
      if (!nameOk(q.name) || strlen(q.name) > NAME || q.outfit >= OUTFITS || q.cat >= CATS || q.nWords > MAX_WORDS || q.gn > NS) { printf("bad row after frame %ld\n", k); return 1; }
    }
    if (used > MAX_PEERS) return 1;
  }
  return 0;
}

// ---------------------------------------------------------------- replay a measured trace
// lines: t_ms from to rssi txq [flags [seq]] (doors A/B in id order, as tools/friends_log.py --cal writes them), in time
// order; a line "# <words>" starts a segment of that name ("# settle 50" while the doors are being placed, "# at 50")
static int replay(const char *path, int in, int out, bool quiet) {
  FILE *fp = fopen(path, "r"); if (!fp) { printf("can't read %s\n", path); return 1; }
  Radio r[2]; const uint8_t ida[6] = { 0x02, 0, 0, 0, 0, 1 }, idb[6] = { 0x02, 0, 0, 0, 0, 2 };
  r[0].begin(ida, 1, 1, 0); r[1].begin(idb, 2, 2, 0);
  for (Radio &x : r) { x.tune.in = (int8_t)in; x.tune.out = (int8_t)out; }
  char line[200], seg[40] = "start"; uint32_t lastStep = 0; uint16_t seq[2] = { 0, 0 };
  std::vector<int> pmS, pqS; int flips0 = 0;
  auto flush = [&]() {
    if (pmS.empty()) return;
    auto sorted = [](std::vector<int> v) { for (size_t a = 1; a < v.size(); a++) for (size_t b = a; b > 0 && v[b - 1] > v[b]; b--) { const int x = v[b]; v[b] = v[b - 1]; v[b - 1] = x; } return v; };
    const std::vector<int> a = sorted(pmS), b = sorted(pqS);
    if (!quiet) printf("%-10s n %4zu  M %4d (p10 %4d p90 %4d)  P %4d (p10 %4d p90 %4d)  changes %d\n", seg, a.size(), a[a.size() / 2], a[a.size() / 10], a[a.size() * 9 / 10],
           b[b.size() / 2], b[b.size() / 10], b[b.size() * 9 / 10], (int)r[0].st.flips - flips0);
    segs.push_back({ seg, (int)r[0].st.flips - flips0 });
    pmS.clear(); pqS.clear(); flips0 = (int)r[0].st.flips;
  };
  while (fgets(line, sizeof line, fp)) {
    if (line[0] == '#') { flush(); snprintf(seg, sizeof seg, "%.39s", line + 2); seg[strcspn(seg, "\n")] = 0; for (char *c = seg; *c; c++) if (*c == ' ') *c = '_'; continue; }
    unsigned long t; char from, to; int rssi, txq, flags = 0, sq = -1;
    if (sscanf(line, "%lu %c %c %d %d %d %d", &t, &from, &to, &rssi, &txq, &flags, &sq) < 5) continue;
    const int s = from == 'A' ? 0 : 1, d = 1 - s;
    if (!lastStep) lastStep = (uint32_t)t;                      // the steps due before this sample first (a trace can step back a few ms at a mark)
    while ((int32_t)((uint32_t)t - lastStep) >= 500) { lastStep += 500; for (Radio &x : r) x.step(lastStep); Event e; while (r[0].popEvent(e)) { if (e.kind == E_NEAR) calNear++; if (e.kind == E_FAR) calFar++; } while (r[1].popEvent(e)) {}
      const int k = r[0].find(idb); if (k >= 0) { const int pm = r[0].pairMed(k, (uint32_t)t); if (pm != UNKNOWN) pmS.push_back(pm);
        const Peer &q = r[0].p[k]; if (q.p75 != UNKNOWN) pqS.push_back(q.eP75 != UNKNOWN ? (q.p75 + q.eP75) >> 1 : q.p75); } }
    // the sender's hello, carrying its current view of the receiver (its echo)
    uint8_t f[MAX_FRAME]; const int n = r[s].hello(f, (uint32_t)t); stamp(f, sq >= 0 ? (uint16_t)sq : ++seq[s], (uint32_t)t, false);
    f[O_TXQ] = (uint8_t)txq; f[O_FLAGS] |= (uint8_t)(flags & F_TOUCHED);
    r[d].heard(f, n, AIR, rssi, r[s].me.id, 0, (uint32_t)t);
  }
  flush(); fclose(fp); return 0;
}

int main(int argc, char **argv) {
  const std::string cmd = argc > 1 ? argv[1] : "checks";
  if (cmd == "golden") { uint8_t f[MAX_FRAME]; const int n = golden(f); fputs(hexOf(f, n).c_str(), stdout); return 0; }
  if (cmd == "goldenvisit") { uint8_t f[MAX_FRAME]; const int n = goldenVisit(f); fputs(hexOf(f, n).c_str(), stdout); return 0; }
  if (cmd == "fuzz") { const int r = fuzz(argc > 2 ? atol(argv[2]) : 100000); printf(r ? "fuzz FAILS\n" : "fuzz ok\n"); return r; }
  if (cmd == "replay" && argc > 2) return replay(argv[2], argc > 3 ? atoi(argv[3]) : -45, argc > 4 ? atoi(argv[4]) : -52);
  if (cmd == "log") {
    { Sim s = approach(); printEvents("approach", s, stdout); }
    scChain(stdout); scGroups(stdout); scCrossAp(true, stdout); scReboot(stdout); return 0;
  }
  const char *gold = argc > 2 ? argv[2] : "tests/radio/hello_v1.hex";
  scWire(gold); scVisitWire("tests/radio/hello_visit.hex"); scVisitRow(); scVersions(); scApproach(); scHover(); scLoss(); scRoam(); scCrossAp(true, nullptr); scCrossAp(false, nullptr); scUnplug(); scBye();
  scReboot(nullptr); scReboot(nullptr, 1000); scReboot(nullptr, -1000); scAsym(); scChain(nullptr); scGroups(nullptr); scCrowd(); scFlood(); scLan();
  scLanForge(); scSpoof(); scLiar(); scLateNo(); scLate(); scLanAdmit(); scByeNew(); scMute(); scEdge(); scBlock(); scVisit(); scBackoff(); scReturn(); scProtect(); scGreet();
  scTouch(); scWrap(); scClock(); scCal(argc > 3 ? argv[3] : "tests/radio/cal-20261118/trace.txt");
  const bool verbose = cmd == "why";
  for (auto &r : results) printf("%s %s%s%s\n", r.name.c_str(), r.ok ? "ok" : "FAILS", (!r.ok || verbose) ? " " : "", (!r.ok || verbose) ? r.why.c_str() : "");
  return 0;
}
