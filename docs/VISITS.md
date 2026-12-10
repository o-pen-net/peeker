# Visits between Peekers

When two Peekers are near each other, one elf leaves his house through the front door and comes up in his friend's
house; later he is seen off and comes home the same way. This document describes how that works: what each screen
shows and when, how the door swing is drawn, which file does what, what the doors say to each other by radio, and the
rules that keep an elf from being lost or shown on two doors at once.

The code is the reference. Section numbers here are cited from code comments, so they stay as they are.

Words used throughout:
- **G**, the guest's door: the door whose elf goes visiting. **H**, the host's door: the door he visits.
- **vid**: the visit's number, 1 to 255, from a counter G keeps in flash.
- **The door spot**: the x (house pixels) where an elf walks out to the glass and comes back in.
- **The door sequence**: the front door opening and shutting (section 3, `DOOR_SEQ_MS`).

---

## 1. Overview

**What you see.** The porthole is the window of the house's front door. The door opens outward, so while it swings
the glass sees the room slide away, the doorway's white frame, the log wall of the house front, and then the snowy
yard. Nobody is visible outside: an elf walks up to the glass, crouches and sinks below it, the door opens and shuts,
and on the other door he comes up from under the window.

- On G: he runs to the round window and waits, walks to the glass growing to life size, sinks out of view, the door
  opens and shuts, and the house stays empty except for the cat until he comes home.
- On H: the host walks out the same way, his door opens and shuts, then the host comes up and walks in, and the guest
  comes up 0.4 s later in his own colours. They wave, then do things together (section 6). At the end the host sees
  him off: both walk out, the host comes back alone.

**The safety goal.** An elf is never shown on two doors at once, and never lost. Every rule in section 7 serves one of
those two. The difficult case is radio loss in one direction only, which is why the guest's door, once it has asked
for him back, waits a fixed time (RECALL_WAIT) before showing him again, rather than going by what it hears:

> The guest's door stops hearing the host. Much later, just before the guest's door says BACK, the other direction
> dies too, so the host never hears BACK. The host's silence clock starts only at that second loss, and it releases
> the guest 25 s after it. If the guest's door brought him home after a short wait counted from its own silence (the
> first loss), he would appear at home while the host still showed him, for many seconds.

So the wait is counted from the first BACK and is longer than the host's silence limit plus its release time (section 7,
"Exactly-once rules").

---

## 2. Art and the house pack

Visits need three kinds of art, all in `packs/pack0.bin` (made by `tools/mkassets.py`):

- **The outside picture** (`OUTSIDE`, a 160 x 160 face-style entry): the yard as the glass sees it with the door open at
  rest (110 degrees). `tools/doorview.py outside` makes `art/hd/outside/door110.png` from the panorama
  `art/hd/outside/pano.png`. The code draws the house wall over its left edge. It is bound only if the house has it
  (`if (b.has("OUTSIDE"))`), and a door advertises visits (the `C_VISIT` caps bit) only when it is there.
- **Late clips**: `WAVE_E` (clip 27, the wave seen from the side) and `HAMMER_E` (clip 28, hammering a toy).
  `CLIP_HOUSE_MIN` is 27: every house has the clips before it, later ones may be missing. Late clips take no part in
  working out his colour numbers, so every earlier frame stays byte-identical. Each is bound only if the house has it at
  exactly the length this firmware was built for (`pk::Binder::fits`); otherwise the clip stays empty. So a late clip's
  length is fixed once doors have it.
- **Toys**: the pile of parts and five toys (train, teddy, rocking horse, nutcracker soldier, drum), 48 x 48 props
  with a colour table of their own (`TOY_PAL`, its length read from the house).

What a house without them does:
- without `OUTSIDE`: the door does not take part in visits;
- without `WAVE_E`: they arrive facing us and wave with `WAVE_S` (`J_ARRIVE_S`);
- without `HAMMER_E` or the toys: building is left out of what they do together.

`selfTest()` hashes clips 0 to 26 and the cat, as before visits; `selfTest2()` hashes the late clips (`811c9dc5` for a
house without them). The door's `/selftest` reports both.

The art was made with PixelLab (same character, side view), downscaled and touched up by hand.

---

## 3. Timeline

**Constants** (`include/script.h`, ms):

| Name | ms | What happens |
|---|---|---|
| `VISIT_COME_MS` | 2400 | Walks to the glass, growing from scale 256 to life size |
| `VISIT_DOWN_MS` | 800 | `CROUCH_S` once, then sinks below the bottom edge, faster and faster |
| `HANDLE_MS` | 300 | The latch clicks: the picture jolts 1 px |
| `OPEN_MS` | 1800 | 0 to 110 degrees, smoothstep |
| `HOLD_MS` | 3000 | The outside view |
| `CLOSE_MS` | 1600 | Back to 0 |
| `THUD_MS` | 120 | 1 px jolt as the door shuts |
| `DOOR_SEQ_MS` | 6820 | `HANDLE_MS` through `THUD_MS` |
| `TRAVEL_MS` | 1500 | Between the two doors: H's door opens this long after G's has shut |
| `UP_MS` | 600 | Comes up from under the window |
| `INWALK_MS` | 2200 | Walks in, shrinking to room size |
| `GUEST_LAG_MS` | 400 | The guest comes up this long after the host |

The door's angle over the sequence is `Show::doorDeg`.

