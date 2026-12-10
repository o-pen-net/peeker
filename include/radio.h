// The radio link between elf doors (README, "Friends nearby"): what one door tells the others, byte by byte. Pure: no
// Arduino, no heap, no globals; time comes in as a parameter, so the PC test program (tests/radio_test.cpp) and later
// the simulator can run several doors in one program. Whole numbers only (the small door's chip has no FPU).
// The chip side (ESP-NOW, the home Wi-Fi, timers) is in radio_esp.h.
//
// Rules for the format, for good: doors with different firmware meet (strangers update when they like).
//  1. Bytes 0-11 (magic "ELF", proto, kind, hlen, id) mean the same thing in every protocol version.
//  2. proto is the major version. A door reads only its own; a frame with another is counted and otherwise ignored.
//  3. A version grows only by appending: a longer fixed part (hlen), longer pair entries (plen), or new sections in
//     the tail. A door reads the part it knows; what is missing takes its default.
//  4. Kinds, flags, caps bits, section types and pair states are numbers in the format: only ever add at the end.
//  5. Features that need two doors are switched on by caps bits, never by comparing versions.
//  6. Every field is untrusted: cleaned or clamped as it arrives, including those from our own older and newer doors.
//  7. No frame is longer than MAX_FRAME (240 bytes; ESP-NOW's limit is 250).
// tests/radio/hello_v1.hex must equal what writeHello() makes of its test state: changing it is changing the format.
#pragma once
#include <stdint.h>
#include <string.h>
#include "name.h"

