// The virtual air for the PC tests: elf doors in one program, run in 1 ms steps, each with its own Radio, clock (offset
// and drift), access point and channel. They time their hellos as the firmware does (radio_esp.h): see the notes at the
// top of tests/radio_test.cpp, which this was part of. Used by tests/radio_test.cpp (the link itself) and
// tests/visit_test.cpp (visits: real houses and visit engines on top). No floating point anywhere.
#pragma once
#include "radio.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <functional>

using namespace radio;

// signal at a distance, dB x16, every 10 cm from 10 cm to 10 m: -30 dBm at 1 m from 20 dBm, falling 20 dB a decade
static const int16_t PL16[100] = { -160,-256,-313,-353,-384,-409,-430,-449,-465,-480,-493,-505,-516,-527,-536,-545,-554,-562,-569,-576,
  -583,-590,-596,-602,-607,-613,-618,-623,-628,-633,-637,-642,-646,-650,-654,-658,-662,-666,-669,-673,-676,-679,-683,-686,-689,-692,-695,
  -698,-701,-704,-706,-709,-712,-714,-717,-719,-722,-724,-727,-729,-731,-734,-736,-738,-740,-742,-744,-746,-748,-750,-752,-754,-756,-758,
  -760,-762,-764,-765,-767,-769,-771,-772,-774,-776,-777,-779,-781,-782,-784,-785,-787,-788,-790,-791,-793,-794,-796,-797,-799,-800 };
static int rssiAt(int cm) {                                     // dBm at 20 dBm transmit power
  if (cm < 10) cm = 10; if (cm >= 1000) return PL16[99] / 16;
  const int i = cm / 10 - 1, f = cm % 10; const int v = PL16[i] + (i + 1 < 100 ? (PL16[i + 1] - PL16[i]) * f / 10 : 0);
  return v >= 0 ? (v + 8) / 16 : -((-v + 8) / 16);
}

struct Door {
  char L; Radio r; int ap = 0, ch = 6; bool plugged = true, lan = true, xl = false, timerMode = false, sendsLan = true, mute = false;
  int64_t base = 0; int ppm = 0; Rng rng;
  int wakeCount = 5; int64_t txAt = -1; int copies = 0; bool burstNow = false, first = false; uint16_t seq = 0;
  uint8_t tx[MAX_FRAME]; int txN = 0; int64_t nextStep = 0, nextLan = 0; uint32_t sent = 0, hellos = 0;
  uint32_t local(int64_t t) const { return (uint32_t)(base + t + t * ppm / 1000000); }
};
struct LanMsg { int64_t at; int to; std::vector<uint8_t> d; };
struct Ev2 { int64_t t; char door, other; uint8_t kind; int pm; };