**The walks** (`House::visitWalk`). `u` runs 0 to 1024 over a walk and `k = u * u / 1024`, so his size changes as it
would coming nearer: slowly while far, fast close to the glass.
- `VISIT_COME`: x moves linearly to the door spot, feet to `VISIT_Y_AT` (314), scale from 256 to `visitLife`.
- `VISIT_DOWN`: crouches, feet to `VISIT_Y_OUT` (580), out of view.
- `AWAY`: not drawn, not moved.
- `VISIT_UP`: from 580 back to 314 at life size, quick from below and settling.
- `VISIT_IN`: back into the room, shrinking to 256, to a target x.

**Life size** (`visitLife`): one art pixel per screen pixel in the wide view. 512 on the 160 screen; 342 on the 240,
whose wide view is zoom 192 (192 x 342 / 256 = 256). `PEEKER_LIFE=512` in the simulator shows the XL at 1.5 times.

**The door spot** is his x when he sets off, clamped to 170 .. `doorgeom::VISIT_X_MAX` (1230), so the room seen
through the open door is all house (section 4). After a restart with him away it is by the round window.

**Before the walk.**
- G: at his next script boundary he runs to the round window (`A_PARK`, at BX + 520, facing it) and waits. The engine
  says go once the host is ready; he sets off after standing at the window for 1 s (`WINDOW_BEAT_MS`).
- H: asked to host, he finishes his activity and goes to the round window too. His activity ends early where it would
  take him to the porthole, behind furniture or up onto the stool, a chair or the sofa, and after 12 s
  (`PARK_CUT_MS`) it is cut short as soon as he is not up on one of those. READY goes out as he sets off for the
  window, within 20 s of OK.

**Leaving and arriving** (T = 0 is G starting his walk to the glass, after READY):

| T (s) | G (the guest's screen) | H (the host's screen) |
|---|---|---|
| 0.00 to 2.40 | Walks to the glass, growing to life size | Waiting at the round window |
| 2.40 to 3.20 | Crouches, sinks out of view | |
| 3.20 | **Commit**: away record written, then OUT (at = 10.02) on air | Hears OUT a moment later |
| 3.20 to 3.50 | Latch | |
| 3.50 to 5.30 | Door opens: room slides left, the frame, the log wall, the yard; a glint crosses the glass | |
| 5.30 to 8.30 | Outside, snow falling, no elf | |
| 8.30 to 10.02 | Closes, thud | |
| 10.02 on | **The empty house** (below) | |
| 8.32 to 11.52 | | Host walks to the glass and sinks (his door starts at G's shut + `TRAVEL_MS` = 11.52) |
| 11.52 to 18.34 | | Door sequence: open, outside with no elf, close |
| 18.34 | | Host comes up (back to the camera) and walks in to door spot - 50 |
| 18.74 | | **Guest comes up in his colours; IN on air.** Walks in to door spot + 50 |
| 21.54 on | | They face each other and wave (`WAVE_E`, the guest 0.3 s after the host), then the joint activities |

The guest is out of sight from 3.20 to 18.74, about 15.5 s.

**Seeing off** (E is the joint boundary at which the see-off starts):

| T | H | G |
|---|---|---|
| E + 0 | Both face the glass while the view widens (`SEEOFF_BEAT_MS`, 0.8 s) | Empty house |
| E + 0.8 | The guest walks out to door spot + 60 | |
| E + 1.1 | The host follows to door spot - 60 (`HOST_LAG_MS`, 0.3 s) | |
| E + 4.0 | Guest out of view: **released**, SEEOFF (at = the door's shut, E + 11.12) on air, his memory freed | |
| E + 4.3 to 11.12 | Door sequence | |
| E + 11.12 | The host comes up alone, walks in and goes on with his day | |
| E + 12.62 to 19.44 | | Door sequence (SEEOFF.at + `TRAVEL_MS`); the tour has ended 2.5 s before, on the door spot |
| E + 19.44 | | Record cleared, HOME on air for 10 s; he comes up, walks in, cheers (`A_HOME`); the cat comes to him |

**Urgent recall on H** (`hostRecall`): the guest alone walks out from where he is (part-way in: his walk in played
backwards; still at the glass: back down). He is released within 3.5 s. The view cuts to the wide door view; the host
stays in the room, watches, and waves after the door has shut. During that door the host is drawn from the guest's
buffer (`House::guestGone`), so the outside picture is unpacked only once.

**The empty house on G.**
- No script, no activity picked, no porthole peeks, no greetings shown.
- Lights, fire, tree, garland, snow and steam keep running.
- The cat walks to the fire and naps for 40 to 90 s, then walks to 40 px beside the door spot and sits there for 8 to
  15 s (`CAT_SIT_S`), then goes back. When he is home it follows him again.
- The camera tours the house (`House::tourAim`), the same tour every time, no random draws: 2.5 s on the empty door
  spot after the door shuts, then the cat (MID, following it) 18 s, the tree 14 s, the round window (NEAR) 12 s, the
  bed 16 s, round again. A stop more than 200 house pixels away is cut to; a nearer one is glided to.
- `tripHome` ends the tour 2.5 s before his door opens and holds on the door spot. With less than 1.5 s of notice the
  view cuts there at once.

---

## 4. Door geometry and the door-sequence renderer

**`tools/doorview.py` is the single source of the geometry.** Units: the door is 1 wide. Seen from above, the house
front is the plane z = 0 (outside z > 0), the doorway runs from x = 0 (the hinges, on the left seen from outside) to
x = 1. The values come from the printed doors' CAD (door 82.5 mm wide on the XL, frame band 11.25 mm, glass centre
1.22 door widths above the threshold); the rest are choices.

| Constant | Value | What it is |
|---|---|---|
| `FRAME` | 0.136 | The white frame's width on the house front |
| `TRIM` | 0.07 | How far the frame stands proud of the front |
| `REVEAL` | 0.30 | The doorway's depth into the wall |
| `GLASS_Y` | 1.22 | Glass centre above the threshold |
| `LINTEL` | 0.43 | Top of the doorway above the glass (the arch treated as flat) |
| `SNOW` | 1.30 | The snow below the glass (the threshold stands 0.08 above it) |
| `EAVE` | 1.0 | The eave above the glass |
| `GLASS_Z` | 0.03 | The glass sits a little out from the hinge line |
| `ROOM` | 2.0 | The room's picture plane behind the doorway |
| `LOG` | 0.16 | One log course on the house front |
| View | 60 degrees | Across the screen |
| `REST` | 110 degrees | The door open, at rest |

It writes:
- `python3 tools/doorview.py header`: `include/doorgeom.h`, the constants and `VISIT_X_MAX`, the largest camera x
  (house pixels, wide view) from which the door can open with the room still inside the house picture (1230). It reads
  the house picture's width from `include/assets.h`; `sweep.h` refuses to compile if that width changes without it.
- `python3 tools/doorview.py classes`: `tests/doorgeom.txt`, what each screen column sees every 5 degrees at 160 and 240.
- `python3 tools/doorview.py check FILE`: compares the simulator's `doorgeom` output with that file (1 px slack).
- `python3 tools/doorview.py outside`: the outside picture (section 2).

`doorview.py` computes the classes apart from `sweep.h` on purpose, so the test compares two implementations.

**What the glass sees** (160 screen, from `tests/doorgeom.txt`):

| Door angle | What the glass shows |
|---|---|
| 0 to 15 | The room only, sliding left |
| about 20 | The doorway's side (the reveal) enters at the right edge |
| about 40 | The frame and the log wall enter on the right |
| about 65 | The yard first appears, at the far right |
| about 80 | The room has gone behind the reveal |
| about 100 | The frame leaves the left edge |
| 110 (rest) | The log wall as a wedge on the left (columns 0 to 29), the yard on the rest |

**`include/sweep.h`** draws a frame at angle θ. Floats are used per screen column only (at most 240 a frame); per
pixel it is whole numbers, because the small door's chip has no floating-point unit. Its sine and cosine (`sinP`,
`cosP`) and rounding (`rnd`, `whole`) are written out so that every computer gives the same bits.
1. **Column classes.** Each column is a ray from the glass, tested against the doorway's sides, the frame's face and
   sides, and the house front. The result is ROOM, REVEAL, TRIM, WALL or OUT, with its depth.