namespace radio {
const int MAX_FRAME = 240, PREFIX = 12, HDR = 20, HLEN_HELLO = 48, HLEN_BYE = 21, PLEN = 10, MAX_PAIRS = 8, NAME = 12,
          OUTFITS = 8, CATS = 6;
// The tail: sections after the pairs, each [type, length, payload]; type 0 ends them. A door skips the types it does
// not know. Type 1 (VISIT, docs/VISITS.md section 7): 14 bytes, see visit.h. Longer payloads are read by their prefix.
const int SEC_VISIT = 1, VIS_LEN = 14, TAIL_MAX = 2 + VIS_LEN;
// where each field is (all numbers little-endian)
enum : int { O_PROTO = 3, O_KIND = 4, O_HLEN = 5, O_ID = 6, O_BOOT = 12, O_SEQ = 14, O_CLK = 16,       // the header
             O_FLAGS = 20, O_REASON = 20, O_SIZE = 21, O_OUTFIT = 23, O_CAT = 24, O_NAME = 25, O_TXQ = 37, O_CH = 38,
             O_BSS = 39, O_SIDE = 41, O_PERIOD = 42, O_TRIM = 43, O_CAPS = 44, O_NPAIRS = 46, O_PLEN = 47 };
static_assert(O_NAME + NAME == O_TXQ && O_PLEN + 1 == HLEN_HELLO && HLEN_HELLO + MAX_PAIRS * PLEN + TAIL_MAX <= MAX_FRAME &&
              MAX_FRAME <= 250, "hello v1 layout (ESP-NOW takes at most 250 bytes)");
const uint8_t PROTO = 1;
enum Kind : uint8_t { HELLO = 1, BYE = 2 };
enum : uint8_t { F_BUSY = 1, F_TOUCHED = 2, F_SEEK = 4 };       // hello flags: BUSY reserved (always 0 for now);
                                                                // TOUCHED: a hand on the XL's glass, don't measure me;
                                                                // SEEK: one of a burst of copies
enum : uint16_t { C_NEAR = 1, C_VISIT = 2 };                    // caps: this door takes part in deciding who is near;
                                                                // its elf can visit and be visited (visit.h)
enum : uint8_t { W_NONE = 0, W_FAR = 1, W_NEAR = 2 };           // a pair's word: b0-1 the state, b2-7 an epoch
enum : uint8_t { BYE_RESTART = 1, BYE_OFF = 2, BYE_WIFI = 3 };  // why a door says goodbye
const int8_t UNKNOWN = -128;                                    // no value (too few samples)

inline void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
inline void put32(uint8_t *p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }
inline uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
inline uint32_t get32(const uint8_t *p) { return get16(p) | (uint32_t)get16(p + 2) << 16; }
inline uint8_t wSt(uint8_t w) { return (w & 3) == 3 ? 0 : (w & 3); }       // 3 is read as "no word"
inline uint8_t wEp(uint8_t w) { return w >> 2; }
inline uint8_t mkW(uint8_t st, uint32_t ep) { return (uint8_t)(st | ((ep & 63) << 2)); }
// the access point as a 16-bit number (FNV-1a over its 6 bytes, folded); the address itself is never sent. 0 = unknown
inline uint16_t bssHash(const uint8_t b[6]) {
  uint32_t h = 2166136261u; for (int i = 0; i < 6; i++) h = (h ^ b[i]) * 16777619u;
  const uint16_t v = (uint16_t)(h ^ h >> 16); return v ? v : 1;
}

// this door, as the others see it
struct Me { uint8_t id[6] = {}; uint16_t boot = 0, size = 160, bss = 0, caps = C_NEAR; char name[NAME + 1] = "";
            uint8_t outfit = 0, cat = 0, ch = 0, side = 0, period = 50, flags = 0; int8_t txq = 80, trim = 0; };
// what it says about one door it hears: my median and 75th percentile of its signal (path gain, dB), how many of its
// last 20 hellos I got, and my word about our pair (if my id is lower: my decision; otherwise: my answer to its one)
struct Pair { uint8_t id[6]; int8_t med, p75; uint8_t heard, word; };

// a HELLO: the header (seq and clk 0, see stamp), my fields, up to 8 pairs, then the tail (sections, at most TAIL_MAX
// bytes). Returns its length (48 + 10 per pair + the tail)
inline int writeHello(const Me &m, const Pair *pairs, int n, uint8_t *f, const uint8_t *tail = nullptr, int tailLen = 0) {
  if (n > MAX_PAIRS) n = MAX_PAIRS; if (n < 0) n = 0;
  memset(f, 0, HLEN_HELLO);
  f[0] = 'E'; f[1] = 'L'; f[2] = 'F'; f[O_PROTO] = PROTO; f[O_KIND] = HELLO; f[O_HLEN] = HLEN_HELLO;
  memcpy(f + O_ID, m.id, 6); put16(f + O_BOOT, m.boot);
  f[O_FLAGS] = m.flags & ~F_SEEK; put16(f + O_SIZE, m.size); f[O_OUTFIT] = m.outfit; f[O_CAT] = m.cat;
  memcpy(f + O_NAME, m.name, strnlen(m.name, NAME));
  f[O_TXQ] = (uint8_t)m.txq; f[O_CH] = m.ch; put16(f + O_BSS, m.bss); f[O_SIDE] = m.side; f[O_PERIOD] = m.period;
  f[O_TRIM] = (uint8_t)m.trim; put16(f + O_CAPS, m.caps); f[O_NPAIRS] = (uint8_t)n; f[O_PLEN] = PLEN;
  uint8_t *p = f + HLEN_HELLO;
  for (int i = 0; i < n; i++, p += PLEN) {
    memcpy(p, pairs[i].id, 6); p[6] = (uint8_t)pairs[i].med; p[7] = (uint8_t)pairs[i].p75; p[8] = pairs[i].heard & 31; p[9] = pairs[i].word;
  }
  if (!tail || tailLen <= 0 || tailLen > TAIL_MAX) tailLen = 0;
  if (tailLen) memcpy(p, tail, tailLen);
  return HLEN_HELLO + n * PLEN + tailLen;
}
inline int writeBye(const Me &m, uint8_t reason, uint8_t *f) {
  memset(f, 0, HLEN_BYE);
  f[0] = 'E'; f[1] = 'L'; f[2] = 'F'; f[O_PROTO] = PROTO; f[O_KIND] = BYE; f[O_HLEN] = HLEN_BYE;
  memcpy(f + O_ID, m.id, 6); put16(f + O_BOOT, m.boot); f[O_REASON] = reason;
  return HLEN_BYE;
}
// at the moment of sending: the hello's number (copies of one burst share it) and the sender's clock (ms)
inline void stamp(uint8_t *f, uint16_t seq, uint32_t clk, bool burst) {
  put16(f + O_SEQ, seq); put32(f + O_CLK, clk);
  if (f[O_KIND] == HELLO) f[O_FLAGS] = burst ? (f[O_FLAGS] | F_SEEK) : (f[O_FLAGS] & ~F_SEEK);
}

// a frame as read, every field cleaned or clamped
struct Frame {
  uint8_t kind, id[6], flags, outfit, cat, ch, side, period, reason; uint16_t boot, seq, size, bss, caps; uint32_t clk;
  int8_t txq, trim; char name[NAME + 1];
  Pair pairs[MAX_PAIRS]; int npairs;
  const uint8_t *tail; int tailLen;                              // the sections after the pairs
};
enum Read : uint8_t { FR_OK, FR_BAD, FR_NEWER, FR_KIND };      // FR_NEWER: another protocol version (id still read)
inline bool idOk(const uint8_t id[6]) { static const uint8_t z[6] = {}; return memcmp(id, z, 6) && !(id[0] & 1); }
inline Read readFrame(const uint8_t *f, int len, Frame &o) {
  if (len < PREFIX || f[0] != 'E' || f[1] != 'L' || f[2] != 'F') return FR_BAD;
  memcpy(o.id, f + O_ID, 6); o.kind = f[O_KIND];
  if (!idOk(o.id)) return FR_BAD;
  if (f[O_PROTO] != PROTO) return FR_NEWER;
  const int hlen = f[O_HLEN];
  if (len < HDR || hlen < HDR || hlen > len) return FR_BAD;
  o.boot = get16(f + O_BOOT); o.seq = get16(f + O_SEQ); o.clk = get32(f + O_CLK);
  if (o.kind == BYE) { if (hlen < HLEN_BYE) return FR_BAD; o.reason = f[O_REASON]; return FR_OK; }
  if (o.kind != HELLO) return FR_KIND;
  if (hlen < HLEN_HELLO || f[O_PLEN] < PLEN) return FR_BAD;
  o.flags = f[O_FLAGS]; o.size = get16(f + O_SIZE); if (o.size != 160 && o.size != 240) o.size = 0;
  o.outfit = f[O_OUTFIT] < OUTFITS ? f[O_OUTFIT] : 0; o.cat = f[O_CAT] < CATS ? f[O_CAT] : 0;
  cleanName(o.name, (const char *)f + O_NAME, NAME, NAME);
  o.txq = (int8_t)f[O_TXQ]; if (o.txq < 8 || o.txq > 84) o.txq = 80;
  o.ch = f[O_CH] <= 14 ? f[O_CH] : 0; o.bss = get16(f + O_BSS); o.side = f[O_SIDE] <= 2 ? f[O_SIDE] : 0;
  o.period = f[O_PERIOD] < 20 ? 20 : f[O_PERIOD] > 250 ? 250 : f[O_PERIOD];
  o.trim = (int8_t)f[O_TRIM]; if (o.trim < -10) o.trim = -10; if (o.trim > 10) o.trim = 10;
  o.caps = get16(f + O_CAPS);
  const int plen = f[O_PLEN], room = (len - hlen) / plen, said = f[O_NPAIRS]; int n = said;
  if (n > MAX_PAIRS) n = MAX_PAIRS; if (n > room) n = room;       // complete entries only
  o.npairs = 0;
  for (int i = 0; i < n; i++) {
    const uint8_t *p = f + hlen + i * plen; Pair &q = o.pairs[o.npairs];
    memcpy(q.id, p, 6); if (!idOk(q.id)) continue;
    q.med = (int8_t)p[6]; q.p75 = (int8_t)p[7]; q.heard = p[8] & 31; q.word = p[9]; if ((q.word & 3) == 3) q.word &= ~3;
    o.npairs++;
  }
  // the tail starts after every pair the sender listed (also those beyond the 8 this door reads); a frame cut short
  // inside its pairs has none
  if (said * plen > len - hlen) { o.tail = f + len; o.tailLen = 0; } else { o.tail = f + hlen + said * plen; o.tailLen = len - hlen - said * plen; }
  return FR_OK;
}
// the path gain of a frame: its signal less what the sender put in (so a quieter sender doesn't look farther away)
inline int8_t gainOf(int rssi, int8_t txq) { if (rssi < -100) rssi = -100; if (rssi > 0) rssi = 0; return (int8_t)(rssi - (txq + 2) / 4); }

// ======================================================================== the doors it hears, and which are near
// Each door keeps a table of up to 8 doors. Over the radio it measures each one's signal (path gain: the signal less
// the sender's transmit power), keeps the samples of the last 10 s, and takes their median and 75th percentile.
// "Near" is decided per pair of doors, and the pair agrees on it:
//  - the door with the lower id decides (NEAR or FAR, with a 6-bit epoch); the other answers (yes = the same word,
//    no = FAR with that epoch). The pair is near when both say NEAR with the same epoch. Every hello carries both
//    words for each pair, so a third door works out the same answer from what it hears.
//  - the decision uses both directions: the mean of my median and the other's median of me (it sends that back).
//    Enter at or above `in` for 3 s; leave when the pair's 75th percentile stays at or below `out` for 6 s. The gap
//    between in and out stops it flickering at the edge.
//  - the follower says no to a NEAR it doesn't hear itself (its own median below in - veto): a stranger far away
//    can't claim to be next to it.
// Over the home Wi-Fi a door only counts as present ("on your Wi-Fi"): nothing heard that way measures distance.
const int MAX_PEERS = 8, MAX_WORDS = 8, NS = 24, NO = 8, EVQ = 16;
enum Via : uint8_t { AIR = 1, LAN = 2 };
enum Shown : uint8_t { S_EMPTY, S_NEW, S_FAR, S_NEAR, S_LAN, S_GONE };
enum Ev : uint8_t { E_ARRIVED = 1, E_NEAR, E_FAR, E_LAN, E_GONE, E_BYE, E_GROUP, E_NEWER };    // only ever add at the end

struct Tune {
  // path gain (dB, both directions averaged): near at or above in, far again at or below out. Measured with
  // the small door and the XL (tests/radio/cal-20261118): about -65 at 30 cm, -73 to -78 at 50 cm, -87 at 100 cm, -88 at 2 m
  int8_t in = -80, out = -85;
  int8_t veto = 10;                               // the follower says yes only if its own median >= in - veto
  uint8_t minN = 4, firstN = 8;                   // samples for a value; samples for a first decision
  uint32_t winMs = 10000, enterMs = 3000, leaveMs = 6000, echoMs = 3000;
  uint32_t vetoMs = 5000, vetoBackoffMs = 30000, undecidedMs = 20000;
  uint32_t lostMs = 20000, lanLostMs = 17000, goneMs = 45000, showGoneMs = 120000, wordHoldMs = 20000;
  uint32_t sampleGapMs = 150, lanGapMs = 1000, confirmSpanMs = 1000; uint8_t confirmN = 3;
  uint8_t admitBurst = 4; uint32_t admitEveryMs = 2500, evictSilentMs = 20000; int8_t evictMarginDb = 6;
  int8_t seekCandDb = 12; uint8_t seekHeardMin = 12; uint32_t seekLossMs = 60000, seekHoldMs = 60000, seekGiveUpMs = 300000;
};
struct Rng { uint32_t s = 0x2545F491u; uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; } };   // as draw.h
struct Word { uint8_t id[6]; uint8_t w; uint32_t t; };         // what a door last said about one of its pairs, and when
struct Peer {
  uint8_t id[6]; uint8_t shown, via;                           // via: the ways it was heard within their timeouts
  char name[NAME + 1]; uint8_t outfit, cat, flags, ch, side, period; uint16_t size, bss, caps; int8_t txq, trim; uint32_t ip;
  uint32_t firstT, lastAir, lastLan, lastAny, goneT, decT0; uint8_t confN;
  uint16_t boot, seq; bool bootOk, seqOk; uint32_t rxBits, got, lost;   // rxBits: bit k = hello (seq - k) arrived
  int8_t g[NS]; uint32_t gt[NS]; uint8_t gi, gn; uint32_t lastSample;    // path-gain samples, radio only
  int8_t med, p75, top; uint8_t n;                                        // my view of it over the window (top: strongest)
  int8_t eMed, eP75; uint8_t eHeard; uint32_t eT;                         // its view of me (its pair entry for me), 0 = none
  Word words[MAX_WORDS]; uint8_t nWords;                                  // its words about its pairs
  uint8_t mine; uint32_t holdT, vetoT, vetoUntil; uint8_t vetoedEp;       // the word I publish for our pair
  bool agreed; uint16_t flips; uint32_t lossT, seekT0;
  uint32_t offR[NO]; uint8_t oi, on; uint32_t off;                        // clock: its clk minus my receive time
  // its visit section (visit.h), from its last radio hello: visOn false if that hello had none. visAt: the section's
  // moment in my clock (0: none); visT: when that hello came; visN: radio hellos with a section so far
  uint8_t vis[VIS_LEN]; bool visOn; uint32_t visAt, visT; uint16_t visN;
};
struct Event { uint8_t kind, row, id[6]; };
struct Stats { uint32_t rx, bad, spoof, own, newer, kinds, admDrop, full, evicted, flips, reboots, lanRx, evDrop; };

