// Each elf his own: his name, the colour of his clothes (hat, tunic, shoes) and of his cat. The art stays as it is;
// at start (and whenever the look changes) the colours tagged as his outfit in the art (ELF_TAG, and each porthole
// face's tags) or as the cat's fur (CAT_TAG) are recoloured. His eyes have colours of their own and stay as they are.
// Recolouring keeps each colour's lightness and puts the new colour on it, so the shading of the art survives.
#pragma once
#include "house.h"
#include "name.h"

namespace house {
struct Look { uint8_t outfit = 0, cat = 0; char name[16] = ""; };
static Look look;
// the choices: 0 is the art's own colour
static const uint8_t OUTFITS[][3] = { { 0, 0, 0 }, { 52, 96, 196 }, { 188, 40, 44 }, { 122, 64, 170 }, { 214, 160, 40 }, { 30, 150, 150 }, { 214, 96, 150 }, { 40, 52, 110 } };
static const char *const OUTFIT_NAMES[] = { "Green", "Blue", "Red", "Purple", "Gold", "Teal", "Pink", "Navy" };
static const uint8_t CATS[][3] = { { 0, 0, 0 }, { 128, 128, 136 }, { 70, 66, 76 }, { 226, 206, 170 }, { 124, 82, 52 }, { 232, 232, 236 } };
static const char *const CAT_NAMES[] = { "Orange", "Grey", "Black", "Cream", "Brown", "White" };
const int N_OUTFITS = sizeof OUTFITS / sizeof OUTFITS[0], N_CATS = sizeof CATS / sizeof CATS[0];
// how the art's own colours look on a swatch (his page and the set-up page show the choices as coloured dots)
static const uint8_t OUTFIT_ART[3] = { 56, 140, 54 }, CAT_ART[3] = { 232, 128, 44 };
const int LOOK_NAME_MAX = 12;                                            // fits the small screen in big letters

// his name, kept to what the screen's font can draw (plain letters, digits and punctuation); false if it had to change
inline bool setName(const char *s) { return cleanName(look.name, s, 1 << 30, LOOK_NAME_MAX); }      // (name.h)

// a colour's lightness put on t: ref is the lightness (0..255) that becomes t itself; darker goes toward black,
// lighter toward white. Whole numbers only (the small door's chip has no floating point).
inline uint16_t tintTo(uint16_t c, const uint8_t *t, int ref) {
  const int r = ((c >> 11) & 31) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31, y = (77 * r + 150 * g + 29 * b) >> 8;
  int o[3];
  for (int k = 0; k < 3; k++) o[k] = y <= ref ? t[k] * y / ref : t[k] + (255 - t[k]) * (y - ref) / (255 - ref);
  return rgb(o[0] > 255 ? 255 : o[0], o[1] > 255 ? 255 : o[1], o[2] > 255 ? 255 : o[2]);
}

static const uint16_t *ELF_ORIG = nullptr;       // the art's own elf colours (set by applyLook; ELF_PAL is his look's)
// the elf colours in outfit o, written to dst (256 entries): a visiting elf (show.h) wears his own. His eyes keep theirs
inline void outfitTable(int o, uint16_t *dst) {
  const uint16_t *src = ELF_ORIG ? ELF_ORIG : ELF_PAL; o = o >= 0 && o < N_OUTFITS ? o : 0;
  for (int i = 0; i < 256; i++) dst[i] = i >= ELF_PAL_N ? 0 : o && ELF_TAG && ELF_TAG[i] == 1 ? tintTo(src[i], OUTFITS[o], 107) : src[i];
}

// Makes the coloured tables for the look (and puts the art's own back for choice 0). Call after the packs are loaded.
inline void applyLook() {
  static const uint16_t *elfOrig = nullptr, *catOrig = nullptr; static uint16_t elfRam[256], catRam[256];
  static const uint16_t *faceOrig[FACE_N > 0 ? FACE_N + MAX_XFACES : 1]; static uint16_t *faceRam[FACE_N > 0 ? FACE_N + MAX_XFACES : 1];
  if (!elfOrig) { elfOrig = ELF_ORIG = ELF_PAL; catOrig = CAT_PAL; propSrc = ELF_PAL; for (int i = 0; i < FACE_N; i++) faceOrig[i] = FACES[i].pal; for (int i = 0; i < nXFaces; i++) faceOrig[FACE_N + i] = XFACES[i].pal; }
  const int o = look.outfit < N_OUTFITS ? look.outfit : 0, c = look.cat < N_CATS ? look.cat : 0;
  if (o && ELF_TAG) { for (int i = 0; i < ELF_PAL_N && i < 256; i++) elfRam[i] = ELF_TAG[i] == 1 ? tintTo(elfOrig[i], OUTFITS[o], 107) : elfOrig[i]; ELF_PAL = elfRam; } else ELF_PAL = elfOrig;
  if (c && CAT_TAG) { for (int i = 0; i < CAT_PAL_N && i < 256; i++) catRam[i] = CAT_TAG[i] == 1 ? tintTo(catOrig[i], CATS[c], 140) : catOrig[i]; CAT_PAL = catRam; } else CAT_PAL = catOrig;
  for (int f = 0; f < FACE_N + nXFaces; f++) {                  // his close-ups at the porthole match
    FacePic &fp = f < FACE_N ? FACES[f] : XFACES[f - FACE_N];
    if (!o || !fp.tag || fp.npal == 0 || fp.npal > 256) { fp.pal = faceOrig[f]; continue; }
    if (!faceRam[f]) faceRam[f] = (uint16_t *)xalloc(fp.npal * 2, true);      // each face keeps its own size (packs restart the door)
    if (!faceRam[f]) { fp.pal = faceOrig[f]; continue; }
    for (int i = 0; i < fp.npal; i++) faceRam[f][i] = fp.tag[i] == 1 ? tintTo(faceOrig[f][i], OUTFITS[o], 107) : faceOrig[f][i];
    fp.pal = faceRam[f];
  }
  palDirty = true; decOf = nullptr;
}
}  // namespace house