2. **The room.** The house draws its own picture (`House::render(buf, now, shift, colEnd)`) with the camera moved by
   the room's shift (`sweep::roomShift`, at the middle of the room columns), in the room columns `[0, xr)` only. With
   shift 0 and colEnd S it is the normal render.
3. **The reveal and the trim.** The white painted frame: its face bright, the doorway's sides warmer and darker toward
   the room, with faint board lines; the lintel above, the wooden step below.
4. **The wall.** Log courses at fixed heights (exact per column from the depth), a soffit and a snowy edge above the
   eave, snow from the outside picture at its foot.
5. **Outside columns.** The outside picture, remapped for the glass's yaw away from its rest pose (exact at rest). The
   XL samples the 160 picture at 1.5 times, as it does the faces.
6. **Snow.** 24 flakes from a fixed seed, worked out each frame, on every column that is not room.
7. **Glint.** A slanted band (9 px wide on the 160, 11 on the 240) crossing right to left while θ goes from 35 to 65
   degrees.
8. **Order.** The room (actors included) first, then the other classes over it, then snow and glint.

During the latch and the thud the picture is the house moved down 1 px (`Show::render`).

**Memory.** `sweep.h` keeps nothing in RAM between frames: its column table is on the stack and the snowflakes come
from their seed. The outside picture is unpacked into the shared face buffer once per door. That is safe because no
elf is drawn from that buffer while a door shows: the walking elf is out of view, and at the recall's door the host is
drawn from the guest's buffer.

**The camera.** `Show::doorStart` checks that the camera is on the door spot in the wide view; if it had to move it
there it counts a `doorCuts`, which the tests require to stay 0. In visit states the house's zoom ease always arrives
(at 20 to 30 fps the ease would otherwise stop a few units short of WIDE).

---

## 5. Engine changes, file by file

**include/house.h**
1. **Cursor.** `House` derives from `Cursor { sc, pc, stepT0, entered, slideX0, goY0, goX0, sync }`.
   `runStep(Cursor &, Elf &, bool guest, now, dt)` runs one step for either elf; `setClip`, `idleClip` and
   `frameOf` take an `Elf &`.
2. **The guest's cursor.** It runs GO, RUN, FACE, PUT, CLIP, ONCE, WAIT, KICK, CHASE, SLIDE, LIFT, SYNC, TOYGO and END.
   Every step that acts on the house (the view, lights, furniture, things, signs, the cat, the door) is passed over,
   so joint scripts put those in the host's part. A clip the house lacks is passed over too.
3. **The guest actor.** `struct Guest { bool on; Elf e; Cursor k; Unpacker U; uint16_t *src, *shade; Rng rng; }`.
   `guestPrepare` allocates one frame of room (the largest elf frame in the house pack) and his two colour tables;
   `guestRelease` frees them. His Rng is seeded from the visit; what they do together is drawn from it, never from the
   house's own Rng, so the host's day stays as it was.
4. **`visitWalk(Elf &, his, now, t)`**: the walks of section 3, for either elf. `walkOut`, `walkIn` and `comeUp` set
   them up; `visitOut`, `visitUp` and `visitBack` are the host's own.