inline bool after(uint32_t a, uint32_t b) { return (int32_t)(a - b) > 0; }     // a later than b (wraps safely)
// a deadline: 0 is none, and step() clears one once it has passed. Otherwise a deadline (or the 0 of none) would read as
// "still to come" for half of every 49.7 days of the 32-bit millisecond clock
inline bool pending(uint32_t dl, uint32_t now) { return dl && after(dl, now); }
inline int popc(uint32_t v) { int c = 0; while (v) { v &= v - 1; c++; } return c; }
inline uint32_t age(uint32_t now, uint32_t t) { return (int32_t)(now - t) < 0 ? 0 : now - t; }   // a moment slightly after now: 0

struct Radio {
  Me me; Tune tune; Peer p[MAX_PEERS]; Rng rng; Event ev[EVQ]; uint8_t evR, evW; Stats st;
  bool stepped; uint32_t lastStep, quietUntil, tokT, newestT; uint8_t tokens;   // deadlines: 0 = none (see pending)
  uint8_t tail[TAIL_MAX], tailLen;         // the sections my hellos carry (set by the visit engine; none after begin)
  uint8_t grpN, grpLead[6], grpRank; uint32_t grpHash, grpSince; bool seek; uint32_t seekUntil; uint8_t newerId[6]; uint32_t newerAt;

