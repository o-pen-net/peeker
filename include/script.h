// The elf's house, part 3: what he does. The steps scripts are made of, the house's own activities, activities and
// things added by packs, and the actors (the elf and the cat).
#pragma once
#include "world.h"

namespace house {
// ---------------------------------------------------------------- scripts: what he does, step by step
enum Face : uint8_t { F_SOUTH, F_EAST, F_NORTH, F_WEST };
// The numbers are part of the pack format (packs store scripts as these numbers): only ever add at the end.
enum Op : uint8_t { GO, RUN, FACE, PUT, CLIP, ONCE, WAIT, SHOT, CUT, PAN, SET, FRONT, KICK, CHASE, SLIDE, SLEEP, TOCAR, PUSH, LIFT, DOOR, PINGO, PIN, PINSHOT, NUDGE, END,
                    THING, THINGCLIP, MOVE, GONE, SIGN, UNSIGN, CATDO, SYNC, BUILD, TOYGO, OP_N };
enum Flag : uint8_t { FL_TV, FL_NIGHT, FL_COOK, FL_ZZZ, FL_INBED, FL_HOP, FL_COUNT, FL_READ, FL_BALL, FL_N };
struct Step { uint8_t op; int16_t a, b, c, d; };
static_assert(sizeof(Step) == 10 && offsetof(Step, a) == 2 && offsetof(Step, d) == 8, "pack scripts are read in place as Steps");
// GO/RUN x, y        walk or run until his feet are there
// FACE dir           turn and stand
// PUT x, y           move him there at once (onto the sofa, into bed)
// CLIP id, tenths    play an animation in a loop for that long (tenths of a second)
// ONCE id, tenths    play an animation once, then hold its last picture for that long
// WAIT tenths
// SHOT zoom, up      the view follows him at that zoom, centred "up" pixels above his feet (0 for the wide view's fixed height)
// CUT zoom, x, y     the view jumps to a fixed spot;  PAN zoom, x, y  the view glides there
// SET flag, value    TV on, lights out, more steam, z's, toy train running, bouncing
// FRONT n            draw FRONTS[n] over him (-1: nothing)
// KICK vx, vy        send the ball off in the direction he faces;  CHASE  run to where the ball is
// SLIDE x, tenths    glide sideways to x over that time (bouncing along the sofa)
// SLEEP              stay asleep until morning, or until he is wanted at the door
// TOCAR              walk to the toy car, on whichever side leaves room to push it;  PUSH pixels  crawl, pushing the car that far
// LIFT y, tenths     move his feet up or down to y over that time (ducking behind things, peeking out)
// DOOR list          come to the door now (list 0: the usual faces, 1: hide and seek "found you", 2: sleepy good night), then go on
// PINGO dx, which    walk to where the next drawing goes on the wall (which 0), or beside the one just pinned (which 1), dx to the side
// PIN                pin the drawing up;  PINSHOT zoom  cut the view to the drawing just pinned
// NUDGE x0, x1       the ball or the toy car lying between x0 and x1 rolls off to the left (his drawing spot)
// Things (added by packs: Santa, a sleigh, fireworks, a snowman). Up to NTHINGS at once, gone when the activity ends:
// THING slot+layer, clip, x, y     show clip (looping) at x, y (its feet). a = slot + 16 * layer + 128 if facing west;
//                                  layer 0 behind him, 1 in front of him, 2 outside the window (seen through the glass)
// THINGCLIP slot, clip, west, once  change its animation; once 1: play it once and hold the last picture
// MOVE slot, x, y, tenths          glide there over that time;   GONE slot  take it away (-1: all of them)
// SIGN slot+style, x, y, text      a sign on the wall, its top middle at x, y (slot 0 or 1; style 0 a banner: dark board,
//                                  brass edge; style 1 plain letters with a dark edge). text: the pack's entry with the words
// UNSIGN slot                      take it down (-1: both). Signs also go when the activity ends.
// CATDO clip, tenths, x            the cat plays that animation for that long (at x, or where it is if x is -1), then
//                                  goes back to its own life. The clip is one of the pack's cat animations.
// Visits only (two elves, each with his own script; not allowed in packs):
// SYNC n                           wait here until the other elf has reached his SYNC n (or has finished, or 20 s pass)
// BUILD stage                      the toy they build together: 0 the parts appear between them, 1 put together, 2 carved,
//                                  3 painted (finished), 4 it hops to its place by the Christmas tree, 5 a close look at it there
// TOYGO dx                         run to dx beside that place
// CHASE lo, hi, side               (ball, on a visit) run to the ball within lo..hi, standing west (1) or east (2) of it
// In pack scripts, clips numbered 128 and up are the pack's own (XCLIPS), and zooms are for the 160-pixel screen.
#define T(s) ((int16_t)((s) * 10))
static const Step A_CALENDAR[] = { { GO, 249, 292 }, { FACE, F_NORTH }, { SHOT, MID, 70 }, { CLIP, CLIP_IDLE_N, T(2.5) }, { CUT, TIGHT, 249, 146 }, { WAIT, T(4) }, { SHOT, NEAR, 62 }, { CLIP, CLIP_IDLE_N, T(2) }, { END } };
static const Step A_COCOA[] = { { GO, 611, 292 }, { FACE, F_SOUTH }, { SHOT, MID, 66 }, { ONCE, CLIP_MUG_S, T(1) }, { SHOT, NEAR, 66 }, { CLIP, CLIP_DRINK_S, T(6) }, { CUT, TIGHT, 611, 204 }, { CLIP, CLIP_DRINK_S, T(5) },
                                { SHOT, NEAR, 66 }, { CLIP, CLIP_DRINK_S, T(4) }, { ONCE, CLIP_MUG_S, T(1.5) }, { END } };
static const Step A_TV[] = { { GO, 411, 304 }, { FACE, F_NORTH }, { SET, FL_TV, 1 }, { SHOT, MID, 60 }, { ONCE, CLIP_SITFLOOR_N, T(5) }, { CUT, TIGHT, 411, 200 }, { WAIT, T(6) }, { SHOT, NEAR, 50 }, { WAIT, T(6) },
                             { CUT, TIGHT, 411, 200 }, { WAIT, T(4) }, { SHOT, MID, 60 }, { SET, FL_TV, 0 }, { FACE, F_NORTH }, { WAIT, T(1) }, { END } };
static const Step A_MEAL[] = {       // cook at the stove, then sit down and eat
  { GO, 124, 300 }, { FACE, F_WEST }, { ONCE, CLIP_SPOON_E, T(0.6) }, { PUT, 124, 272 }, { SET, FL_COOK, 1 }, { SHOT, MID, 76 }, { CLIP, CLIP_COOK_E, T(5) }, { CUT, NEAR, 84, 200 }, { CLIP, CLIP_COOK_E, T(5) }, { SHOT, NEAR, 70 }, { CLIP, CLIP_COOK_E, T(4) },
  { CUT, TIGHT, 66, 180 }, { CLIP, CLIP_COOK_E, T(3) }, { SET, FL_COOK, 0 }, { PUT, 124, 300 }, { FACE, F_SOUTH }, { SHOT, MID, 66 }, { ONCE, CLIP_CHEER_S, T(0.3) },
  { GO, 236, 296 }, { FACE, F_EAST }, { PUT, 250, 270 }, { FRONT, 2 }, { SHOT, MID, 50 }, { CLIP, CLIP_SITEAT_E, T(7) }, { CUT, NEAR, 288, 196 }, { CLIP, CLIP_SITEAT_E, T(7) }, { SHOT, NEAR, 46 }, { CLIP, CLIP_SITEAT_E, T(7) },
  { FRONT, -1 }, { PUT, 236, 296 }, { FACE, F_SOUTH }, { ONCE, CLIP_STRETCH_S, T(0.5) }, { END } };
static const Step A_TREE[] = { { GO, 630, 298 }, { FACE, F_SOUTH }, { SHOT, MID, 80 }, { CLIP, CLIP_DANCE_S, T(6) }, { SHOT, NEAR, 64 }, { CLIP, CLIP_DANCE_S, T(4) }, { ONCE, CLIP_CHEER_S, T(0.5) }, { CUT, NEAR, 702, 150 }, { WAIT, T(4) }, { SHOT, MID, 70 }, { END } };
static const Step A_WAVE[] = { { FACE, F_SOUTH }, { SHOT, NEAR, 64 }, { ONCE, CLIP_WAVE_S, T(0.5) }, { ONCE, CLIP_WAVE_S, T(1) }, { END } };
static const Step A_WINDOW[] = { { GO, BX + 520, 292 }, { FACE, F_NORTH }, { SHOT, MID, 90 }, { CLIP, CLIP_IDLE_N, T(3) }, { CUT, NEAR, BX + 520, 164 }, { WAIT, T(5) }, { SHOT, NEAR, 70 }, { CLIP, CLIP_IDLE_N, T(3) }, { END } };
static const Step A_BALL[] = {
  { SET, FL_BALL, 1 }, { GO, BX + 310, 300 }, { FACE, F_EAST }, { SHOT, MID, 60 }, { CHASE }, { FACE, F_EAST }, { ONCE, CLIP_KICK_E, T(0) }, { KICK, 230, -260 }, { SHOT, WIDE, 0 }, { WAIT, T(1.2) },
  { CHASE }, { FACE, F_WEST }, { ONCE, CLIP_KICK_E, T(0) }, { KICK, 260, -200 }, { WAIT, T(1.2) }, { SHOT, MID, 60 },
  { CHASE }, { FACE, F_EAST }, { ONCE, CLIP_KICK_E, T(0) }, { KICK, 180, -330 }, { WAIT, T(1.4) },
  { CHASE }, { FACE, F_WEST }, { ONCE, CLIP_KICK_E, T(0) }, { KICK, 200, -240 }, { WAIT, T(1.2) }, { FACE, F_SOUTH }, { SHOT, NEAR, 64 }, { ONCE, CLIP_CHEER_S, T(0.5) }, { END } };
static const Step A_TOYS[] = {       // crawls along the rug pushing his toy car
  { TOCAR }, { SHOT, MID, 44 }, { WAIT, T(0.6) }, { PUSH, 70 }, { SHOT, NEAR, 36 }, { PUSH, 80 }, { SHOT, MID, 44 }, { PUSH, 40 }, { FACE, F_SOUTH }, { SHOT, NEAR, 64 }, { ONCE, CLIP_CHEER_S, T(0.4) }, { END } };
static const Step A_SOFA[] = {       // climbs on the sofa and bounces along it
  { RUN, BX + 108, 322 }, { FACE, F_SOUTH }, { SHOT, MID, 80 }, { ONCE, CLIP_JUMP_S, T(0) }, { PUT, BX + 108, 270 }, { SET, FL_HOP, 1 }, { CLIP, CLIP_JUMP_S, T(2.4) }, { SLIDE, BX + 168, T(3) }, { SHOT, NEAR, 80 }, { SLIDE, BX + 68, T(4) },
  { SLIDE, BX + 118, T(2) }, { SET, FL_HOP, 0 }, { PUT, BX + 118, 322 }, { ONCE, CLIP_CHEER_S, T(0.6) }, { END } };
static const Step A_RUNABOUT[] = { { SHOT, WIDE, 0 }, { RUN, BX + 280, 300 }, { RUN, BX + 500, 300 }, { RUN, BX + 260, 300 }, { RUN, BX + 440, 300 }, { FACE, F_SOUTH }, { SHOT, MID, 64 }, { ONCE, CLIP_JUMP_S, T(0.2) }, { ONCE, CLIP_WAVE_S, T(0.5) }, { END } };
static const Step A_BED[] = {        // says good night at the door; yawns by the bed; cut: he is in bed, lights out; sleeps until morning; cut: up again
  { DOOR, 2 }, { GO, BX + 592, 304 }, { FACE, F_SOUTH }, { SHOT, MID, 64 }, { ONCE, CLIP_STRETCH_S, T(1.2) },
  { SET, FL_INBED, 1 }, { FRONT, 0 }, { CUT, MID, 1450, 236 }, { WAIT, T(2.5) }, { SET, FL_NIGHT, 1 }, { SET, FL_ZZZ, 1 }, { SLEEP },
  { SET, FL_ZZZ, 0 }, { SET, FL_NIGHT, 0 }, { CUT, MID, 1450, 236 }, { WAIT, T(2.5) },
  { SET, FL_INBED, 0 }, { FRONT, -1 }, { FACE, F_SOUTH }, { SHOT, MID, 64 }, { ONCE, CLIP_STRETCH_S, T(0.8) }, { SHOT, NEAR, 64 }, { ONCE, CLIP_WAVE_S, T(0.5) }, { END } };
// hide and seek, he hides: runs behind something, ducks, peeks out a few times, then jumps out. Three places
const int PEEK_UP = 0;
static const Step A_HIDE_CHEST[] = {
  { SHOT, WIDE, 0 }, { RUN, 1172, 300 }, { FRONT, 3 }, { GO, 1132, 272 }, { FACE, F_WEST }, { CLIP, CLIP_WALK_E, 0 }, { SLIDE, 1067, T(1.0) },      // back to the wall, then in behind the chest
  { FACE, F_SOUTH }, { ONCE, CLIP_CROUCH_S, T(0) }, { LIFT, 324, T(0.4) },
  { CUT, MID, 1067, 236 }, { WAIT, T(4) },
  { LIFT, 266, T(0.5) }, { WAIT, T(1.6) }, { LIFT, 324, T(0.3) }, { WAIT, T(3) },
  { CUT, NEAR, 1067, 214 }, { LIFT, 262, T(0.7) }, { WAIT, T(2.2) }, { LIFT, 324, T(0.3) }, { WAIT, T(2.5) },
  { SHOT, MID, 64 }, { LIFT, 272, T(0.3) }, { FACE, F_EAST }, { CLIP, CLIP_WALK_E, 0 }, { SLIDE, 1132, T(1.0) }, { GO, 1172, 300 }, { FRONT, -1 },
  { FACE, F_SOUTH }, { ONCE, CLIP_JUMP_S, T(0) }, { ONCE, CLIP_CHEER_S, T(0.6) }, { END } };
static const Step A_HIDE_CHAIR[] = {
  { SHOT, WIDE, 0 }, { RUN, 490, 300 }, { GO, 530, 266 }, { FACE, F_EAST }, { FRONT, 4 }, { CLIP, CLIP_WALK_E, 0 }, { SLIDE, 620, T(1.5) },        // back to the wall, then in behind the armchair
  { FACE, F_SOUTH }, { ONCE, CLIP_CROUCH_S, T(0) }, { LIFT, 302, T(0.4) },
  { CUT, MID, 614, 226 }, { WAIT, T(4) },
  { LIFT, 236, T(0.5) }, { WAIT, T(1.6) }, { LIFT, 302, T(0.3) }, { WAIT, T(3) },
  { CUT, NEAR, 620, 196 }, { LIFT, 232, T(0.7) }, { WAIT, T(2.2) }, { LIFT, 302, T(0.3) }, { WAIT, T(2.5) },
  { SHOT, MID, 64 }, { LIFT, 266, T(0.3) }, { FACE, F_WEST }, { CLIP, CLIP_WALK_E, 0 }, { SLIDE, 530, T(1.5) }, { FRONT, -1 }, { GO, 490, 300 },
  { FACE, F_SOUTH }, { ONCE, CLIP_JUMP_S, T(0) }, { ONCE, CLIP_CHEER_S, T(0.6) }, { END } };
static const Step A_HIDE_TREE[] = {
  { SHOT, WIDE, 0 }, { RUN, 490, 300 }, { GO, 530, 268 }, { FACE, F_EAST }, { FRONT, 5 }, { CLIP, CLIP_WALK_E, 0 }, { SLIDE, 699, T(2.7) }, { FACE, F_WEST }, { FRONT, 6 },   // along the wall behind the armchair
  { CUT, MID, 690, 214 }, { WAIT, T(4) },
  { CLIP, CLIP_WALK_E, 0 }, { SLIDE, 656, T(0.7) }, { FACE, F_WEST }, { WAIT, T(1.6) },                                 // steps out to peek,
  { FACE, F_EAST }, { CLIP, CLIP_RUN_E, 0 }, { SLIDE, 699, T(0.3) }, { FACE, F_WEST }, { WAIT, T(3) },                       // darts back
  { CUT, NEAR, 664, 200 }, { CLIP, CLIP_WALK_E, 0 }, { SLIDE, 658, T(0.7) }, { FACE, F_WEST }, { WAIT, T(2.2) },
  { FACE, F_EAST }, { CLIP, CLIP_RUN_E, 0 }, { SLIDE, 699, T(0.3) }, { FACE, F_WEST }, { WAIT, T(2) },
  { SHOT, MID, 64 }, { FRONT, 5 }, { CLIP, CLIP_WALK_E, 0 }, { SLIDE, 530, T(2.7) }, { FRONT, -1 }, { GO, 600, 300 },
  { FACE, F_SOUTH }, { ONCE, CLIP_JUMP_S, T(0) }, { ONCE, CLIP_CHEER_S, T(0.6) }, { END } };
static const Step *const HIDES[3] = { A_HIDE_CHEST, A_HIDE_CHAIR, A_HIDE_TREE };
// hide and seek, he counts: face to the wall, counts to ten, looks round the room, then looks for you through the door
static const Step A_SEEK[] = {
  { GO, 1000, 296 }, { FACE, F_NORTH }, { SHOT, MID, 70 }, { CLIP, CLIP_COUNT_N, T(1) }, { SET, FL_COUNT, 1 }, { SHOT, NEAR, 106 }, { CLIP, CLIP_COUNT_N, T(8.4) }, { SET, FL_COUNT, 0 },
  { FACE, F_SOUTH }, { SHOT, MID, 64 }, { ONCE, CLIP_JUMP_S, T(0) },
  { RUN, 1190, 300 }, { FACE, F_SOUTH }, { CLIP, CLIP_IDLE_S, T(1.4) }, { SHOT, WIDE, 0 }, { RUN, 880, 322 }, { FACE, F_SOUTH }, { CLIP, CLIP_IDLE_S, T(1.2) },
  { DOOR, 1 }, { END } };
// reading on the floor by the fire; the cat comes and curls up next to him
static const Step A_READ[] = {
  { GO, 470, 302 }, { FACE, F_SOUTH }, { SHOT, MID, 60 }, { SET, FL_READ, 1 }, { CLIP, CLIP_READ_S, T(9) }, { CUT, NEAR, 492, 254 }, { CLIP, CLIP_READ_S, T(9) },
  { CUT, TIGHT, 470, 232 }, { CLIP, CLIP_READ_S, T(6) }, { SHOT, MID, 60 }, { CLIP, CLIP_READ_S, T(7) }, { SET, FL_READ, 0 },
  { SHOT, WIDE, 0 }, { FACE, F_SOUTH }, { ONCE, CLIP_STRETCH_S, T(0.3) }, { END } };
// drawing at his little desk, then pinning the picture on the wall
static const Step A_DRAW[] = {
  { GO, 1258, 300 }, { NUDGE, 1200, 1316 }, { FACE, F_EAST }, { SHOT, MID, 56 }, { WAIT, T(1.2) }, { WAIT, T(0.3) }, { CUT, MID, 1278, 250 }, { CLIP, CLIP_DRAW_E, T(7) },
  { CUT, NEAR, 1288, 262 }, { CLIP, CLIP_DRAW_E, T(6) }, { SHOT, NEAR, 56 }, { CLIP, CLIP_DRAW_E, T(4) },
  { CUT, MID, 1258, 240 }, { FACE, F_SOUTH }, { ONCE, CLIP_CHEER_S, T(0) },
  { PINGO, 0, 0 }, { FACE, F_NORTH }, { SHOT, MID, 90 }, { CLIP, CLIP_IDLE_N, T(1.2) }, { PIN }, { PINGO, 72, 1 }, { FACE, F_SOUTH }, { PINSHOT, TIGHT }, { WAIT, T(3.5) },
  { SHOT, MID, 64 }, { ONCE, CLIP_WAVE_S, T(0.3) }, { END } };
// visits (docs/VISITS.md section 3): he waits at the round window for his friend's door to say yes (the visit engine says
// go, or that it is off; after a minute he gives up by himself), and is glad to be home again afterwards
static const Step A_PARK[] = { { RUN, BX + 520, 292 }, { FACE, F_NORTH }, { SHOT, WIDE, 0 }, { CLIP, CLIP_IDLE_N, T(60) }, { END } };      // (wide: no zoom as he sets off)
static const Step A_HOME[] = { { FACE, F_SOUTH }, { SHOT, MID, 64 }, { ONCE, CLIP_CHEER_S, T(0.6) }, { END } };
// hosting a visiting elf: what the two do together, the host's part and the guest's, started at the same moment once
// both have finished the one before (house.h). The guest stands to the host's right, and every joint activity ends
// that way. After the arrival wave they take turns: something to do (JOINTS below), a moment's talk, the next thing.
// Arriving, they turn to each other and wave (WAVE_E, the wave seen from the side: raise, wave twice, lower), the guest
// a moment after the host; in a house from before that clip, both face us and wave (J_ARRIVE_S).
struct Joint { const Step *host, *guest; };
// (ONCE with no hold: the clip's last picture is his arm half lowered, not a pose to stand in)
static const Step J_ARRIVE_H[] = { { FACE, F_EAST }, { SHOT, MID, 70 }, { WAIT, T(0.3) }, { ONCE, CLIP_WAVE_E, T(0) }, { FACE, F_EAST }, { WAIT, T(0.9) }, { END } };
static const Step J_ARRIVE_G[] = { { FACE, F_WEST }, { WAIT, T(0.6) }, { ONCE, CLIP_WAVE_E, T(0) }, { FACE, F_WEST }, { WAIT, T(0.6) }, { END } };
static const Step J_ARRIVE_SH[] = { { FACE, F_SOUTH }, { SHOT, MID, 70 }, { ONCE, CLIP_WAVE_S, T(0.2) }, { ONCE, CLIP_WAVE_S, T(0.6) }, { END } };
static const Step J_ARRIVE_SG[] = { { FACE, F_SOUTH }, { WAIT, T(0.2) }, { ONCE, CLIP_WAVE_S, T(0.1) }, { ONCE, CLIP_WAVE_S, T(0.5) }, { END } };
// between two things they do: a moment facing each other, as if talking about what next
static const Step J_TALK_H[] = { { FACE, F_EAST }, { SHOT, MID, 70 }, { CLIP, CLIP_IDLE_E, T(2) }, { END } };
static const Step J_TALK_G[] = { { FACE, F_WEST }, { CLIP, CLIP_IDLE_E, T(2) }, { END } };
// dancing by the tree, side by side; then a cheer and a wave to each other
static const Step J_DANCE_H[] = { { RUN, 575, 300 }, { FACE, F_SOUTH }, { SHOT, MID, 80 }, { SYNC, 1 }, { CLIP, CLIP_DANCE_S, T(6) }, { ONCE, CLIP_CHEER_S, T(0.5) },
                                  { FACE, F_EAST }, { ONCE, CLIP_WAVE_E, T(0) }, { FACE, F_EAST }, { WAIT, T(0.5) }, { END } };
static const Step J_DANCE_G[] = { { RUN, 645, 300 }, { FACE, F_SOUTH }, { SYNC, 1 }, { CLIP, CLIP_DANCE_S, T(6) }, { ONCE, CLIP_CHEER_S, T(0.5) },
                                  { FACE, F_WEST }, { WAIT, T(0.3) }, { ONCE, CLIP_WAVE_E, T(0) }, { FACE, F_WEST }, { WAIT, T(0.2) }, { END } };
// ball: they kick it to each other across the rug, three times each (each waits at a SYNC for the other's kick); the
// cat joins in. Each keeps to his own half (CHASE lo, hi) and behind the ball (side), and the kicks are soft, so both
// stay in the picture; first the ball rolls over to the host's side
static const Step J_BALL_H[] = { { SET, FL_BALL, 1 }, { RUN, BX + 310, 300 }, { NUDGE, BX + 345, BX + 530 }, { FACE, F_EAST }, { SHOT, WIDE, 0 }, { SYNC, 1 }, { WAIT, T(0.8) },
  { CHASE, BX + 290, BX + 385, 1 }, { FACE, F_EAST }, { ONCE, CLIP_KICK_E, T(0) }, { KICK, 150, -250 }, { SYNC, 2 }, { FACE, F_EAST }, { SYNC, 3 }, { WAIT, T(0.9) },
  { CHASE, BX + 290, BX + 385, 1 }, { FACE, F_EAST }, { ONCE, CLIP_KICK_E, T(0) }, { KICK, 140, -290 }, { SYNC, 4 }, { FACE, F_EAST }, { SYNC, 5 }, { WAIT, T(0.9) },
  { CHASE, BX + 290, BX + 385, 1 }, { FACE, F_EAST }, { ONCE, CLIP_KICK_E, T(0) }, { KICK, 150, -320 }, { SYNC, 6 }, { FACE, F_EAST }, { SYNC, 7 },
  { RUN, BX + 330, 300 }, { FACE, F_SOUTH }, { SHOT, MID, 64 }, { ONCE, CLIP_CHEER_S, T(0.5) }, { END } };
static const Step J_BALL_G[] = { { RUN, BX + 470, 300 }, { FACE, F_WEST }, { SYNC, 1 },
  { SYNC, 2 }, { WAIT, T(0.9) }, { CHASE, BX + 405, BX + 490, 2 }, { FACE, F_WEST }, { ONCE, CLIP_KICK_E, T(0) }, { KICK, 150, -240 }, { SYNC, 3 }, { FACE, F_WEST },
  { SYNC, 4 }, { WAIT, T(0.9) }, { CHASE, BX + 405, BX + 490, 2 }, { FACE, F_WEST }, { ONCE, CLIP_KICK_E, T(0) }, { KICK, 140, -280 }, { SYNC, 5 }, { FACE, F_WEST },
  { SYNC, 6 }, { WAIT, T(0.9) }, { CHASE, BX + 405, BX + 490, 2 }, { FACE, F_WEST }, { ONCE, CLIP_KICK_E, T(0) }, { KICK, 150, -250 }, { SYNC, 7 },
  { RUN, BX + 440, 300 }, { FACE, F_SOUTH }, { ONCE, CLIP_CHEER_S, T(0.5) }, { END } };
// tag: the guest chases the host round the rug, a little behind him; caught, they jump and swap; then a cheer
static const Step J_TAG_H[] = { { SHOT, WIDE, 0 }, { RUN, BX + 300, 300 }, { FACE, F_EAST }, { SYNC, 1 }, { RUN, BX + 500, 300 }, { RUN, BX + 270, 300 }, { RUN, BX + 450, 300 },
  { FACE, F_WEST }, { SYNC, 2 }, { FACE, F_SOUTH }, { ONCE, CLIP_JUMP_S, T(0) }, { SYNC, 3 }, { WAIT, T(0.8) }, { RUN, BX + 280, 300 }, { RUN, BX + 470, 300 }, { RUN, BX + 340, 300 },
  { SYNC, 4 }, { FACE, F_SOUTH }, { SHOT, MID, 64 }, { ONCE, CLIP_JUMP_S, T(0.1) }, { ONCE, CLIP_CHEER_S, T(0.5) }, { END } };
static const Step J_TAG_G[] = { { RUN, BX + 220, 300 }, { FACE, F_EAST }, { SYNC, 1 }, { WAIT, T(0.8) }, { RUN, BX + 470, 300 }, { RUN, BX + 300, 300 }, { RUN, BX + 420, 300 },
  { SYNC, 2 }, { FACE, F_SOUTH }, { ONCE, CLIP_JUMP_S, T(0) }, { SYNC, 3 }, { RUN, BX + 250, 300 }, { RUN, BX + 500, 300 }, { RUN, BX + 420, 300 },
  { SYNC, 4 }, { FACE, F_SOUTH }, { ONCE, CLIP_JUMP_S, T(0.1) }, { ONCE, CLIP_CHEER_S, T(0.5) }, { END } };
// building a toy together, in front of the fire: they face each other and hammer in turn while it takes shape between
// them (parts, bare wood, carved, painted); a cheer; it hops to its place by the tree (world.h Extras), they run after
// it, stand either side and have a close look
const int BUILD_X = 492;
static const Step J_BUILD_H[] = { { RUN, BUILD_X - 42, 300 }, { FACE, F_EAST }, { SHOT, MID, 56 }, { SYNC, 1 }, { BUILD, 0 }, { WAIT, T(0.6) },
  { CLIP, CLIP_HAMMER_E, T(2.5) }, { BUILD, 1 }, { CLIP, CLIP_HAMMER_E, T(2.5) }, { BUILD, 2 }, { CLIP, CLIP_HAMMER_E, T(2.5) }, { BUILD, 3 }, { FACE, F_EAST },
  { SYNC, 2 }, { WAIT, T(0.3) }, { FACE, F_SOUTH }, { ONCE, CLIP_CHEER_S, T(0.3) }, { SHOT, WIDE, 0 }, { BUILD, 4 }, { WAIT, T(0.9) },
  { TOYGO, -48 }, { FACE, F_EAST }, { SYNC, 3 }, { BUILD, 5 }, { CLIP, CLIP_IDLE_E, T(2.8) }, { SHOT, MID, 64 }, { LIFT, 300, T(0.4) }, { END } };      // (LIFT: back onto his line, not in one jump)
static const Step J_BUILD_G[] = { { RUN, BUILD_X + 42, 300 }, { FACE, F_WEST }, { SYNC, 1 }, { WAIT, T(0.9) }, { CLIP, CLIP_HAMMER_E, T(7.5) }, { FACE, F_WEST },
  { SYNC, 2 }, { WAIT, T(0.3) }, { FACE, F_SOUTH }, { ONCE, CLIP_CHEER_S, T(0.3) }, { WAIT, T(0.9) },
  { TOYGO, 48 }, { FACE, F_WEST }, { SYNC, 3 }, { CLIP, CLIP_IDLE_E, T(2.8) }, { LIFT, 306, T(0.4) }, { END } };      // (306: his lane, 300 + GUEST_LANE)
static const Joint J_ARRIVE = { J_ARRIVE_H, J_ARRIVE_G }, J_ARRIVE_S = { J_ARRIVE_SH, J_ARRIVE_SG }, J_TALK = { J_TALK_H, J_TALK_G };
// what they can do together, and how often each is picked (house.h pickTogether; never the same twice running)
enum JointId : uint8_t { JT_DANCE, JT_BALL, JT_TAG, JT_BUILD, JT_COUNT };
static const Joint JOINTS[JT_COUNT] = { { J_DANCE_H, J_DANCE_G }, { J_BALL_H, J_BALL_G }, { J_TAG_H, J_TAG_G }, { J_BUILD_H, J_BUILD_G } };
static const uint8_t JOINT_WEIGHT[JT_COUNT] = { 2, 3, 2, 3 };
static const char *const JOINT_NAMES[JT_COUNT] = { "dance", "ball", "tag", "build" };
static const Step A_JWAIT[] = { { WAIT, T(0.2) }, { END } };      // he waits a moment for his guest to finish his part
// his friend is called home in a hurry: he stays and watches him go (then waves, show.h)
static const Step A_WATCH[] = { { FACE, F_SOUTH }, { CLIP, CLIP_IDLE_S, T(60) }, { END } };
enum ActId : uint8_t { ACT_CALENDAR, ACT_COCOA, ACT_TV, ACT_MEAL, ACT_TREE, ACT_WAVE, ACT_WINDOW, ACT_BALL, ACT_TOYS, ACT_SOFA, ACT_RUNABOUT, ACT_BED,
                       ACT_HIDE, ACT_SEEK, ACT_READ, ACT_DRAW, ACT_COUNT };
static const Step *const ACTS[ACT_COUNT] = { A_CALENDAR, A_COCOA, A_TV, A_MEAL, A_TREE, A_WAVE, A_WINDOW, A_BALL, A_TOYS, A_SOFA, A_RUNABOUT, A_BED,
                                             A_HIDE_CHEST, A_SEEK, A_READ, A_DRAW };
static const uint8_t ACT_WEIGHT[ACT_COUNT] = { 2, 3, 3, 0, 3, 2, 2, 4, 3, 3, 2, 0, 3, 2, 3, 3 };          // how often each is picked in the daytime (meal and bed go by the clock)
static const char *const ACT_NAMES[ACT_COUNT] = { "Check the calendar", "Hot chocolate", "Watch TV", "Cook and eat", "Dance by the tree", "Wave", "Look out of the window",
  "Play ball", "Push the toy car", "Bounce on the sofa", "Run about", "Go to bed", "Hide and seek: he hides", "Hide and seek: he counts", "Read by the fire", "Draw a picture" };
const int DOOR_SCALE = 1500, DOOR_COME_MS = 2600, DOOR_GO_MS = 2200;
// visits: the walk out through the front door and back in (ms; docs/VISITS.md section 3)
const int VISIT_COME_MS = 2400, VISIT_DOWN_MS = 800, HANDLE_MS = 300, OPEN_MS = 1800, HOLD_MS = 3000, CLOSE_MS = 1600, THUD_MS = 120,
          DOOR_SEQ_MS = HANDLE_MS + OPEN_MS + HOLD_MS + CLOSE_MS + THUD_MS, TRAVEL_MS = 1500, UP_MS = 600, INWALK_MS = 2200, GUEST_LAG_MS = 400;
const int VISIT_Y_AT = 314, VISIT_Y_OUT = 580;      // his feet at the glass, and far enough below it to be out of view (house y)
// hosting: the two come in to the door spot -/+ ARRIVE_SIDE and go out at -/+ SEEOFF_SIDE (house pixels); seeing him
// off, the host follows the guest to the glass HOST_LAG_MS later; asked to host, he sets off for the window by
// PARK_CUT_MS (after that his activity is cut short as soon as he stands on the floor, not behind or on furniture), so
// the park starts (READY) well inside the host's PARK_MAX of 20 s (docs/VISITS.md section 7)
const int ARRIVE_SIDE = 50, SEEOFF_SIDE = 60, HOST_LAG_MS = 300, PARK_CUT_MS = 12000;
const int SEEOFF_BEAT_MS = 800;
const int GUEST_LANE = 6;                 // together, a guest walks this many house pixels nearer to us than the host           // seeing off: a moment facing the glass (the view widens) before they walk to it
// his size at the glass: one art pixel per screen pixel in the wide view (512 on the 160 screen; 342 on the 240, whose
// wide view is zoom 192: 192 * 342 / 256 = 256). The XL could take 512 (half as big again); see docs/VISITS.md
static int visitLife = S >= 240 ? 342 : 512;

// activities added by packs: numbered ACT_COUNT + i
const int MAX_XACTS = 32, NTHINGS = 3;
struct XAct { const Step *sc; uint8_t pack, weight, replaces, m0, d0, m1, d1, h0, h1, flags; int doneDay; char name[24]; };
static XAct XACTS[MAX_XACTS]; static int nXActs = 0;
// porthole faces added by packs: they join his usual faces while their pack's dates are open (XDATES; any day without)
const int MAX_XFACES = 24;
static FacePic XFACES[MAX_XFACES]; static uint8_t xfacePack[MAX_XFACES]; static int nXFaces = 0;
static uint8_t xdates[MAX_XPACKS][4];       // each pack's month, day, month, day (0 0 0 0: any day)
static pk::View xview[MAX_XPACKS];          // the packs themselves (signs read their words from them)
static uint8_t xclipBase[MAX_XPACKS];        // pack k's clip 128 + i is CLIPS[xclipBase[k] + i]
inline const char *actName(int a) { return a < ACT_COUNT ? ACT_NAMES[a] : a < ACT_COUNT + nXActs ? XACTS[a - ACT_COUNT].name : "?"; }
inline int actCount() { return ACT_COUNT + nXActs; }
static inline const uint16_t *clipPal(const Clip &cl) { return cl.pal == 0 ? spal : cl.pal == 1 ? cpal : xpal[cl.pal - 2]->ram; }

struct Thing { bool on = false, west = false, once = false; uint8_t clip = 0, layer = 0; int32_t x = 0, y = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0; uint32_t clipT0 = 0, mvT0 = 0, mvD = 0;
  int frameOf(uint32_t now) const { const Clip &cl = CLIPS[clip]; if (cl.n <= 1) return 0; const int f = (int)((now - clipT0) * cl.fps / 1000);
    return f < cl.n ? f : once ? cl.n - 1 : cl.loop + (f - cl.loop) % (cl.n - cl.loop); }
};

// where a script is up to: his own (the house's), or a guest's on a visit (house.h runStep)
struct Cursor { const Step *sc = nullptr; int pc = 0; uint32_t stepT0 = 0; bool entered = false; int32_t slideX0 = 0, goY0 = 0, goX0 = 0;
                int16_t sync = 0; };          // the last SYNC he reached (visits)

struct Elf {
  int32_t x = 560 * 256, y = FLOOR_Y * 256; uint8_t face = F_SOUTH, clip = CLIP_IDLE_S; uint32_t clipT0 = 0; bool once = false; int32_t scale = 256;
  enum St : uint8_t { SCRIPT, DOOR_COME, DOOR_AT, DOOR_GO, VISIT_COME, VISIT_DOWN, AWAY, VISIT_UP, VISIT_IN } st = SCRIPT; uint32_t stT0 = 0; int32_t doorX0 = 0, doorX1 = 0, doorY0 = FLOOR_Y * 256;
  int32_t visX0 = 0, visX1 = 0, visY0 = 0, visS0 = 256; uint32_t visMs = 0;     // a visit walk: from x0 (feet y0, size s0) to x1, over visMs
};

// ---------------------------------------------------------------- the cat
struct Cat {
  int32_t x = 520 * 256, y = (FLOOR_Y + 8) * 256; uint8_t clip = CLIP_CAT_SLEEP_E; uint32_t clipT0 = 0; bool west = false, once = false;
  uint8_t xclip = 255; uint32_t xT0 = 0, xUntil = 0;          // a pack's cat animation (CLIPS[xclip]) playing, set by CATDO
  enum St : uint8_t { NAP, FOLLOW, GO_NAP, PLAY, READER, BED, JUMPDOWN, DOORGO, DOORSIT } st = NAP; uint32_t stT0 = 0, stLen = 30000, pounceT0 = 0; int32_t napX = 520 * 256, y0 = 0;
  void setClip(uint8_t c, uint32_t now, bool o = false) { if (clip != c || o) { clip = c; clipT0 = now; once = o; } }
  int frameOf(uint32_t now) const { const Clip &cl = CAT_CLIPS[clip]; if (cl.n <= 1) return 0; const int f = (int)((now - clipT0) * cl.fps / 1000);
    return f < cl.n ? f : once ? cl.n - 1 : cl.loop + (f - cl.loop) % (cl.n - cl.loop); }
  const Frame &frame(uint32_t now) const {                       // what to draw: its own animation, or a pack's
    if (xclip == 255) return CAT_CLIPS[clip].f[frameOf(now)];
    const Clip &cl = CLIPS[xclip]; const int f = cl.n <= 1 ? 0 : (int)((now - xT0) * cl.fps / 1000);
    return cl.f[cl.n <= 1 ? 0 : f < cl.n ? f : cl.loop + (f - cl.loop) % (cl.n - cl.loop)];
  }
  bool moveTo(int32_t tx, int speed, uint32_t dt, uint32_t now) {      // walks (or runs) along the floor; true when there
    const int32_t sp = speed * 256 * (int32_t)dt / 1000;
    if (tx - x > sp) { x += sp; west = false; } else if (x - tx > sp) { x -= sp; west = true; } else { x = tx; return true; }
    setClip(speed > 80 ? CLIP_CAT_RUN_E : CLIP_CAT_WALK_E, now); y = (floorAt(x >> 8) + 8) * 256; return false;
  }
};
#undef T
}  // namespace house