5. **`step()`.** A host in a visit state runs `visitWalk`; AWAY skips script, picking and porthole. The guest steps
   when `guest.on` (`guestStep`). Seeing off, the host follows the guest out at `hostOutAt`. Things, lights, extras and
   the cat run as usual.
6. **The camera.** In visit states: the door spot in the wide view. Away: the tour. With a guest in: the midpoint of
   the two, at MID at most while they are more than 120 house pixels apart. The shot holds across joint boundaries.
7. **Rendering with a guest** (`renderPair`). Both elves and the cat are drawn farthest first: on the floor by where
   their feet are (a hiding host by where he stands behind the furniture, his hiding mask right after him), then the
   things in front, the wall end between the rooms over those near it, then an elf on a visit walk (near the glass:
   nearest of all, the nearer the bigger), with the toys by the tree going in between by their own place on the floor.
   The guest is drawn with `drawSpriteT<false>(..., guest.shade, guest.U)`. `render(buf, now, shift, colEnd)` is the
   door swing's entry (section 4).
8. **The cat.** While he is away: the nap and door-wait cycle of section 3. While a guest is in: it keeps to the
   host's outer side, and gets up to watch a toy being built.
9. **`hostBoundary` and `pickTogether`.** At each script boundary with a guest in: first the arrival wave, then in
   turn something to do together and a moment's talk (`J_TALK`). Both cursors start at once when the guest has
   finished his part; until then the host waits (`A_JWAIT`). The pick is by weight, never the same twice running.
10. **Packs.** A pack script that uses SYNC, BUILD or TOYGO is refused ("a step for visits only").

**include/script.h**
- `Elf::St` gains `VISIT_COME, VISIT_DOWN, AWAY, VISIT_UP, VISIT_IN`; `Elf` gains the walk fields (`visX0, visX1,
  visY0, visS0, visMs`). The porthole walks (`DOOR_COME`, `DOOR_GO`, `DOOR_SCALE`) are unchanged.
- The constants of section 3, `ARRIVE_SIDE` 50, `SEEOFF_SIDE` 60, `HOST_LAG_MS` 300, `PARK_CUT_MS` 12000,
  `SEEOFF_BEAT_MS` 800, `GUEST_LANE` 6 and `visitLife`.
- Ops `SYNC`, `BUILD`, `TOYGO` appended after `CATDO` (op numbers are part of the pack format).
- `A_PARK` (to the round window), `A_HOME` (glad to be home), `A_WATCH` (the host watches a recalled guest go).
- `struct Joint { host, guest }`, `J_ARRIVE`, `J_ARRIVE_S`, `J_TALK` and `JOINTS[]` with `JOINT_WEIGHT` and
  `JOINT_NAMES` (section 6). JOINTS is kept apart from `ACTS`: no new `ActId`.

**include/look.h**
- `ELF_ORIG`: the art's own elf colour table. `outfitTable(o, dst)` writes the colours of outfit o into dst; only
  outfit-tagged colours change, so his eyes keep theirs.

**include/world.h, include/draw.h**
- `guestSrc`, `guestShade` (draw.h): a visiting elf's colours and the same as lit; world.h relights them with the room
  (`palDirty`).
- `Unpacker::cap` and `framePx` (draw.h): a guest's buffer holds one frame, and his frames are unpacked in the house's
  own buffer, whose first part changes places with his for the moment.
- `Extras` (world.h): the toy being built and the three toys by the tree.

**include/sweep.h, include/doorgeom.h**: section 4.

**include/show.h**
- `View` gains `DOOR`, drawn by `sweep::render` (latch and thud jolts by `Show::render`).
- His side of a visit (`Trip`): `T_PARK, T_OUT, T_DOOR_OUT, T_AWAY, T_HOME, T_DOOR_IN, T_IN`, driven by `tripPark`,
  `tripGo`, `tripAbort`, `tripHome`, `tripBoot`.
- The host's side: `H_OK .. H_DOOR3`, driven by `hostOk`, `hostArrive`, `hostUp`, `hostSeeOff`, `hostRecall`,
  `hostDrop`, `hostAbort`.
- Every order returns whether it was taken. Events go back through `Show::event()`: `EV_PARKED`, `EV_COMMIT`,
  `EV_HOME`, `EV_READY`, `EV_SHUT`, `EV_GUEST_UP`, `EV_RELEASED`.
- While on a trip or hosting: no porthole peeks; a greeting is let go while he is out of the house and waits otherwise.
- Every order and step takes the later of its own time and the latest seen (`Show::tick`), so an order carrying a
  clock reading a few ms newer than the next step never makes a wait wrap round.
- The trip ends by itself if no script boundary comes in 2 minutes or the wait at the window runs out (a minute).
  Each order's exact rules are in the comments at the top of the visits part of show.h.

**include/visit.h, include/visitglue.h**
- `visit::Engine`: both sides of section 7 in one pure state machine per door (no Arduino, no heap; time comes in as
  a parameter). States: `IDLE, G_PARK, G_ASK, G_WAIT, G_WALK, G_AWAY, G_RECALL, G_RETURN, H_OKED, H_READY, H_ARRIVE,
  H_HOST, H_LEAVE`.
- It reads the other doors' sections from the radio rows, sets its own with `Radio::setVisit`, and gives orders to the
  house through `visit::Port`.
- `visitglue.h`: `ShowPort` joins the Port to Show, and `pump()` passes the house's events to the engine, then steps
  it. Where the record is kept and how much memory there is are left to a subclass (`DoorPort` in main.cpp, `TPort`
  in the tests). static_asserts tie the engine's times to the house's.

**include/radio.h**
- The tail: sections after the pairs, `[type, length, payload]`, type 0 ends them. The tail starts after every pair
  the sender listed (also those beyond the eight a door reads); a frame cut inside its pairs has no tail. The walk
  stops at a section that would run past the frame.