  void begin(const uint8_t id[6], uint16_t boot, uint32_t seed, uint32_t now) {
    const Me keepMe = me; const Tune keepTune = tune;
    memset((void *)this, 0, sizeof *this); me = keepMe; tune = keepTune;
    memcpy(me.id, id, 6); me.boot = boot; rng.s = seed | 1; tokens = tune.admitBurst; tokT = now;
  }
  bool leads(const Peer &q) const { return memcmp(me.id, q.id, 6) < 0; }
  int find(const uint8_t id[6]) const { for (int i = 0; i < MAX_PEERS; i++) if (p[i].shown != S_EMPTY && !memcmp(p[i].id, id, 6)) return i; return -1; }
  static uint8_t held(const Peer &q, const uint8_t id[6]) { for (int k = 0; k < q.nWords; k++) if (!memcmp(q.words[k].id, id, 6)) return q.words[k].w; return W_NONE; }
  static bool confirmed(const Peer &q) { return q.shown == S_FAR || q.shown == S_NEAR || q.shown == S_LAN; }
  int ta(const Peer &q) const { return (me.trim + q.trim) >> 1; }
  void event(uint8_t kind, int row) {
    if ((uint8_t)(evW - evR) >= EVQ) { st.evDrop++; return; }
    Event &e = ev[evW % EVQ]; e.kind = kind; e.row = (uint8_t)row; memcpy(e.id, row >= 0 ? p[row].id : newerId, 6); evW++;
  }
  bool popEvent(Event &e) { if (evR == evW) return false; e = ev[evR % EVQ]; evR++; return true; }
  void resetRow(int i, const uint8_t id[6], uint32_t t) {
    Peer &q = p[i]; memset(&q, 0, sizeof q); memcpy(q.id, id, 6);
    q.shown = S_NEW; q.firstT = q.lastAny = t; q.decT0 = t; q.mine = W_NONE; q.med = q.p75 = q.top = q.eMed = q.eP75 = UNKNOWN;
  }
  // a door of my group (near me, or vouched for itself) says it is near this one: so this one is in my group too.
  // Rows a chain joins to my group are exactly these, so they keep their place in the table.
  bool vouched(const uint8_t id[6], int depth = 0) const {
    for (const Peer &v : p) if ((v.shown == S_FAR || v.shown == S_NEAR) && memcmp(v.id, id, 6) && wSt(held(v, id)) == W_NEAR &&
                                (v.agreed || (depth < MAX_PEERS && vouched(v.id, depth + 1)))) return true;
    return false;
  }
  bool isProtected(const Peer &q) const { return q.agreed || wSt(q.mine) == W_NEAR || wSt(held(q, me.id)) == W_NEAR || vouched(q.id); }
  // a door not in the table: a free row, an old one, or (by radio, clearly stronger) the weakest; at most 4 newcomers at once
  int admit(const uint8_t id[6], uint8_t via, int8_t g, uint32_t t) {
    if (tokens <= (via == LAN ? 1 : 0)) { st.admDrop++; return -1; }     // the last newcomer's place is kept for the radio
    int slot = -1;
    for (int i = 0; i < MAX_PEERS && slot < 0; i++) if (p[i].shown == S_EMPTY) slot = i;
    for (int pass = 0; pass < (via == LAN ? 1 : 2) && slot < 0; pass++) {   // the oldest that has gone, then (radio) the oldest still new
      const uint8_t want = pass ? S_NEW : S_GONE;
      for (int i = 0; i < MAX_PEERS; i++) if (p[i].shown == want && (slot < 0 || after(p[slot].lastAny, p[i].lastAny))) slot = i;
    }
    if (slot < 0)                                               // the oldest unprotected one silent for 20 s
      for (int i = 0; i < MAX_PEERS; i++) if ((p[i].shown == S_FAR || p[i].shown == S_LAN) && !isProtected(p[i]) && t - p[i].lastAny > tune.evictSilentMs &&
                                              (slot < 0 || after(p[slot].lastAny, p[i].lastAny))) slot = i;
    if (slot < 0 && via == AIR && g != UNKNOWN) {               // the weakest, if the newcomer is clearly stronger
      int best = -1, bestScore = 0;
      for (int i = 0; i < MAX_PEERS; i++) {
        if ((p[i].shown != S_FAR && p[i].shown != S_LAN) || isProtected(p[i])) continue;
        const int sc = p[i].med == UNKNOWN ? -127 : p[i].med;
        if (best < 0 || sc < bestScore || (sc == bestScore && after(p[best].lastAny, p[i].lastAny))) { best = i; bestScore = sc; }
      }
      if (best >= 0 && (g >= bestScore + tune.evictMarginDb || vouched(id))) slot = best;
    }
    if (slot < 0) { st.full++; return -1; }
    if (confirmed(p[slot])) { st.evicted++; if (p[slot].agreed) event(E_FAR, slot); event(E_GONE, slot); }
    tokens--; resetRow(slot, id, t); return slot;
  }
  void confirm(Peer &q, int i, uint32_t t) {
    if (q.shown != S_NEW) return;
    if (++q.confN >= tune.confirmN && t - q.firstT >= tune.confirmSpanMs) { q.shown = (q.via & AIR) ? S_FAR : S_LAN; q.decT0 = t; event(E_ARRIVED, i); }
  }
  void clearSamples(Peer &q) { q.gn = q.gi = 0; q.n = 0; q.med = q.p75 = q.top = UNKNOWN; }
  void toGone(int i, uint8_t why, uint32_t now) {
    Peer &q = p[i];
    if (q.agreed) { q.agreed = false; q.flips++; st.flips++; event(E_FAR, i); }
    q.shown = S_GONE; q.goneT = now; q.via = 0; clearSamples(q); q.nWords = 0; q.eT = 0; q.on = 0; q.seqOk = false; q.mine = W_NONE; q.visOn = false;
    q.holdT = q.vetoT = 0; event(why, i);
  }
  void radioLost(Peer &q) {                                     // no radio frame for 20 s: its words are void, our pair falls apart
    q.via &= ~AIR; clearSamples(q); q.eT = 0; q.nWords = 0; q.on = 0; q.seqOk = false; q.holdT = q.vetoT = 0; q.visOn = false;
    if (leads(q)) q.mine = wSt(q.mine) == W_NEAR ? mkW(W_FAR, wEp(q.mine) + 1) : mkW(W_FAR, wSt(q.mine) ? wEp(q.mine) : rng.next());
    else q.mine = mkW(W_FAR, wEp(q.mine));
  }