struct Sim {
  std::vector<Door> d; int64_t t = 0; Rng rng; int window = 20, baseLoss = 3, extraLoss = 0; bool harsh = false, lanBlocked = false;
  int phase[4] = { 0, 37, 71, 13 };
  std::function<int(int, int, int64_t)> cm = [](int, int, int64_t) { return 100; };   // distance between two doors
  std::function<int(int, int, int64_t)> gain;                   // or the path gain itself (scripted), if set
  std::vector<LanMsg> lanQ; std::vector<Ev2> evs;
  struct Shadow { int64_t until; int db; }; Shadow sh[8][8] = {};
  uint32_t delivered = 0, offered = 0; int latMax = 0; Rng latRng;      // latMax: copies arrive 1..latMax ms late (clock test)
  std::function<void(Door &)> patch;                            // a door's hello changed after it is built (liars)
  std::function<bool(int, int, int64_t)> cut;                   // radio from one door to another is cut at that moment (visit tests)
  Sim(uint32_t seed) { rng.s = seed | 1; latRng.s = seed * 7 + 1; }
  int add(char L, int ap = 0, bool xl = false) {
    Door x; x.L = L; x.ap = ap; x.xl = xl; x.rng.s = (uint32_t)(L * 2654435761u) | 1; x.base = 0;
    uint8_t id[6] = { 0x02, 0, 0, 0, 0, (uint8_t)(L - 'A' + 1) };
    x.r.me.size = xl ? 240 : 160; x.r.me.ch = 6; x.r.me.bss = (uint16_t)(0x1000 + ap);
    snprintf(x.r.me.name, sizeof x.r.me.name, "Elf%c", L);
    x.r.begin(id, (uint16_t)(0x100 + L), x.rng.next(), x.local(0)); x.seq = (uint16_t)x.rng.next();
    x.r.tune.in = -45; x.r.tune.out = -52;                       // the scenarios' own lines (the channel model is made for them)
    x.nextStep = 500 + (L % 7) * 37; x.nextLan = 1000 + (L % 5) * 600;
    d.push_back(x); return (int)d.size() - 1;
  }
  int idx(const uint8_t id[6]) const { for (size_t i = 0; i < d.size(); i++) if (!memcmp(d[i].r.me.id, id, 6)) return (int)i; return -1; }
  bool listening(const Door &R, int64_t ts) const { return R.timerMode ? true : ((ts - phase[R.ap & 3]) % 100 + 100) % 100 < window - 2; }
  int rssi(int from, int to, int64_t ts) {
    int db;
    if (gain) db = gain(from, to, ts) + 20; else db = rssiAt(cm(from, to, ts));
    if (d[to].xl) db -= 4;                                      // the XL hears a little worse
    int n = 0; for (int k = 0; k < 4; k++) n += (int)(rng.next() % 7) - 3; db += n / 2;     // noise, about +-3 dB
    if (harsh) {                                                // a hand or a body in the way, about once a minute
      Shadow &s = sh[from & 7][to & 7];
      if (ts < s.until) db -= s.db; else if (rng.next() % 600 == 0) { s.until = ts + 1000 + rng.next() % 7000; s.db = 6 + (int)(rng.next() % 15); }
    }
    return db > 0 ? 0 : db;
  }
  void air(int from, const uint8_t *f, int n, int64_t ts) {
    for (size_t k = 0; k < d.size(); k++) {
      if ((int)k == from) continue; Door &R = d[k]; const Door &S = d[from];
      if (!R.plugged || R.ch != S.ch) continue;
      if (cut && cut(from, (int)k, ts)) continue;
      offered++;
      if (!listening(R, ts)) continue;
      if ((int)(rng.next() % 100) < baseLoss + extraLoss) continue;
      delivered++;
      const int64_t lat = latMax ? 1 + (int64_t)(latRng.next() % (uint32_t)latMax) : 0;
      R.r.heard(f, n, AIR, rssi(from, (int)k, ts), S.r.me.id, 0, R.local(ts + lat));
    }
  }
  void lanSend(int from, const uint8_t *f, int n) {
    if (lanBlocked || !d[from].lan) return;
    for (size_t k = 0; k < d.size(); k++) if ((int)k != from && d[k].lan) lanQ.push_back({ t + (int64_t)(rng.next() % 300), (int)k, std::vector<uint8_t>(f, f + n) });
  }
  void inject(int to, const uint8_t *f, int n, uint8_t via, int rssiV, const uint8_t *src) { d[to].r.heard(f, n, via, rssiV, src, 0, d[to].local(t)); }
  void bye(int i, uint8_t why) {
    Door &D = d[i]; uint8_t f[MAX_FRAME]; const int n = D.r.bye(f, why); stamp(f, D.seq, D.local(t), false);
    for (int c = 0; c < 6; c++) air(i, f, n, t + c * 17);
    lanSend(i, f, n);
  }
  void reboot(int i) { Door &D = d[i]; uint8_t id[6]; memcpy(id, D.r.me.id, 6); D.r.begin(id, (uint16_t)D.rng.next(), D.rng.next(), D.local(t)); D.seq = (uint16_t)D.rng.next(); D.copies = 0; D.txN = 0; }
  void tick() {
    for (size_t i = 0; i < d.size(); i++) {
      Door &D = d[i]; if (!D.plugged) continue;
      const bool wake = D.timerMode ? (t % 100 == 0) : (((t - phase[D.ap & 3]) % 100 + 100) % 100 == 0);
      if (wake && --D.wakeCount == 0) {
        D.wakeCount = 4 + (int)(D.rng.next() % 3);
        if (!D.copies && D.txN) { D.burstNow = D.r.seek || D.timerMode || ++D.hellos % 10 == 0; D.copies = D.burstNow ? 6 : 1; D.first = true; D.txAt = t + 1 + (int)(D.rng.next() % 8); }
      }
      if (D.copies && t >= D.txAt) {
        if (D.first) { D.seq++; D.first = false; }
        uint8_t f[MAX_FRAME]; memcpy(f, D.tx, D.txN); stamp(f, D.seq, D.local(t), D.burstNow); if (!D.mute) air((int)i, f, D.txN, t); D.sent++;
        if (--D.copies) D.txAt = t + 17;
      }
      if (t >= D.nextStep) {
        D.r.step(D.local(t)); D.nextStep = t + 500; D.txN = D.r.hello(D.tx, D.local(t)); if (patch) patch(D);
        Event e; while (D.r.popEvent(e)) { const int o = e.kind == E_GROUP || e.kind == E_NEWER ? -1 : idx(e.id);
          evs.push_back({ t, D.L, o >= 0 ? d[o].L : '-', e.kind, o >= 0 && e.row < MAX_PEERS ? D.r.pairMed(e.row, D.local(t)) : 0 }); }
      }
      if (t >= D.nextLan) {
        D.nextLan = t + 4000 + (int64_t)(D.rng.next() % 2000);
        if (D.sendsLan && !D.mute && D.txN) { uint8_t f[MAX_FRAME]; memcpy(f, D.tx, D.txN); stamp(f, D.seq, D.local(t), false); lanSend((int)i, f, D.txN); }
      }
    }
    for (size_t k = 0; k < lanQ.size();) {
      if (lanQ[k].at <= t) { Door &R = d[lanQ[k].to]; if (R.plugged) R.r.heard(lanQ[k].d.data(), (int)lanQ[k].d.size(), LAN, 0, nullptr, 0x0A000001u + (uint32_t)lanQ[k].to, R.local(t)); lanQ[k] = lanQ.back(); lanQ.pop_back(); }
      else k++;
    }
  }
  // a door's hello changed and should not wait (radio_esp.h rebuild()): built now, sent at its next wake
  void rebuild(int i) { Door &D = d[i]; D.txN = D.r.hello(D.tx, D.local(t)); if (patch) patch(D); if (!D.copies) D.wakeCount = 1; }
  void run(int64_t until) { while (t < until) { tick(); t++; } }
  int row(int at, int of) const { return d[at].r.find(d[of].r.me.id); }
  uint8_t shown(int at, int of) const { const int k = row(at, of); return k < 0 ? S_EMPTY : d[at].r.p[k].shown; }
  bool nearOf(int at, int of) const { const int k = row(at, of); return k >= 0 && d[at].r.p[k].agreed; }
  int count(char door, char other, uint8_t kind) const { int n = 0; for (auto &e : evs) if (e.door == door && e.other == other && e.kind == kind) n++; return n; }
  int64_t firstT(char door, char other, uint8_t kind, int64_t from = 0) const { for (auto &e : evs) if (e.door == door && e.other == other && e.kind == kind && e.t >= from) return e.t; return -1; }
};