- `C_VISIT = 2` in caps. A row keeps the other door's section from its last radio hello: `vis[14]`, `visOn`, `visAt`
  (its moment in my clock), `visT`, `visN`.
- `Radio::setVisit` sets my section (true if it changed); `hello()` appends it.

**include/radio_esp.h**
- `rebuild()`: builds the next hello at once, so it goes out at the next wake (within 100 ms).

**src/main.cpp**: section 9.

**tools/mkassets.py**: the OUTSIDE entry, the late clips, the toys (section 2).

**tools/sim.cpp**: `PEEKER_VISIT`, `PEEKER_GUEST`, `PEEKER_JOINT`, `PEEKER_TOYS`, `PEEKER_LIFE`, `PEEKER_DOOR`,
the `doorgeom` and `selftest2` commands (the usage comment at its top lists them all).

---

## 6. Joint activities

What the two do together (`script.h` JOINTS), picked by weight, never the same twice running, with a short talk facing
each other in between. Each joint is a host part and a guest part; `SYNC n` makes each wait until the other has
reached his `SYNC n` (or has finished, or 20 s pass), and they pass it on the same frame. The guest walks
`GUEST_LANE` (6) house pixels nearer to us than the host, so where they cross one passes in front of the other.

| Joint | Weight | What they do |
|---|---|---|
| Arrival | first | Face each other and wave (`WAVE_E`, the guest a moment later); without the clip, face us and wave |
| Dance | 2 | Side by side by the fireplace, in step, then a cheer and a wave |
| Ball | 3 | The host nudges the ball over; they kick it to and fro three times each, soft kicks, each keeping to his half (`CHASE lo, hi, side`); the cat joins in; the play area is narrower while two play |
| Tag | 2 | The guest chases the host round the rug; caught, they jump and swap; a cheer |
| Build | 3 | At the fireplace, a pile of parts between them; they hammer (`HAMMER_E`) while it becomes bare wood, carved, then painted; a cheer; it hops to its place by the tree, they run after it and the camera takes a close look |

**Toys.** Train, teddy, rocking horse, soldier and drum are built in turn. There are three places by the tree; the
fourth toy takes the oldest one's place, so the three there are always different. A visit cut short: a painted toy
still goes to its place, a half-built one is put away. Without a guest nothing is built. The toys by the tree are kept
in flash across restarts (section 9).

---

## 7. Radio protocol

### The VISIT section (type 1): 2 B header and 14 B payload, little-endian

| Offset | Size | Field |
|---|---|---|
| 0 | 6 | The other door's id |
| 6 | 1 | vid, 1 to 255, from G's counter in flash (0 is never sent) |
| 7 | 1 | Phase |
| 8 | 1 | who: b0 the elf, b1 the cat. Only 1 is sent; H answers NO to anything else |
| 9 | 4 | at: a moment in the sender's clock (`millis()`); 0 = none |
| 13 | 1 | n: the stay (ASK, OK) or the time he has been in (IN), in 10 s units |

Phase numbers are part of the format: only ever add.
- Sent by G: 1 ASK, 2 OUT (at = when his door will have shut; 0 after a restart), 3 BACK, 4 HOME (kept 10 s),
  5 DROP (kept 3 s).
- Sent by H: 16 OK, 17 READY, 18 IN, 19 SEEOFF (at = when the host's door will have shut; kept until HOME is heard,
  or 20 s), 20 NO (kept 3 s, never a reason).
- Live phases (a visit is going on): ASK, OUT, BACK, OK, READY, IN. Final: HOME, DROP, SEEOFF, NO.

**Receiving** (`Radio::heard`):
- Sections come only from radio hellos, after the duplicate and late filter and after the clock offset update. Nothing
  heard over the home Wi-Fi gets there.
- `visAt = at - offset`, in my clock; 0 if `at` is 0 or more than 60 s from the frame's own clock.
- A longer payload is read by its first 14 bytes; unknown section types are skipped.

**Hello size**: 48 B fixed part, 10 B per pair, 16 B section: 74 B with one pair, 144 B with eight (limit 240).

**When a section changes phase**, `step()` returns true and the caller calls `air::rebuild()`, so the new phase is on
air within about 100 ms.

### Guest door G (owns the elf)

- **IDLE: when to ask.** An ask naming this door is answered first (the host side below). Otherwise it asks when all
  of these hold:
  - visits are on, this door advertises `C_VISIT`, and its own last word is no longer on air;
  - the ask is due (or forced with `/cmd visit=<id>`);
  - no door heard by radio has a section in a live phase;
  - the time is known, and the stay plus a quarter of an hour fit before his bedtime;
  - a friend is heard by radio, agreed near and has `C_VISIT`; unless forced, it has been near for at least 60 s
    (`NEAR_MS`) and is not the pair visited in the last 15 minutes (`COOL_MS`); and the group has been unchanged
    for 10 s (`GROUP_MS`);
  - the house takes `tripPark` (if not, it tries again in 20 s).

  Timers: the first ask 2 to 5 minutes after a friend came near; then 8 to 20 minutes after a visit; 5 to 10 minutes
  after an ask that failed. The stay asked for is 2 to 4 minutes, drawn from the engine's own Rng. A forced ask is
  forgotten after a minute if it cannot be made.
- **G_PARK.** He finishes what he is doing and runs to the window. At the boundary (`EV_PARKED`) the engine takes the
  next vid and sends ASK. Asked by another door meanwhile, it drops its plan and hosts instead.