  // a frame as it arrived. src: the sender's address over ESP-NOW (null over the home Wi-Fi); ip: the sender's address
  // on the home Wi-Fi if it is on the same subnet, else 0; t: when it arrived (ms)
  void heard(const uint8_t *f, int len, uint8_t via, int rssi, const uint8_t *src, uint32_t ip, uint32_t t) {
    Frame fr; const Read r = readFrame(f, len, fr);
    if (r == FR_NEWER) { st.newer++; if (!newerAt || t - newerAt > 60000) { memcpy(newerId, fr.id, 6); newerAt = t | 1; event(E_NEWER, -1); } return; }
    if (r == FR_KIND) { st.kinds++; return; }
    if (r != FR_OK) { st.bad++; return; }
    if (!memcmp(fr.id, me.id, 6)) { st.own++; return; }
    if (via == AIR && src && memcmp(src, fr.id, 6)) { st.spoof++; return; }
    int i = find(fr.id);
    if (fr.kind == BYE) {
      if (i < 0 || p[i].shown == S_GONE) return;
      if (via == AIR) { if (p[i].shown == S_NEW) p[i].shown = S_EMPTY; else toGone(i, E_BYE, t); }   // never announced: just forget it
      else { p[i].via &= ~LAN; p[i].lastLan = 0; }             // a BYE on the Wi-Fi could be forged: it only ends that
      return;
    }
    if (i >= 0 && p[i].shown == S_GONE) resetRow(i, fr.id, t);  // it is back: starts over (no newcomer's token)
    if (i < 0) { i = admit(fr.id, via, via == AIR ? gainOf(rssi, fr.txq) : UNKNOWN, t); if (i < 0) return; }
    Peer &q = p[i]; st.rx++; if (!newestT || after(t, newestT)) newestT = t | 1;
    auto look = [&]() { memcpy(q.name, fr.name, sizeof q.name); q.outfit = fr.outfit; q.cat = fr.cat; q.size = fr.size; q.ch = fr.ch;
                        q.bss = fr.bss; q.caps = fr.caps; q.period = fr.period; q.trim = fr.trim; q.txq = fr.txq; q.side = fr.side; };
    if (via == LAN) {
      if (q.lastLan && t - q.lastLan < tune.lanGapMs) return;
      q.lastLan = t | 1; q.lastAny = t; q.via |= LAN; if (ip) q.ip = ip; st.lanRx++;
      if (!(q.via & AIR)) look();                              // only while the radio is silent: it says more, and fresher
      confirm(q, i, t); return;                                // never samples, numbers, echoes, words or the clock
    }
    if (q.bootOk && fr.boot != q.boot) { q.seqOk = false; q.on = q.oi = 0; st.reboots++; }   // it restarted: new numbers and clock
    q.boot = fr.boot; q.bootOk = true;
    if (q.seqOk) {
      const int16_t d = (int16_t)(fr.seq - q.seq);
      if (d == 0) { q.lastAir = q.lastAny = t; return; }       // another copy of the same burst
      if (d < 0) return;                                       // a late copy never overwrites newer state
      if (d > 1) q.lost += d - 1 > 50 ? 50 : d - 1;
      q.rxBits = d >= 32 ? 1 : (q.rxBits << d) | 1;
    } else q.rxBits = 1;
    q.seq = fr.seq; q.seqOk = true; q.got++;
    q.lastAir = q.lastAny = t; q.via |= AIR; q.flags = fr.flags; look();
    const int8_t g = gainOf(rssi, fr.txq);
    if (!(fr.flags & F_TOUCHED) && !pending(quietUntil, t) && (!q.gn || t - q.lastSample >= tune.sampleGapMs)) {
      q.g[q.gi] = g; q.gt[q.gi] = t; q.gi = (q.gi + 1) % NS; if (q.gn < NS) q.gn++; q.lastSample = t;
    }
    const uint32_t s = fr.clk - t; q.offR[q.oi] = s; q.oi = (q.oi + 1) % NO; if (q.on < NO) q.on++;
    int32_t best = 0; for (int k = 0; k < q.on; k++) { const int32_t d = (int32_t)(q.offR[k] - s); if (d > best) best = d; }
    q.off = s + (uint32_t)best;                                // the copy that took least time on the way
    for (int k = 0; k < fr.npairs; k++) {
      const Pair &e = fr.pairs[k];
      if (!memcmp(e.id, me.id, 6)) { q.eMed = e.med; q.eP75 = e.p75; q.eHeard = e.heard; q.eT = t | 1; }
      int w = -1; for (int j = 0; j < q.nWords && w < 0; j++) if (!memcmp(q.words[j].id, e.id, 6)) w = j;
      const bool fresh = w < 0;
      if (fresh) { if (q.nWords < MAX_WORDS) w = q.nWords++; else { w = 0; for (int j = 1; j < MAX_WORDS; j++) if (after(q.words[w].t, q.words[j].t)) w = j; } memcpy(q.words[w].id, e.id, 6); q.words[w].w = W_NONE; }
      if (fresh || wSt(e.word) != W_NONE || wSt(q.words[w].w) == W_NONE) q.words[w].w = e.word;   // "no word" never overwrites a word
      q.words[w].t = t;
    }
    bool vis = false;                                          // sections (radio only: nothing on the home Wi-Fi gets here)
    for (const uint8_t *s2 = fr.tail, *end = fr.tail + fr.tailLen; s2 + 2 <= end && s2[0]; s2 += 2 + s2[1]) {
      if (s2 + 2 + s2[1] > end) break;                         // cut short: not read
      if (s2[0] == SEC_VISIT && s2[1] >= VIS_LEN && !vis) {    // (a longer one: its first 14 bytes)
        vis = true; memcpy(q.vis, s2 + 2, VIS_LEN);
        // its moment, in my clock; one more than a minute from the frame's own clock is not believed
        const uint32_t at = get32(q.vis + 9); const int32_t d = (int32_t)(at - fr.clk);
        q.visAt = (!at || d > 60000 || d < -60000) ? 0 : ((at - q.off) | 1);
      }
    }
    q.visOn = vis; if (vis) { q.visT = t | 1; q.visN++; }
    confirm(q, i, t);
  }

