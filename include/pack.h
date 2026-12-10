// Art packs. All the pictures (the house, the elf, the cat, props, faces, masks) live in packs instead of in the
// firmware. A pack is one file: a 32-byte header, a directory of named entries, then the entries' bytes. Pack 0 is
// the house as it ships; a later pack can replace any entry by using the same name (a seasonal re-skin) and the
// firmware looks names up in the newest pack first. The board reads packs straight from flash (memory-mapped), the
// PC simulator from a file. Made by tools/mkassets.py; the layout here and in mkassets.py must match.
//
//   header  "PEEK", u16 version (1), u16 entries, u32 total bytes, u32 CRC-32 of everything after the header,
//           char name[16]
//   entry   char name[22], u8 kind, u8 element size, u32 offset (from the pack's start), u32 bytes      (32 bytes)
//   kinds   1 bytes: plain array (element size 1, 2 or 4), 4-byte aligned
//           2 frames: 20-byte records  u16 w, h; i16 ax, ay; u16 data entry, zlen; u8 dict, ox, oy, tw, th, pad[3]
//           3 clips:  8-byte records   u16 frames entry; u8 n, fps, loop, palette (0 the elf's, 1 the cat's, 2 the
//                                      pack's own XPAL), pad[2]
//           4 faces:  8-byte records   u16 data entry, zlen, palette entry, tags entry (0: none; which colours are
//                                      his outfit and eyes, see ELF_TAG)
//           5 activities: 36-byte records  u16 script entry; u8 weight, replaces (an ActId, 255 none), from month,
//                                      from day, to month, to day (0 0 0 0: any day), from hour, to hour, flags
//                                      (1: once a day, as soon as its time comes), pad; char name[24]
//           6 script: 10-byte steps    u8 op, pad; i16 a, b, c, d   (see Op in house.h; ends with END)
// A pack that adds things (not only replaces) has XCLIPS (its own clips, numbered 128 + i in its scripts), XPAL
// (its colours, if any clip uses them) and XACTS (its activities).
// "entry" numbers in records point into the same pack's directory. All numbers little-endian.
#pragma once
#include <stdint.h>
#include <string.h>

namespace pk {

struct Head { char magic[4]; uint16_t version, n; uint32_t size, crc; char name[16]; };
struct Ent { char name[22]; uint8_t kind, esz; uint32_t off, len; };
struct RFrame { uint16_t w, h; int16_t ax, ay; uint16_t data, zlen; uint8_t dict, ox, oy, tw, th, pad[3]; };
struct RClip { uint16_t frames; uint8_t n, fps, loop, pal, pad[2]; };
struct RFace { uint16_t data, zlen, pal, tag; };
struct RAct { uint16_t script; uint8_t weight, replaces, m0, d0, m1, d1, h0, h1, flags, pad; char name[24]; };
static_assert(sizeof(Head) == 32 && sizeof(Ent) == 32 && sizeof(RFrame) == 20 && sizeof(RClip) == 8 && sizeof(RFace) == 8 && sizeof(RAct) == 36, "pack layout");
enum Kind : uint8_t { BYTES = 1, FRAMES = 2, CLIPS = 3, FACES = 4, ACTS = 5, SCRIPT = 6 };
enum ActFlag : uint8_t { AF_DUE = 1 };


inline uint32_t crc32(const uint8_t *p, uint32_t n) {
  static uint32_t t[256]; static bool made = false;
  if (!made) { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; t[i] = c; } made = true; }
  uint32_t c = 0xFFFFFFFFu; while (n--) c = t[(c ^ *p++) & 255] ^ (c >> 8); return c ^ 0xFFFFFFFFu;
}

struct View {
  const uint8_t *base = nullptr; uint32_t len = 0;
  const Head *head() const { return (const Head *)base; }
  const Ent *ents() const { return (const Ent *)(base + sizeof(Head)); }
};

// an entry of one pack by name (nullptr if it has none, or of another kind)
inline const Ent *findIn(const View &v, const char *name, uint8_t kind) {
  const Ent *e = v.ents(); for (int k = 0; k < v.head()->n; k++) if (!strncmp(e[k].name, name, sizeof e[k].name)) return e[k].kind == kind ? &e[k] : nullptr;
  return nullptr;
}

// Checks a pack in memory. Returns nullptr if it is good, or what is wrong with it.
inline const char *check(const uint8_t *p, uint32_t avail, View &v) {
  if (avail < sizeof(Head)) return "no pack";
  const Head *h = (const Head *)p;
  if (memcmp(h->magic, "PEEK", 4)) return "no pack (wrong start)";
  if (h->version != 1) return "pack is a newer kind";
  if (h->size > avail || h->size < sizeof(Head) + h->n * sizeof(Ent)) return "pack is cut short";
  if (crc32(p + sizeof(Head), h->size - sizeof(Head)) != h->crc) return "pack is damaged";
  const Ent *e = (const Ent *)(p + sizeof(Head));
  for (int i = 0; i < h->n; i++) if (e[i].off + e[i].len > h->size || (e[i].off & 3)) return "pack directory is wrong";
  v.base = p; v.len = h->size; return nullptr;
}