- **G_ASK.** OK or READY naming v: G_WAIT (a shorter stay in the answer is taken). NO, the host's section in a live
  visit with another door, switched off, far, or no answer in 6 s (`ASK_WAIT`): DROP and back off. Crossed asks (each
  asking the other): the lower id's ask stands; the higher id drops its own and answers.
- **G_WAIT.** READY naming v: G_WALK (`tripGo`). DROP on: NO; the host busy with another door; 2 hellos in a row not
  naming v; the host restarted; its goodbye (BYE); switched off; host silent 8 s (`OK_SILENT`); far; 25 s since OK
  (`READY_WAIT`).
- **G_WALK.** Before the commit, NO, the host busy with another door, 2 hellos not naming v, the host restarted, its
  BYE, switched off, host silent 8 s, or 30 s since READY (`WALK_MAX`) turns him back into the room and sends DROP.
  If the house no longer takes the abort, he is out already: the commit event is on its way and G_AWAY handles it. At the end of DOWN (`EV_COMMIT`): **write the record** (if that fails: DROP), then OUT(v, at = the
  door's shut moment). Then G_AWAY.
- **G_AWAY.**
  - Straight to **G_RETURN** on: SEEOFF(v) (door at `visAt + TRAVEL`, or in 0.5 s if the moment is unknown); NO(v);
    the host's radio BYE.
  - To **G_RECALL** (BACK on air) on: the host restarted (its boot number differs from its last hello that named the
    visit as host); host silent 20 s (`G_SILENT`); 2 hellos in a row not naming v; no IN within 40 s of the commit
    (`IN_WAIT`); the stay plus 5 minutes (`MAX_AWAY_EXTRA`); his bedtime minus 5 minutes; switched off; 20 s after a
    restart with no word from the host (`BOOT_WAIT`).
  - A host that has restarted is told BACK rather than trusted: its new run could have said OK again to an ASK still
    on air. Its stateless NO then brings him home within a hello or two.
- **G_RECALL.** SEEOFF: return at its moment. NO or BYE: return in 0.5 s. Otherwise return with the door now once 32 s
  (`RECALL_WAIT`) have passed since BACK.
- **G_RETURN.** `tripHome(at)`. At the shut (`EV_HOME`): clear the record, HOME on air for 10 s, IDLE with the
  15-minute pair cooldown.
- **Restart with a record** (`beginAway`): the house starts with him away (`tripBoot`) and sends OUT(v, at = 0); the
  rules of G_AWAY apply.

### Host door H (keeps no record)

- **IDLE.**
  - **Stateless NO**: a section naming this door with OUT or BACK, for a visit it is not hosting, gets NO(v).
  - **On ASK** (the lowest id if several, not one already answered NO): reply OK(v, n) when all of these hold:
    - visits on, both doors have `C_VISIT`, the pair agreed near, who == 1;
    - the time is known, and the stay, cut to end a quarter of an hour before its own bedtime, is at least 60 s
      (n is that stay);
    - no other door heard by radio is in a live visit (asks to this door excepted);
    - memory for a guest (`memOk`) and a free house (`hostOk`: not asleep, not at night, not in bed, not hiding, not
      at the porthole).

    On OK it copies the guest's name and outfit from the row and prepares his colours and buffer. Otherwise NO(v).
- **H_OKED.** The host goes to the window; `EV_READY` sends READY. NO on: the house gave up; DROP, HOME or BACK for v;
  G naming another door; 2 hellos not naming v; switched off; G silent 8 s; far; 20 s (`PARK_MAX`).
- **H_READY.** OUT(v): his door opens at `D0 = max(visAt + TRAVEL, now + 3200)` (3200 ms is his walk out,
  `HOST_WALK`); `hostArrive(D0)`. NO on: DROP, HOME or BACK; another door; absent; switched off; G silent 25 s; 30 s
  without OUT (`OUT_WAIT`).
- **H_ARRIVE.** He walks out, his door opens and shuts. At the shut (`EV_SHUT`): if G's section still says OUT(v),
  G is not silent and visits are on, the host and then the guest come up (`hostUp(true)`), IN on air when the guest
  comes up; otherwise the host comes up alone and NO is sent.
- **H_HOST.**
  - **Urgent see-off** (`hostRecall`, the guest walks out now): BACK, HOME or DROP for v; G heard but not naming v for
    2 s (`ABSENT_MS`); G's radio BYE; G silent 25 s (`HOST_SILENT`); memory running low (`memLow`).
  - **Orderly see-off** (`hostSeeOff`, at the next joint boundary): the stay is over; far while still heard; its own
    bedtime minus 10 minutes; switched off, or `/cmd visit=end`.
- **H_LEAVE.** An orderly see-off turns urgent on any urgent reason or after 45 s (`LEAVE_MAX`); an urgent one that has
  not released after 7 s is dropped. At the guest out of view (`EV_RELEASED`): the vid goes on the dead list (the last
  8), SEEOFF(v, at) on air, IDLE.
- **Hard release** (`Engine::hardRelease`, from `visitBye` before a restart, an update or a Wi-Fi change): the guest is
  gone at once, the vid is dead, the section is cleared. Only then may the radio's goodbye go out.

### Timers (`include/visit.h`)

| Timer | ms | Note |
|---|---|---|
| `TRAVEL` | 1500 | H's door opens this long after G's has shut |
| `HOST_WALK` | 3200 | The host's walk out (`VISIT_COME_MS + VISIT_DOWN_MS`) |
| `ASK_WAIT` | 6000 | G: no answer to ASK |
| `OK_SILENT` | 8000 | Before he sets off: the other door silent |
| `PARK_MAX` | 20000 | H: from OK to READY |
| `READY_WAIT` | 25000 | G: from OK to READY |
| `OUT_WAIT` | 30000 | H: from READY to OUT |
| `WALK_MAX` | 30000 | G: from READY to the commit |
| `G_SILENT` | 20000 | G away: the host silent |
| `HOST_SILENT` | 25000 | H: the guest's door silent; more than the radio's own `lostMs` (20000) |
| `ABSENT_MS` | 2000 | H: the guest's door no longer names the visit |
| `ABSENT` | 2 hellos | G: hellos in a row that do not name the visit |
| `RELEASE_MAX` | 3500 | H: from the order to the guest out of view; at least `VISIT_COME_MS + VISIT_DOWN_MS + 100` |
| `BUILD_MAX` | 500 | A hello is at most this old when sent |
| `RECALL_WAIT` | 32000 | At least `HOST_SILENT + RELEASE_MAX + BUILD_MAX + 2000` = 31000 |
| `IN_WAIT` | 40000 | G away: no IN after the commit |
| `BOOT_WAIT` | 20000 | G restarted with him away: no word from the host |
| `FINAL_KEEP` | 10000 | HOME stays on air |
| `NO_KEEP` | 3000 | NO and DROP stay on air |
| `SEEOFF_KEEP` | 20000 | SEEOFF stays until HOME is heard, or this long (his way home takes about 15.4 s) |
| `MAX_AWAY_EXTRA` | 300000 | G away: at most the stay and this |
| `LEAVE_MAX` | 45000 | H: an orderly see-off that has not started walking |
| `NEAR_MS`, `GROUP_MS` | 60000, 10000 | Asking: the pair near this long, the group unchanged this long |
| `COOL_MS` | 900000 | The same pair again: not within 15 minutes |

### Exactly-once rules

- **S1** G stops drawing him when he is out of view, and writes its record before OUT is ever sent.
- **S2** H draws a guest only for a visit it said OK to in this run, after hearing OUT by radio, while G still says OUT
  at the moment he would come up, and never after it has said NO or SEEOFF for that visit.
- **S3** G shows him again only after SEEOFF or NO by radio, the host's goodbye (sent only after a hard release), or
  RECALL_WAIT after it first said BACK. A host seen to have restarted is told BACK; its NO then brings him home.
- **S4** H lets him go within 3.5 s of hearing BACK, HOME, DROP, the section gone, or a goodbye; and 25 s after the
  last radio frame from G at the latest.
- **S5** Every state ends on a timer, and MAX_AWAY bounds G whatever H says.

**Why it holds.** With `rebuild()`, every hello G sends more than about 0.5 s after BACK carries BACK. So either H hears
BACK and releases within 3.5 s, or the last frame H heard from G is older than BACK + 0.5 s and H releases by BACK +
29 s. That is before BACK + 32 s, and G still plays a 6.82 s door sequence before he is visible.

### Failure cases

| Case | Outcome |
|---|---|
| Both deaf, under 20 s | No change |
| Both deaf, longer | H releases at 25 s. G recalls at 20 s, and opens his door 32 s later |
| H deaf to G | H releases at 25 s and sends SEEOFF; G brings him home |
| G deaf to H | G says BACK at 20 s; H releases within 3.5 s |
| G unplugged before the commit | No record, no OUT; the host never takes him in |
| G unplugged after the commit, briefly | G restarts away and sends OUT; the visit goes on |
| G unplugged after the commit, for long | H releases at 25 s; at G's restart the stateless NO, or BOOT_WAIT plus RECALL_WAIT, brings him home |
| H restarts | G sees the boot number change and says BACK; H's stateless NO brings him home |
| H gone for good | G_SILENT plus RECALL_WAIT: 20 + 32 s, then his door |
| Both restart | G has the record, H answers NO to OUT, he comes home |
| Friends switched off on H | The guest is seen off in order first, then the radio stops |
| Friends switched off on G while he is away | He is called home first; the radio stays on until he is |
| An update, a restart or a Wi-Fi change on H | `visitBye` hard-releases first, even if the update then fails |
| G has no radio at all while away | The engine runs against silence and brings him home |
| Far while heard | Orderly see-off |
| A third door, crossed asks, two asks at one host | The lower id wins; one visit at a time among doors that hear each other |
| A door without `C_VISIT` (older firmware, or visits off) | Never asked |
| Forgery over the home Wi-Fi | No effect: sections are read from radio hellos only |
| Radio forgery (a spoofed sender) | Can show an elf on two doors until the timers clear it; MAX_AWAY bounds it; never loses him |

**Privacy.** NO never carries a reason, and bedtime is never on air. Which door is visiting which is visible to anyone
listening; the door ids are on air anyway.

---

## 8. Tests

All of these run in `tools/regress.sh` (see the README, "Tests"), and the fingerprint lines are in
`tests/fingerprints.txt`.

**The simulator** (`tools/sim.cpp`), one house:
- `door_160/240`: the door swing alone (`PEEKER_DOOR`); `doorgeom_160/240`: `sweep.h`'s column classes against
  `tests/doorgeom.txt` (from `tools/doorview.py`).
- His side: `visitleave_*`, `visitaway_160` (the empty house), `awayboot_160` (starting away),
  `visitunpark_160`, `visitabort_*`, `visitnocommit_160`, `visittoys_160`, `visitseek_160`, `tripedge_*`.
- The host's side: `visithost_*`, `visitrecall_160`, `visitnever_160` (OUT heard but the friend never there: the host
  comes up alone), `visitdrop_160`, `hostedge_*`, `hostoff_*`, `hostcut_160`, `hostmeal_*`.