  void filter(Peer &q, uint32_t now) {
    int8_t s[NS]; int n = 0;
    for (int k = 0; k < q.gn; k++) { const int idx = (q.gi - q.gn + k + NS) % NS; if (now - q.gt[idx] < tune.winMs) s[n++] = q.g[idx]; }
    q.n = (uint8_t)n; q.top = UNKNOWN; for (int k = 0; k < n; k++) if (s[k] > q.top) q.top = s[k];
    if (n < tune.minN) { q.med = q.p75 = UNKNOWN; return; }
    for (int a = 1; a < n; a++) for (int b = a; b > 0 && s[b - 1] > s[b]; b--) { const int8_t x = s[b]; s[b] = s[b - 1]; s[b - 1] = x; }
    q.med = s[n / 2]; q.p75 = s[(3 * n) / 4];
  }
  void leaderStep(Peer &q, uint32_t now) {
    const int t = ta(q);
    const bool echoOk = q.eT && now - q.eT <= tune.echoMs && q.eMed != UNKNOWN;
    // the pair's value, both directions; only if I hear it fairly well myself (its echo of me could be made up)
    const int pm = (echoOk && q.med != UNKNOWN && q.med + t >= tune.in - tune.veto) ? ((q.med + q.eMed) >> 1) + t : UNKNOWN;
    const int pq = q.p75 == UNKNOWN ? UNKNOWN : ((echoOk && q.eP75 != UNKNOWN) ? (q.p75 + q.eP75) >> 1 : q.p75) + t;
    const uint8_t f = held(q, me.id);
    auto decide = [&](uint8_t S) { q.mine = mkW(S, wSt(f) == S ? wEp(f) : wSt(f) ? wEp(f) + 1 : rng.next()); q.holdT = 0; };
    auto set = [&](uint8_t S) { q.mine = mkW(S, wEp(q.mine) + 1); q.holdT = q.vetoT = 0; };
    switch (wSt(q.mine)) {
      case W_NONE:                                             // just met, or I restarted
        if (now - q.decT0 >= tune.undecidedMs) decide(W_FAR);
        else if (q.n >= tune.firstN && pm != UNKNOWN) decide(pm >= tune.in ? W_NEAR : pq != UNKNOWN && pq <= tune.out ? W_FAR : (wSt(f) ? wSt(f) : W_FAR));
        break;
      case W_FAR:                                              // entering needs a fresh echo: both directions
        if (pending(q.vetoUntil, now) || pm == UNKNOWN || q.n < tune.minN || pm < tune.in) q.holdT = 0;
        else if (!q.holdT) q.holdT = now | 1;
        else if (now - q.holdT >= tune.enterMs) set(W_NEAR);
        break;
      case W_NEAR:
        if (wSt(f) == W_FAR && wEp(f) == wEp(q.mine)) {        // the other one says no
          if (!q.vetoT) q.vetoT = now | 1;
          else if (now - q.vetoT >= tune.vetoMs) { set(W_FAR); q.vetoUntil = (now + tune.vetoBackoffMs) | 1; return; }
        } else q.vetoT = 0;
        if (pq != UNKNOWN && pq <= tune.out) { if (!q.holdT) q.holdT = now | 1; else if (now - q.holdT >= tune.leaveMs) set(W_FAR); }
        else q.holdT = 0;                                      // unknown keeps NEAR and starts the wait again
        break;
    }
  }
  void followerStep(Peer &q, uint32_t now) {
    const int t = ta(q);
    const int om = q.med == UNKNOWN ? UNKNOWN : q.med + t, oq = q.p75 == UNKNOWN ? UNKNOWN : q.p75 + t;
    const uint8_t l = held(q, me.id);                          // its decision
    if (wSt(l) == W_FAR) { q.mine = l; q.holdT = 0; }
    else if (wSt(l) == W_NEAR) {
      if (q.mine == l) {                                       // I said yes to this one: no, once I clearly don't hear it near
        if (oq != UNKNOWN && oq <= tune.out - tune.veto) {
          if (!q.holdT) q.holdT = now | 1;
          else if (now - q.holdT >= tune.leaveMs) { q.mine = mkW(W_FAR, wEp(l)); q.vetoedEp = (uint8_t)(wEp(l) | 0x80); q.holdT = 0; }
        } else q.holdT = 0;
      } else if (q.vetoedEp == (wEp(l) | 0x80)) q.mine = mkW(W_FAR, wEp(l));   // still no to that one
      else if (q.n >= tune.minN && om != UNKNOWN) q.mine = om >= tune.in - tune.veto ? l : mkW(W_FAR, wEp(l));
      else if (wEp(q.mine) != wEp(l) || wSt(q.mine) == W_NONE) q.mine = W_NONE;   // nothing of my own yet: say nothing
    }
  }
  bool agreedRow(const Peer &q) const {
    if (!(q.via & AIR)) return false;
    const uint8_t d = leads(q) ? q.mine : held(q, me.id), a = leads(q) ? held(q, me.id) : q.mine;
    return wSt(d) == W_NEAR && wSt(a) == W_NEAR && wEp(d) == wEp(a);
  }
  bool edge(const Peer &x, const Peer &y) const {               // two others: near by their own words
    const bool xl = memcmp(x.id, y.id, 6) < 0; const Peer &lo = xl ? x : y, &hi = xl ? y : x;
    const uint8_t d = held(lo, hi.id), a = held(hi, lo.id);
    return wSt(d) == W_NEAR && wSt(a) == W_NEAR && wEp(d) == wEp(a);
  }
  void groups(uint32_t now) {                                   // my group: me and every door joined to me by near pairs
    int par[MAX_PEERS + 1]; for (int k = 0; k <= MAX_PEERS; k++) par[k] = k;
    auto root = [&](int k) { while (par[k] != k) k = par[k] = par[par[k]]; return k; };
    auto join = [&](int a, int b) { a = root(a); b = root(b); if (a != b) par[a] = b; };
    auto node = [&](int i) { return (p[i].shown == S_FAR || p[i].shown == S_NEAR) && (p[i].via & AIR); };
    for (int i = 0; i < MAX_PEERS; i++) if (node(i) && p[i].agreed) join(i, MAX_PEERS);
    for (int i = 0; i < MAX_PEERS; i++) for (int j = i + 1; j < MAX_PEERS; j++) if (node(i) && node(j) && edge(p[i], p[j])) join(i, j);
    int mem[MAX_PEERS + 1], n = 0; const int r = root(MAX_PEERS);
    for (int k = 0; k <= MAX_PEERS; k++) if ((k == MAX_PEERS || node(k)) && root(k) == r) mem[n++] = k;
    auto idOf = [&](int k) { return k == MAX_PEERS ? me.id : p[k].id; };
    for (int a = 1; a < n; a++) for (int b = a; b > 0 && memcmp(idOf(mem[b - 1]), idOf(mem[b]), 6) > 0; b--) { const int x = mem[b]; mem[b] = mem[b - 1]; mem[b - 1] = x; }
    uint32_t h = 2166136261u; for (int k = 0; k < n; k++) for (int b = 0; b < 6; b++) h = (h ^ idOf(mem[k])[b]) * 16777619u;
    memcpy(grpLead, idOf(mem[0]), 6); grpN = (uint8_t)n;
    for (int k = 0; k < n; k++) if (mem[k] == MAX_PEERS) grpRank = (uint8_t)k;      // my place in the group by id (waves ripple in this order)
    if (h != grpHash) { const bool first = !grpHash; grpHash = h; grpSince = now; if (!first) event(E_GROUP, -1); }
  }
  void seekStep(uint32_t now) {                                 // bursts, so a door on another access point hears us
    bool want = false;
    for (int i = 0; i < MAX_PEERS; i++) {
      Peer &q = p[i]; if (!confirmed(q)) continue;
      // on another access point of my channel (its hellos say which: heard over the Wi-Fi, or by radio when it is close)
      const bool cand = (q.via & AIR) && q.top != UNKNOWN && q.top + ta(q) >= tune.in - tune.seekCandDb;   // even a few strong copies
      const bool sameCh = me.ch && q.ch == me.ch && ((q.via & LAN) || cand), unheard = !(q.via & AIR);
      const bool a = sameCh && q.bss && me.bss && q.bss != me.bss, b = sameCh && unheard && (!q.bss || !me.bss);
      if (a || b) {
        if (!q.seekT0) q.seekT0 = now | 1;
        const uint32_t el = now - q.seekT0;
        if (!(unheard && el > tune.seekGiveUpMs && el % tune.seekGiveUpMs >= 60000)) want = true;   // failing for 5 min: 1 min in 5
      } else q.seekT0 = 0;
      if (cand && q.eT && now - q.eT < tune.lostMs && q.eHeard < tune.seekHeardMin) {   // it hears too few of my hellos
        if (!q.lossT) q.lossT = now | 1; else if (now - q.lossT >= tune.seekLossMs) want = true;
      } else q.lossT = 0;
    }
    if (want) seekUntil = (now + tune.seekHoldMs) | 1;
    if (seekUntil && !after(seekUntil, now)) seekUntil = 0;
    seek = seekUntil != 0;
  }
  // every 500 ms
  void step(uint32_t now) {
    if (newestT && after(newestT, now)) now = newestT;            // a frame that came in after the caller read the clock
    if (stepped && after(lastStep, now)) now = lastStep;          // and never earlier than the last step
    newestT = 0;
    if (quietUntil && !after(quietUntil, now)) quietUntil = 0;
    for (Peer &q : p) if (q.vetoUntil && !after(q.vetoUntil, now)) q.vetoUntil = 0;
    stepped = true; lastStep = now;
    if (now - tokT >= tune.admitEveryMs) { const uint32_t k = (now - tokT) / tune.admitEveryMs; tokT += k * tune.admitEveryMs;
                                           tokens = (uint8_t)(tokens + k > tune.admitBurst ? tune.admitBurst : tokens + k); }
    for (int i = 0; i < MAX_PEERS; i++) {
      Peer &q = p[i]; if (q.shown == S_EMPTY) continue;
      if (q.shown == S_GONE) { if (now - q.goneT >= tune.showGoneMs) q.shown = S_EMPTY; continue; }
      const uint32_t lost = tune.lostMs > (uint32_t)q.period * 400u ? tune.lostMs : (uint32_t)q.period * 400u;
      const bool airFresh = (q.via & AIR) && now - q.lastAir < lost, lanFresh = (q.via & LAN) && now - q.lastLan < tune.lanLostMs;
      if (!airFresh && !lanFresh && now - q.lastAny >= tune.goneMs) { if (q.shown == S_NEW) q.shown = S_EMPTY; else toGone(i, E_GONE, now); continue; }
      if (q.shown == S_NEW && now - q.lastAny > 10000) { q.shown = S_EMPTY; continue; }     // heard once or twice, then never again
      if ((q.via & AIR) && !airFresh) radioLost(q);
      if ((q.via & LAN) && !lanFresh) q.via &= ~LAN;
      for (int k = 0; k < q.nWords;) {
        if (now - q.words[k].t < tune.wordHoldMs) { k++; continue; }
        // the leader stopped listing me: no more claiming NEAR on my side either (a restarted leader keeps listing me)
        if (!memcmp(q.words[k].id, me.id, 6) && !leads(q) && wSt(q.mine) == W_NEAR) q.mine = mkW(W_FAR, wEp(q.mine));
        q.words[k] = q.words[--q.nWords];
      }
      filter(q, now);
      if (airFresh && (q.caps & C_NEAR)) { if (leads(q)) leaderStep(q, now); else followerStep(q, now); }
    }
    for (int i = 0; i < MAX_PEERS; i++) {
      Peer &q = p[i]; if (!confirmed(q)) continue;
      const bool a = agreedRow(q);
      if (a != q.agreed) { q.agreed = a; q.flips++; st.flips++; event(a ? E_NEAR : E_FAR, i); }
      const uint8_t old = q.shown;
      // a door mostly heard over the Wi-Fi counts as in radio range only once it has samples (not on one stray frame)
      const bool air = (q.via & AIR) && (old != S_LAN || q.n >= tune.minN);
      q.shown = a ? S_NEAR : air ? S_FAR : (q.via & LAN) ? S_LAN : (old == S_NEAR ? S_FAR : (uint8_t)old);
      if ((old == S_FAR || old == S_NEAR) && q.shown == S_LAN) event(E_LAN, i);
    }
    groups(now); seekStep(now);
  }

