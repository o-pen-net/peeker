// Made by tools/mkassets.py from art/hd/. Do not edit.
#pragma once
#include <stdint.h>
struct Frame { uint16_t w, h; int16_t ax, ay; const uint8_t *z; uint16_t zlen; uint8_t dict, ox, oy, tw, th; };   // w x h colour numbers, raw-deflate packed (zlen 0: not packed; dict 1: packed against the frame before); ax, ay: box corner to the point between his feet; ox, oy, tw, th: the part actually drawn
struct Clip { const Frame *f; uint8_t n, fps, loop, pal; };       // loop: the frame it repeats from; pal: 0 the elf's colours, 1 the cat's, 2 + k pack k's
const int MAX_CLIPS = 128;             // the elf's clips, then the clips added by packs (numbered from CLIP_COUNT_)
struct FacePic { const uint8_t *z; uint16_t zlen; const uint16_t *pal; const uint8_t *tag; uint16_t npal; };   // 160 x 160, zlib-packed, own colours; tag: which colours are his outfit (see ELF_TAG)
#include "pack.h"
const int ROOM_W = 1552, ROOM_H = 336, ROOM_NSEG = 7, ROOM_BX = 760, ROOM_POST_X0 = 752, ROOM_POST_X1 = 780;
const int ZONE_FIRE_START = 87, ZONE_FIRE_N = 27;
const int ZONE_CANDLE_START = 114, ZONE_CANDLE_N = 6;
const int ZONE_TREE_START = 120, ZONE_TREE_N = 38;
const int ZONE_GARLAND_START = 158, ZONE_GARLAND_N = 12;
const int ZONE_TV_START = 170, ZONE_TV_N = 30;
const int ZONE_GLASS_START = 200, ZONE_GLASS_N = 2;
const int ROOM_PAL_N = 202;
const int ELF_PAL_N = 256;
enum ClipId : uint8_t { CLIP_STAND_S, CLIP_STAND_E, CLIP_STAND_N, CLIP_IDLE_S, CLIP_IDLE_E, CLIP_IDLE_N, CLIP_WALK_E, CLIP_WALK_S, CLIP_WALK_N, CLIP_RUN_E, CLIP_KICK_E, CLIP_WAVE_S, CLIP_CHEER_S, CLIP_JUMP_S, CLIP_DANCE_S, CLIP_STRETCH_S, CLIP_DRINK_S, CLIP_MUG_S, CLIP_COOK_E, CLIP_SPOON_E, CLIP_SITEAT_E, CLIP_PUSH_E, CLIP_SITFLOOR_N, CLIP_CROUCH_S, CLIP_COUNT_N, CLIP_READ_S, CLIP_DRAW_E, CLIP_WAVE_E, CLIP_HAMMER_E, CLIP_COUNT_ };
const int ELF_MAXF = 11880;    // the largest frame, in bytes (its unpack buffer holds two)
const int CLIP_HOUSE_MIN = 27;     // every house has the clips before this one; later ones may be missing (n 0)
#define HAVE_PROP_BALL 1
#define HAVE_PROP_STOOL 1
#define HAVE_PROP_CAR 1
#define HAVE_PROP_SLEEPHEAD 1
#define HAVE_PROP_DRAWING_SANTA 1
#define HAVE_PROP_DRAWING_TREE 1
#define HAVE_PROP_DRAWING_CAT 1
#define HAVE_PROP_TOY_PARTS 1
#define HAVE_PROP_TOY_TRAIN 1
#define HAVE_PROP_TOY_TEDDY 1
#define HAVE_PROP_TOY_HORSE 1
#define HAVE_PROP_TOY_SOLDIER 1
#define HAVE_PROP_TOY_DRUM 1
const int CAT_PAL_N = 78;
enum CAT_ClipId : uint8_t { CLIP_CAT_STAND_E, CLIP_CAT_SIT_S, CLIP_CAT_WALK_E, CLIP_CAT_RUN_E, CLIP_CAT_SLEEP_E, CLIP_CAT_POUNCE_E, CLIP_CAT_COUNT_ };
const int CAT_MAXF = 4992;    // the largest frame, in bytes (its unpack buffer holds two)
const int FACE_PEEK_START = 0, FACE_PEEK_N = 2;
const int FACE_MAIN_START = 2, FACE_MAIN_N = 12;
const int FACE_SLEEPY_START = 14, FACE_SLEEPY_N = 2;
const int FACE_GREET_START = 16, FACE_GREET_N = 2;
#define FACE_GREET_PICS 2
enum FaceName : uint8_t { FACE_PEEK_A = 0, FACE_PEEK_B = 1, FACE_CHEEK = 2, FACE_KNOCK_A = 3, FACE_KNOCK_B = 4, FACE_LAUGH = 5, FACE_NOSE_A = 6, FACE_NOSE_B = 7, FACE_SEARCH = 8, FACE_SILLY_A = 9, FACE_SILLY_B = 10, FACE_WINK = 11, FACE_WOW_A = 12, FACE_WOW_B = 13, FACE_YAWN_A = 14, FACE_YAWN_B = 15, FACE_WAVE_A = 16, FACE_WAVE_B = 17 };
const int FACE_N = 18;
const int MASK_ARMCHAIR_X0 = 566, MASK_ARMCHAIR_Y0 = 186, MASK_ARMCHAIR_X1 = 656, MASK_ARMCHAIR_Y1 = 336;
#define HAVE_MASK_ARMCHAIR 1
const int MASK_CHEST_X0 = 1025, MASK_CHEST_Y0 = 217, MASK_CHEST_X1 = 1109, MASK_CHEST_Y1 = 336;
#define HAVE_MASK_CHEST 1
const int MASK_TABLE_X0 = 262, MASK_TABLE_Y0 = 206, MASK_TABLE_X1 = 349, MASK_TABLE_Y1 = 273;
#define HAVE_MASK_TABLE 1
const int MASK_TREE_X0 = 653, MASK_TREE_Y0 = 83, MASK_TREE_X1 = 748, MASK_TREE_Y1 = 281;
#define HAVE_MASK_TREE 1