- Joint activities: `joint_<name>_160/240`, `jointtimes_<name>`, `jointedge_<name>_*`, `joint_build_toy`,
  `joint_build_cut_*`, `joint_build_fourth*`, `hidetoys_160`, `jointmixed_*`, `jointmixed_order`,
  `visit_inflates_*` (frames unpacked per second with two elves stays under 26).
- Compatibility: `selftest2_*`, `oldhouse_*`, `prevfw_*` (the new house on the firmware from before visits),
  `hostoldhouse_*` and `selftest2_oldhouse` (this firmware with the older house).

**`tests/visit_timeline.py`** checks the simulator's log against section 3: every phase within a frame of its time,
the second at the window, no camera cut by a door, no refused order, the outside picture unpacked at most once per
door, a recall released within 3.5 s, no guest memory held outside a visit, and every run ending in his normal day.

**`tests/host_ready.cpp`**: for every activity, asked to host at every 0.2 s through it: READY within 20 s of OK.

**`tests/visit_fuzz.cpp`**: random orders for Show's trip and host state machines, on time, with disruptions, and in
any order at any moment, with rules checked on every frame.

**`tests/radio_test.cpp`**: `radio_visitwire` (the golden `tests/radio/hello_visit.hex`, read back; the moment in my
clock; not from the home Wi-Fi; sections cut short, too long, unknown, longer; ten pairs; a pair cut short),
`radio_visitrow` (the whole path from `setVisit` to the other door's row), `radio_visit`; the fuzz sends random
tails. `hello_visit_oldfw` (`tests/hello_read.cpp`) checks that the radio.h from before visits reads a hello with a
section exactly as one without.

**`tests/visit_test.cpp`**: real houses (Show, never drawn), visit engines and radios for two to four doors over the
virtual air of `tests/vair.h`. A ledger is checked on every house frame: an elf is never on two doors, never out of
sight for longer than the scenario allows (20 s on the normal path, more after a failure), everyone is home at the
end with no record or guest memory left, and a vid is never used twice in a pair. Scenarios cover acceptance and every
way of declining, radio loss both ways and each way (including the case of section 1), unplugging either door, three
and four doors, distance, switches and updates, bedtime and the night, the clock wrapping at 2^31 and 2^32 ms, clock
drift, every timer of section 7 against its number, S2 and S4 directly, and random storms of faults on 2 to 4 doors
(also under the address sanitizer). `visittest log` is a fingerprint of what the engines did; `visittest pair` draws
the two houses side by side (`visitpair_160/240`).

---

## 9. On the door: storage, page and commands

`src/main.cpp` joins the engine to the door (`friendsTick`): each loop pass the house's events go to the engine, the
engine's orders to the house, and its section into the next hello (`air::rebuild()` when the phase changes).

- **Flash** (Preferences): the away record `vrec` (10 bytes: version, host id, vid, who, stay), the visit counter
  `vid`, the switch `visits` (default on), and the toys by the tree `toys` (4 bytes). The record is read before the
  start-up picture, which then shows no elf.
- **`visitBye(reason)`** replaces every radio goodbye: a guest in this house is let go first.
- **Friends switched off** during a visit: the visit ends as it should, then the radio goes off. With a record in
  flash the radio runs until he is home, whatever the switch says; with no radio at all the engine runs against
  silence and brings him home.
- **The switch** needs friends on and a house with the outside picture; `C_VISIT` is advertised only then.
- **Page and commands**: the Visits switch, "Send him over" next to a near friend, a status line; `/visit?on=0|1`,
  `/visit?to=<id>`, `/visit?end=1`; `/cmd visit=<id>|end`, `/cmd toys=n`; serial `visit [<id> | end]`; `/info` has
  `visits`, `visit`, `visit_with`, `visit_why` and counts. Peeks, chosen activities and greetings by hand are refused
  while a trip is on.
- **Memory guard** (`DoorPort`): on the small door a guest is taken with 45 KB of heap free and one block of 26 KB;
  he is called home when less than 12 KB stay free for two seconds. On the XL his buffer is in PSRAM (64 KB of PSRAM
  and 14 KB of heap must be free), and the line is 8 KB.

---

## 10. Resources

**Memory while hosting.** The guest's buffer holds one frame (the largest elf frame in the house pack, about 11.9 KB)
plus 1 KB of colours (512 B as drawn, 512 B as lit). On the small door it comes from the heap; on the XL the buffer is
in PSRAM. His frames are unpacked in the house's own buffer, which swaps with his for the moment (`draw.h framePx`).

**Hello.** At most 144 B (eight pairs and the section), under the 240 B limit.

**The door swing's cost.** Time to draw one frame, averaged over 0 to 110 degrees in steps of 2, sending to the screen
not included, measured on the doors with `EXTRA_FLAGS=-DPEEKER_BENCH ./build.sh` and `/cmd?bench=1`:

| | C3 (no FPU) | S3 (FPU) |
|---|---|---|
| The house alone | 21.4 ms | 24.9 ms |
| Door swing, whole numbers per pixel (`include/sweep.h`) | 25.5 ms | 22.2 ms |
| Door swing, floats per pixel (`tests/bench/sweep_float.h`) | 135.6 ms | 42.1 ms |
| Door open, no room drawn, whole numbers | 11.5 ms | 5.4 ms |
| Door open, no room drawn, floats per pixel | 139.3 ms | 27.3 ms |

Whole numbers per pixel are 12 times faster on the C3 and 5 times faster on the S3: the rounding, `floorf` and
float-to-int conversions per pixel cost more than the S3's FPU saves. The floats that remain (per column) are cheap.
The swing costs about what a normal frame costs. These figures were taken when `sweep.h` still drew the whole room in
every column; it now draws the room only in the columns that see it.