  // my hello, with every door I hear by radio: near ones first, then the strongest (seq and clk: stamp() when sent)
  int hello(uint8_t *out, uint32_t now) const {
    int idx[MAX_PEERS], n = 0;
    for (int i = 0; i < MAX_PEERS; i++) if ((p[i].shown == S_FAR || p[i].shown == S_NEAR) && (p[i].via & AIR)) idx[n++] = i;
    auto key = [&](int i) { const Peer &q = p[i]; const bool nr = q.agreed || wSt(q.mine) == W_NEAR; return (nr ? 1000 : 0) + (q.med == UNKNOWN ? -200 : q.med); };
    for (int a = 1; a < n; a++) for (int b = a; b > 0 && key(idx[b - 1]) < key(idx[b]); b--) { const int x = idx[b]; idx[b] = idx[b - 1]; idx[b - 1] = x; }
    Pair pr[MAX_PAIRS];
    for (int k = 0; k < n; k++) {
      const Peer &q = p[idx[k]]; memcpy(pr[k].id, q.id, 6); pr[k].med = q.med; pr[k].p75 = q.p75; pr[k].word = q.mine;
      const int h = now - q.lastAir < tune.winMs ? popc(q.rxBits & 0xFFFFF) : 0; pr[k].heard = (uint8_t)(h > 31 ? 31 : h);
    }
    Me m = me; m.flags = pending(quietUntil, now) ? F_TOUCHED : 0;
    return writeHello(m, pr, n, out, tail, tailLen);
  }
  int bye(uint8_t *out, uint8_t reason) const { return writeBye(me, reason, out); }
  // my visit section: its 14 bytes, or none (null). True if it changed (then the next hello should go out soon)
  bool setVisit(const uint8_t *v) {
    uint8_t t[TAIL_MAX]; const uint8_t n = v ? TAIL_MAX : 0; if (v) { t[0] = SEC_VISIT; t[1] = VIS_LEN; memcpy(t + 2, v, VIS_LEN); }
    if (n == tailLen && (!n || !memcmp(t, tail, n))) return false;
    tailLen = n; if (n) memcpy(tail, t, n); return true;
  }
  void quiet(uint32_t now) {                                   // a hand on the glass (XL): the last 2 s and the next 2 s don't count
    for (Peer &q : p) { int w = 0; int8_t g[NS]; uint32_t gt[NS];
      for (int k = 0; k < q.gn; k++) { const int idx = (q.gi - q.gn + k + NS) % NS; if (now - q.gt[idx] > 2000) { g[w] = q.g[idx]; gt[w++] = q.gt[idx]; } }
      memcpy(q.g, g, w); memcpy(q.gt, gt, w * sizeof gt[0]); q.gn = (uint8_t)w; q.gi = (uint8_t)(w % NS); }
    quietUntil = (now + 2000) | 1;
  }
  void channelChanged(uint32_t) { for (Peer &q : p) { clearSamples(q); q.eT = 0; } }     // my channel moved
  void clear() { for (Peer &q : p) q.shown = S_EMPTY; grpN = 1; grpHash = 0; seek = false; seekUntil = 0; }
  // for the page: the pair's value (both directions if fresh) and how many of its last 20 hellos I got
  int pairMed(int i, uint32_t now) const {
    const Peer &q = p[i]; if (q.med == UNKNOWN) return UNKNOWN;
    return (q.eT && age(now, q.eT) <= tune.echoMs && q.eMed != UNKNOWN ? (q.med + q.eMed) >> 1 : q.med) + ta(q);
  }
  int heardOf(int i, uint32_t now) const { return age(now, p[i].lastAir) < tune.winMs ? popc(p[i].rxBits & 0xFFFFF) : 0; }
};
}  // namespace radio