// Finds entries by name across several packs, the first pack in the list winning (newest first, pack 0 last), and
// fills the firmware's tables. The first problem is kept in err; later lookups then do nothing.
struct Binder {
  const View *v; int nv; const char *err = nullptr;
  Binder(const View *packs, int n) : v(packs), nv(n) {}
  bool find(const char *name, uint8_t kind, const View *&pv, const Ent *&pe) {
    for (int i = 0; i < nv; i++) { const Ent *e = v[i].ents(); for (int k = 0; k < v[i].head()->n; k++)
      if (!strncmp(e[k].name, name, sizeof e[k].name)) {
        if (e[k].kind != kind) { fail("wrong kind: ", name); return false; }
        pv = &v[i]; pe = &e[k]; return true; } }
    fail("missing: ", name); return false;
  }
  void fail(const char *what, const char *name) {          // the message outlives the Binder (it is shown on the screen)
    static char why[64]; if (err) return; strncpy(why, what, sizeof why - 1); why[sizeof why - 1] = 0;
    strncat(why, name, sizeof why - strlen(why) - 1); err = why;
  }
  const uint8_t *entryData(const View &pv, uint16_t idx) { return idx < pv.head()->n ? pv.base + pv.ents()[idx].off : nullptr; }
  bool has(const char *name) { for (int i = 0; i < nv; i++) { const Ent *e = v[i].ents(); for (int k = 0; k < v[i].head()->n; k++) if (!strncmp(e[k].name, name, sizeof e[k].name)) return true; } return false; }
  // a clip added after houses were out: is it in this house exactly as this firmware was built for (n frames, clip i
  // of the table with n frames)? If not (an older house, or one where it was redrawn with another length) the
  // firmware does without it; never an error
  bool fits(const char *frames, uint32_t n, const char *table, uint32_t i) {
    const Ent *fe = nullptr, *te = nullptr; const View *tv = nullptr;
    for (int q = 0; q < nv && !(fe && te); q++) { const Ent *e = v[q].ents(); for (int k = 0; k < v[q].head()->n; k++) {
      if (!fe && e[k].kind == FRAMES && !strncmp(e[k].name, frames, sizeof e[k].name)) fe = &e[k];
      if (!te && e[k].kind == CLIPS && !strncmp(e[k].name, table, sizeof e[k].name)) { te = &e[k]; tv = &v[q]; } } }
    if (!fe || !te || fe->len != n * sizeof(RFrame) || (i + 1) * sizeof(RClip) > te->len) return false;
    return ((const RClip *)(tv->base + te->off))[i].n == n;
  }
  // optional: a pack made before this array existed is fine (null, and the firmware does without it)
  template <typename T> const T *array(const char *name, uint32_t count, bool optional = false) {
    if (optional && !has(name)) return nullptr;
    const View *pv; const Ent *pe; if (err || !find(name, BYTES, pv, pe)) return nullptr;
    if (pe->esz != sizeof(T) || pe->len < count * sizeof(T)) { fail("wrong size: ", name); return nullptr; }
    return (const T *)(pv->base + pe->off);
  }
  // a table that may be missing, or of any length: null and n 0 if the house lacks it (never an error)
  template <typename T> const T *arrayLen(const char *name, uint32_t &n) {
    n = 0; if (!has(name)) return nullptr;
    const View *pv; const Ent *pe; if (err || !find(name, BYTES, pv, pe) || pe->esz != sizeof(T)) return nullptr;
    n = pe->len / sizeof(T); return (const T *)(pv->base + pe->off);
  }
  // a table of frames; ram has room for exactly n of them
  void frames(const char *name, Frame *ram, uint32_t n) {
    const View *pv; const Ent *pe; if (err || !find(name, FRAMES, pv, pe)) return;
    if (pe->len != n * sizeof(RFrame)) { fail("wrong frame count: ", name); return; }
    const RFrame *r = (const RFrame *)(pv->base + pe->off);
    for (uint32_t i = 0; i < n; i++) {
      const uint8_t *z = entryData(*pv, r[i].data); if (!z) { fail("frame data missing: ", name); return; }
      ram[i] = Frame{ r[i].w, r[i].h, r[i].ax, r[i].ay, z, r[i].zlen, r[i].dict, r[i].ox, r[i].oy, r[i].tw, r[i].th };
    }
  }
  // one clip of a clip table; its frames must already be in ram
  void clip(const char *table, uint32_t i, Clip &ram, const Frame *frames, uint8_t n) {
    const View *pv; const Ent *pe; if (err || !find(table, CLIPS, pv, pe)) return;
    if ((i + 1) * sizeof(RClip) > pe->len) { fail("clip missing: ", table); return; }
    const RClip &r = ((const RClip *)(pv->base + pe->off))[i];
    if (r.n != n) { fail("wrong clip length: ", table); return; }
    ram = Clip{ frames, r.n, r.fps, r.loop, r.pal };
  }
  // nMin: a house made before the newer faces were added has fewer; those faces are then left empty (z null) and the
  // firmware does without them (show.h), so a door updated over Wi-Fi still starts before its new house arrives
  void faces(const char *name, FacePic *ram, uint32_t n, uint32_t nMin = 0) {
    const View *pv; const Ent *pe; if (err || !find(name, FACES, pv, pe)) return;
    if (!nMin) nMin = n;
    if (pe->len % sizeof(RFace) || pe->len < nMin * sizeof(RFace) || pe->len > n * sizeof(RFace)) { fail("wrong face count: ", name); return; }
    const RFace *r = (const RFace *)(pv->base + pe->off); const uint32_t have = pe->len / sizeof(RFace);
    for (uint32_t i = have; i < n; i++) ram[i] = FacePic{};
    for (uint32_t i = 0; i < have; i++) {
      const uint8_t *z = entryData(*pv, r[i].data), *p = entryData(*pv, r[i].pal);
      if (!z || !p) { fail("face data missing: ", name); return; }
      ram[i] = FacePic{ z, r[i].zlen, (const uint16_t *)p, r[i].tag ? entryData(*pv, r[i].tag) : nullptr, (uint16_t)(pv->ents()[r[i].pal].len / 2) };
    }
  }
};

}  // namespace pk