// Filled from the packs at start by bindAssets()
static const uint16_t *ZONE_FIRE_BASE;
static const uint8_t *ZONE_FIRE_GROUP;
static const uint16_t *ZONE_CANDLE_BASE;
static const uint8_t *ZONE_CANDLE_GROUP;
static const uint16_t *ZONE_TREE_BASE;
static const uint8_t *ZONE_TREE_GROUP;
static const uint16_t *ZONE_GARLAND_BASE;
static const uint8_t *ZONE_GARLAND_GROUP;
static const uint16_t *ZONE_TV_BASE;
static const uint8_t *ZONE_TV_GROUP;
static const uint16_t *ZONE_GLASS_BASE;
static const uint8_t *ZONE_GLASS_GROUP;
static const uint16_t *ROOM_PAL;
static const uint32_t *ROOM_OFF;
static const uint8_t *ROOM_DATA;
static const uint16_t *TOY_PAL;
static uint32_t TOY_PAL_N;      // (how many colours this house's toys have; 0: none)
static const uint8_t *ELF_TAG;
static const uint16_t *ELF_PAL;
static Frame F_STAND_S[1];
static Frame F_STAND_E[1];
static Frame F_STAND_N[1];
static Frame F_IDLE_S[8];
static Frame F_IDLE_E[8];
static Frame F_IDLE_N[8];
static Frame F_WALK_E[8];
static Frame F_WALK_S[8];
static Frame F_WALK_N[8];
static Frame F_RUN_E[8];
static Frame F_KICK_E[8];
static Frame F_WAVE_S[8];
static Frame F_CHEER_S[8];
static Frame F_JUMP_S[8];
static Frame F_DANCE_S[8];
static Frame F_STRETCH_S[8];
static Frame F_DRINK_S[8];
static Frame F_MUG_S[1];
static Frame F_COOK_E[8];
static Frame F_SPOON_E[1];
static Frame F_SITEAT_E[7];
static Frame F_PUSH_E[8];
static Frame F_SITFLOOR_N[6];
static Frame F_CROUCH_S[6];
static Frame F_COUNT_N[8];
static Frame F_READ_S[12];
static Frame F_DRAW_E[8];
static Frame F_WAVE_E[12];
static Frame F_HAMMER_E[5];
static Clip CLIPS[MAX_CLIPS];
static Frame PROP_BALL;
static Frame PROP_STOOL;
static Frame PROP_CAR;
static Frame PROP_SLEEPHEAD;
static Frame PROP_DRAWING_SANTA;
static Frame PROP_DRAWING_TREE;
static Frame PROP_DRAWING_CAT;
static Frame PROP_TOY_PARTS;
static Frame PROP_TOY_TRAIN;
static Frame PROP_TOY_TEDDY;
static Frame PROP_TOY_HORSE;
static Frame PROP_TOY_SOLDIER;
static Frame PROP_TOY_DRUM;
static const uint8_t *CAT_TAG;
static const uint16_t *CAT_PAL;
static Frame F_CAT_STAND_E[1];
static Frame F_CAT_SIT_S[1];
static Frame F_CAT_WALK_E[8];
static Frame F_CAT_RUN_E[6];
static Frame F_CAT_SLEEP_E[8];
static Frame F_CAT_POUNCE_E[8];
static Clip CAT_CLIPS[6];
static FacePic FACES[18];
static FacePic OUTSIDE_PIC;          // the yard with the door open (null z: this house has none)
static const uint8_t *MASK_ARMCHAIR;
static const uint8_t *MASK_CHEST;
static const uint8_t *MASK_TABLE;
static const uint8_t *MASK_TREE;

// Finds every table above in the packs (newest first, pack 0 last). nullptr if all are there, else what is missing.
inline const char *bindAssets(const pk::View *packs, int n) {
  pk::Binder b(packs, n);
  ZONE_FIRE_BASE = b.array<uint16_t>("ZONE_FIRE_BASE", 27);
  ZONE_FIRE_GROUP = b.array<uint8_t>("ZONE_FIRE_GROUP", 27);
  ZONE_CANDLE_BASE = b.array<uint16_t>("ZONE_CANDLE_BASE", 6);
  ZONE_CANDLE_GROUP = b.array<uint8_t>("ZONE_CANDLE_GROUP", 6);
  ZONE_TREE_BASE = b.array<uint16_t>("ZONE_TREE_BASE", 38);
  ZONE_TREE_GROUP = b.array<uint8_t>("ZONE_TREE_GROUP", 38);
  ZONE_GARLAND_BASE = b.array<uint16_t>("ZONE_GARLAND_BASE", 12);
  ZONE_GARLAND_GROUP = b.array<uint8_t>("ZONE_GARLAND_GROUP", 12);
  ZONE_TV_BASE = b.array<uint16_t>("ZONE_TV_BASE", 30);
  ZONE_TV_GROUP = b.array<uint8_t>("ZONE_TV_GROUP", 30);
  ZONE_GLASS_BASE = b.array<uint16_t>("ZONE_GLASS_BASE", 2);
  ZONE_GLASS_GROUP = b.array<uint8_t>("ZONE_GLASS_GROUP", 2);
  ROOM_PAL = b.array<uint16_t>("ROOM_PAL", 202);
  ROOM_OFF = b.array<uint32_t>("ROOM_OFF", 2352);
  ROOM_DATA = b.array<uint8_t>("ROOM_DATA", 0);
  TOY_PAL = b.arrayLen<uint16_t>("TOY_PAL", TOY_PAL_N);
  ELF_TAG = b.array<uint8_t>("ELF_TAG", 256, true);
  ELF_PAL = b.array<uint16_t>("ELF_PAL", 256);
  b.frames("F_STAND_S", F_STAND_S, 1);
  b.frames("F_STAND_E", F_STAND_E, 1);
  b.frames("F_STAND_N", F_STAND_N, 1);
  b.frames("F_IDLE_S", F_IDLE_S, 8);
  b.frames("F_IDLE_E", F_IDLE_E, 8);
  b.frames("F_IDLE_N", F_IDLE_N, 8);
  b.frames("F_WALK_E", F_WALK_E, 8);
  b.frames("F_WALK_S", F_WALK_S, 8);
  b.frames("F_WALK_N", F_WALK_N, 8);
  b.frames("F_RUN_E", F_RUN_E, 8);
  b.frames("F_KICK_E", F_KICK_E, 8);
  b.frames("F_WAVE_S", F_WAVE_S, 8);
  b.frames("F_CHEER_S", F_CHEER_S, 8);
  b.frames("F_JUMP_S", F_JUMP_S, 8);
  b.frames("F_DANCE_S", F_DANCE_S, 8);
  b.frames("F_STRETCH_S", F_STRETCH_S, 8);
  b.frames("F_DRINK_S", F_DRINK_S, 8);
  b.frames("F_MUG_S", F_MUG_S, 1);
  b.frames("F_COOK_E", F_COOK_E, 8);
  b.frames("F_SPOON_E", F_SPOON_E, 1);
  b.frames("F_SITEAT_E", F_SITEAT_E, 7);
  b.frames("F_PUSH_E", F_PUSH_E, 8);
  b.frames("F_SITFLOOR_N", F_SITFLOOR_N, 6);
  b.frames("F_CROUCH_S", F_CROUCH_S, 6);
  b.frames("F_COUNT_N", F_COUNT_N, 8);
  b.frames("F_READ_S", F_READ_S, 12);
  b.frames("F_DRAW_E", F_DRAW_E, 8);
  b.clip("CLIPS", 0, CLIPS[0], F_STAND_S, 1);
  b.clip("CLIPS", 1, CLIPS[1], F_STAND_E, 1);
  b.clip("CLIPS", 2, CLIPS[2], F_STAND_N, 1);
  b.clip("CLIPS", 3, CLIPS[3], F_IDLE_S, 8);
  b.clip("CLIPS", 4, CLIPS[4], F_IDLE_E, 8);
  b.clip("CLIPS", 5, CLIPS[5], F_IDLE_N, 8);
  b.clip("CLIPS", 6, CLIPS[6], F_WALK_E, 8);
  b.clip("CLIPS", 7, CLIPS[7], F_WALK_S, 8);
  b.clip("CLIPS", 8, CLIPS[8], F_WALK_N, 8);
  b.clip("CLIPS", 9, CLIPS[9], F_RUN_E, 8);
  b.clip("CLIPS", 10, CLIPS[10], F_KICK_E, 8);
  b.clip("CLIPS", 11, CLIPS[11], F_WAVE_S, 8);
  b.clip("CLIPS", 12, CLIPS[12], F_CHEER_S, 8);
  b.clip("CLIPS", 13, CLIPS[13], F_JUMP_S, 8);
  b.clip("CLIPS", 14, CLIPS[14], F_DANCE_S, 8);
  b.clip("CLIPS", 15, CLIPS[15], F_STRETCH_S, 8);
  b.clip("CLIPS", 16, CLIPS[16], F_DRINK_S, 8);
  b.clip("CLIPS", 17, CLIPS[17], F_MUG_S, 1);
  b.clip("CLIPS", 18, CLIPS[18], F_COOK_E, 8);
  b.clip("CLIPS", 19, CLIPS[19], F_SPOON_E, 1);
  b.clip("CLIPS", 20, CLIPS[20], F_SITEAT_E, 7);
  b.clip("CLIPS", 21, CLIPS[21], F_PUSH_E, 8);
  b.clip("CLIPS", 22, CLIPS[22], F_SITFLOOR_N, 6);
  b.clip("CLIPS", 23, CLIPS[23], F_CROUCH_S, 6);
  b.clip("CLIPS", 24, CLIPS[24], F_COUNT_N, 8);
  b.clip("CLIPS", 25, CLIPS[25], F_READ_S, 12);
  b.clip("CLIPS", 26, CLIPS[26], F_DRAW_E, 8);
  if (b.fits("F_WAVE_E", 12, "CLIPS", 27)) { b.frames("F_WAVE_E", F_WAVE_E, 12); b.clip("CLIPS", 27, CLIPS[27], F_WAVE_E, 12); } else CLIPS[27] = Clip{};
  if (b.fits("F_HAMMER_E", 5, "CLIPS", 28)) { b.frames("F_HAMMER_E", F_HAMMER_E, 5); b.clip("CLIPS", 28, CLIPS[28], F_HAMMER_E, 5); } else CLIPS[28] = Clip{};
  b.frames("PROP_BALL", &PROP_BALL, 1);
  b.frames("PROP_STOOL", &PROP_STOOL, 1);
  b.frames("PROP_CAR", &PROP_CAR, 1);
  b.frames("PROP_SLEEPHEAD", &PROP_SLEEPHEAD, 1);
  b.frames("PROP_DRAWING_SANTA", &PROP_DRAWING_SANTA, 1);
  b.frames("PROP_DRAWING_TREE", &PROP_DRAWING_TREE, 1);
  b.frames("PROP_DRAWING_CAT", &PROP_DRAWING_CAT, 1);
  if (b.has("PROP_TOY_PARTS")) b.frames("PROP_TOY_PARTS", &PROP_TOY_PARTS, 1); else PROP_TOY_PARTS = Frame{};
  if (b.has("PROP_TOY_TRAIN")) b.frames("PROP_TOY_TRAIN", &PROP_TOY_TRAIN, 1); else PROP_TOY_TRAIN = Frame{};
  if (b.has("PROP_TOY_TEDDY")) b.frames("PROP_TOY_TEDDY", &PROP_TOY_TEDDY, 1); else PROP_TOY_TEDDY = Frame{};
  if (b.has("PROP_TOY_HORSE")) b.frames("PROP_TOY_HORSE", &PROP_TOY_HORSE, 1); else PROP_TOY_HORSE = Frame{};
  if (b.has("PROP_TOY_SOLDIER")) b.frames("PROP_TOY_SOLDIER", &PROP_TOY_SOLDIER, 1); else PROP_TOY_SOLDIER = Frame{};
  if (b.has("PROP_TOY_DRUM")) b.frames("PROP_TOY_DRUM", &PROP_TOY_DRUM, 1); else PROP_TOY_DRUM = Frame{};
  CAT_TAG = b.array<uint8_t>("CAT_TAG", 78, true);
  CAT_PAL = b.array<uint16_t>("CAT_PAL", 78);
  b.frames("F_CAT_STAND_E", F_CAT_STAND_E, 1);
  b.frames("F_CAT_SIT_S", F_CAT_SIT_S, 1);
  b.frames("F_CAT_WALK_E", F_CAT_WALK_E, 8);
  b.frames("F_CAT_RUN_E", F_CAT_RUN_E, 6);
  b.frames("F_CAT_SLEEP_E", F_CAT_SLEEP_E, 8);
  b.frames("F_CAT_POUNCE_E", F_CAT_POUNCE_E, 8);
  b.clip("CAT_CLIPS", 0, CAT_CLIPS[0], F_CAT_STAND_E, 1);
  b.clip("CAT_CLIPS", 1, CAT_CLIPS[1], F_CAT_SIT_S, 1);
  b.clip("CAT_CLIPS", 2, CAT_CLIPS[2], F_CAT_WALK_E, 8);
  b.clip("CAT_CLIPS", 3, CAT_CLIPS[3], F_CAT_RUN_E, 6);
  b.clip("CAT_CLIPS", 4, CAT_CLIPS[4], F_CAT_SLEEP_E, 8);
  b.clip("CAT_CLIPS", 5, CAT_CLIPS[5], F_CAT_POUNCE_E, 8);
  b.faces("FACES", FACES, 18, 16);
  if (b.has("OUTSIDE")) b.faces("OUTSIDE", &OUTSIDE_PIC, 1); else OUTSIDE_PIC = FacePic{};
  MASK_ARMCHAIR = b.array<uint8_t>("MASK_ARMCHAIR", 1800);
  MASK_CHEST = b.array<uint8_t>("MASK_CHEST", 1309);
  MASK_TABLE = b.array<uint8_t>("MASK_TABLE", 737);
  MASK_TREE = b.array<uint8_t>("MASK_TREE", 2376);
  return b.err;
}
