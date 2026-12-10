#!/bin/bash
# The engine's regression test: builds the PC simulator for both screens, plays fixed scenes and compares every
# picture with the fingerprints in tests/fingerprints.txt. Any change to how he looks or behaves shows up here.
#   tools/regress.sh            check (exit 1 if anything differs)
#   tools/regress.sh --update   write new fingerprints (only after looking at what changed and meaning it)
# Needs g++, zlib and python3 (apt install g++ zlib1g-dev python3), and two older revisions of this repository, the
# tags v1.9.0 and pre-visits (fetched from origin if this clone lacks them). Run from anywhere; takes a few minutes.
set -e
cd "$(dirname "$0")/.."
DEPTH=; [ "$(git rev-parse --is-shallow-repository 2>/dev/null)" = true ] && DEPTH="--depth 1"     # (a full clone stays full)
# Every program here is built with -ffp-contract=off. Some machines' compilers build for a processor level that has
# fused multiply-add (GitHub's do), and then join a multiply and an add into one step that rounds once instead of
# twice: the door swing's floats came out a last bit different, and a pixel with them. Without the joining, the
# pictures are the same on every machine.
FP=-ffp-contract=off
OUT=${TMPDIR:-/tmp}/peeker-regress; mkdir -p "$OUT"
gcc -O2 -c lib/qrcodegen/pkqr.c -o "$OUT/pkqr.o"
g++ -O2 $FP -Iinclude -Ilib/qrcodegen tools/sim.cpp "$OUT/pkqr.o" -lz -o "$OUT/sim160"
g++ -O2 $FP -DELF_XL -Iinclude -Ilib/qrcodegen tools/sim.cpp "$OUT/pkqr.o" -lz -o "$OUT/sim240"
python3 tools/mkpack.py packs-src/newyear > /dev/null 2>&1 || true      # (needs numpy, Pillow and scipy; the committed pack is used if not)
SCENES=(
  "day:900 10 7 39 240 - 600 0.0166 raw"                      # 15 minutes of a day, he chooses
  "acts:300 10 7 39 1000 e3f97c 600 0.0166 raw"               # read, cook, draw, ball, sofa, hide
  "evening:120 10 7 39 1000 - 1226 0.05 raw"                  # the evening into bedtime
  "all:400 10 11 12 60 0123456789abcdef 480 0.2 raw"          # every activity, door visits every minute
  "hide0:120 10 5 30 1000 cdcd 700 0.0166 raw 0"              # hide and seek, each hiding place
  "hide1:120 10 5 30 1000 cdcd 700 0.0166 raw 1"
  "hide2:120 10 5 30 1000 cdcd 700 0.0166 raw 2"
  "both:60 10 7 39 240 - 600 0.0166 both"                     # the two-pane view with the whole house
  "newyear:40 10 7 359 1000 - 1020 0.0166 raw:packs/newyear.bin:packs/pack0.bin"   # New Year's Eve with the pack
  "dormant:300 10 7 39 1000 - 600 0.0166 raw:packs/newyear.bin:packs/pack0.bin"    # the pack outside its dates
)
NEW="$OUT/fingerprints.txt"; : > "$NEW"; fail=0
for sz in 160 240; do
  echo -n "selftest $sz: "; s=$("$OUT/sim$sz" selftest | cut -d' ' -f2); echo "$s"; echo "selftest_$sz $s" >> "$NEW"
  echo "selftest2_$sz $("$OUT/sim$sz" selftest2 | cut -d' ' -f2)" >> "$NEW"                 # the elf clips added later (the side-on wave)
  echo "ui_$sz $("$OUT/sim$sz" ui | md5sum | cut -c1-16)" >> "$NEW"          # start-up animation and set-up screens
  for sc in "${SCENES[@]}"; do
    name=${sc%%:*}; rest=${sc#*:}; args=${rest%%:*}; packs=""; [ "$rest" != "$args" ] && packs=${rest#*:}
    h=$(PEEKER_PACKS=${packs:-packs/pack0.bin} "$OUT/sim$sz" $args 2>/dev/null | md5sum | cut -c1-16)
    echo "${name}_$sz $h" >> "$NEW"
  done
  # his look: red with a grey cat, navy with a white one (eyes stay green, props keep their colours); his name in the
  # start-up animation, a short one in big letters and a long one in small
  echo "lookred_$sz $(PEEKER_LOOK=2,1 "$OUT/sim$sz" 300 10 7 39 1000 e3f97c 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
  echo "looknavy_$sz $(PEEKER_LOOK=7,5 "$OUT/sim$sz" 400 10 11 12 60 0123456789abcdef 480 0.2 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
  echo "uiname_$sz $(PEEKER_NAME=Juniper "$OUT/sim$sz" ui | md5sum | cut -c1-16)" >> "$NEW"
  echo "uilong_$sz $(PEEKER_NAME=Bartholomewss "$OUT/sim$sz" ui | md5sum | cut -c1-16)" >> "$NEW"
  # hello and goodbye (include/greet.h): a friend's door comes near at 20 s and goes at 60 s; he waves at the glass both times
  echo "greet_$sz $(PEEKER_LOOK=2,1 PEEKER_GREET=20:3,60:4 "$OUT/sim$sz" 90 10 7 39 1000 e3f97c 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
  # visits, his side (show.h trip; PEEKER_VISIT in tools/sim.cpp): he waits at the round window, walks to the glass and
  # goes down out of view, the front door opens and shuts, the empty house, then he comes home the same way in
  echo "visitleave_$sz $(PEEKER_VISIT=leave@2,return@40 "$OUT/sim$sz" 62 10 7 39 1000 55 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
  # every phase on time (within a frame of docs/VISITS.md section 3) at the boards' frame rates, and the door never has
  # to cut the camera to the door spot (tests/visit_timeline.py)
  for fps in 21 30; do PEEKER_VISIT=leave@2,return@40 "$OUT/sim$sz" 62 $fps 7 39 1000 55 600 0.0166 raw 2>"$OUT/visit$sz.log" >/dev/null
    python3 tests/visit_timeline.py "$OUT/visit$sz.log" $fps "visittimes_${sz}_${fps}fps" >> "$NEW"; done
  # hosting (show.h host...): a red friend comes in with him, they wave, spend a while together, and he sees him off
  echo "visithost_$sz $(PEEKER_VISIT=host@2,stay=25 "$OUT/sim$sz" 100 10 7 39 1000 55 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
  for fps in 21 30; do PEEKER_VISIT=host@2,stay=25 "$OUT/sim$sz" 100 $fps 7 39 1000 55 600 0.0166 raw 2>"$OUT/host$sz.log" >/dev/null
    python3 tests/visit_timeline.py "$OUT/host$sz.log" $fps "hosttimes_${sz}_${fps}fps" >> "$NEW"; done
done
# visits on the small door: 2.5 minutes away (the camera's tour, the cat waiting by the door); starting away after a
# restart, then coming home; the visit called off while he runs to the round window (visitunpark), while he walks to
# the glass and while he steps down out of view (he turns back; the log must show the walk had begun); his record not
# written as he goes down
echo "visitaway_160 $(PEEKER_VISIT=leave@2 "$OUT/sim160" 170 10 7 39 1000 55 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
echo "awayboot_160 $(PEEKER_VISIT=boot,return@52 "$OUT/sim160" 75 10 7 39 1000 55 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
echo "visitunpark_160 $(PEEKER_VISIT=leave@2,go@6,abort@7.2 "$OUT/sim160" 16 30 7 39 1000 55 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
for at in 1.0 2.8; do
  echo "visitabort_${at}_160 $(PEEKER_VISIT=leave@2,go@6,abort@walk+$at "$OUT/sim160" 22 30 7 39 1000 55 600 0.0166 raw 2>"$OUT/abort.log" | md5sum | cut -c1-16) $(awk '/trip 2 elf [45]/ { w = 1 } /: off$/ { print w ? "turned_back" : "NOT_WALKING" }' "$OUT/abort.log") $(python3 tests/visit_timeline.py "$OUT/abort.log" 30 x end | cut -d' ' -f2-)" >> "$NEW"; done
# his own trip at awkward moments, each ending in his normal day with no camera cut by a door: called off in the first
# moment of his door (he comes straight back up) and later (back as soon as it shuts); seen off before his own door has
# shut (the next door a second after it at the earliest); home on short notice (0 and 0.5 s: the view cuts to the door
# spot first); the friend's door never ready (his minute at the window runs out)
for sc in "leave@2,abort@door+0.1" "leave@2,abort@door+2" "boot,return@40,lead=0" "boot,return@40,lead=0.5" "leave@2,nogo"; do
  PEEKER_VISIT=$sc "$OUT/sim160" 100 30 7 39 1000 55 600 0.0166 raw 2>"$OUT/edge.log" >/dev/null
  python3 tests/visit_timeline.py "$OUT/edge.log" 30 "tripedge_$(echo "$sc" | tr -c 'a-z0-9\n' '_')" end >> "$NEW"; done
PEEKER_VISIT=leave@2,return@door+2 "$OUT/sim160" 60 30 7 39 1000 55 600 0.0166 raw 2>"$OUT/edge.log" >/dev/null
python3 tests/visit_timeline.py "$OUT/edge.log" 30 "tripedge_return_door_2" >> "$NEW"
PEEKER_VISIT=leave@2,return@door+2,lead=0.5 "$OUT/sim160" 60 30 7 39 1000 55 600 0.0166 raw 2>"$OUT/edge.log" >/dev/null      # (this one reaches the one-second rule)
python3 tests/visit_timeline.py "$OUT/edge.log" 30 "tripedge_return_door_2_lead_0_5" >> "$NEW"
echo "visitnocommit_160 $(PEEKER_VISIT=leave@2,nocommit "$OUT/sim160" 16 30 7 39 1000 55 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
# hosting on the small door: his friend called home in a hurry (he goes alone, the host waves after him); the friend's
# door never went out (the host comes back up alone); the friend gone at once (a restart)
echo "visitrecall_160 $(PEEKER_VISIT=host@2,recall@40 "$OUT/sim160" 60 10 7 39 1000 55 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
echo "visitnever_160 $(PEEKER_VISIT=host@2,nocome "$OUT/sim160" 40 10 7 39 1000 55 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
echo "visitdrop_160 $(PEEKER_VISIT=host@2,drop@36 "$OUT/sim160" 50 10 7 39 1000 55 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
# orders at awkward moments (times after events: the see-off beat, the 0.4 s before the guest comes up, his walk in):
# a drop or a recall in the beat, a see-off before he is up, recalls while he comes in or before he is up; each must end
# back in normal life, a recall within 3.5 s (S4), a see-off with a release; a recall while the guest is still coming
# up, and a recall then a drop while the host is still walking in; and READY within 20 s of OK when asked during a
# meal (before he climbs the stool, on it cooking, and on the way to the table)
for sc in "stay=25,drop@seeoff+0.3" "seeoff@shut+0.2" "stay=25,recall@seeoff+0.3" "recall@up+2.0" "recall@shut+0.2" "recall@up+0.3" "recall@shut+1.6,drop@shut+2.1" "recall@up+10,drop@up+13.5"; do
  PEEKER_VISIT=host@2,$sc "$OUT/sim160" 80 30 7 39 1000 55 600 0.0166 raw 2>"$OUT/edge.log" >/dev/null
  python3 tests/visit_timeline.py "$OUT/edge.log" 30 "hostedge_$(echo "$sc" | tr -c 'a-z0-9\n' '_')" >> "$NEW"; done
# the visit called off before the guest is in, in each phase: at the window, the friend on his way but the host not yet
# walking, the host walking out (he turns back), his door open (he comes back up alone when it shuts), a restart on the
# friend's side at those moments (drop); no answer when his door has shut (he comes up alone after a second); the
# friend never sets off (the host's minute at the window runs out, the guest's memory is given back)
for sc in "habort@ready+1" "habort@out+1" "habort@hwalk+1" "habort@hdoor+1" "drop@ready+1" "drop@hwalk+1" "drop@hdoor+1" "noup" "noarrive"; do
  PEEKER_VISIT=host@2,$sc "$OUT/sim160" 100 30 7 39 1000 55 600 0.0166 raw 2>"$OUT/edge.log" >/dev/null
  python3 tests/visit_timeline.py "$OUT/edge.log" 30 "hostoff_$(echo "$sc" | tr -c 'a-z0-9\n' '_')" end >> "$NEW"; done
# what they do together (script.h JOINTS), one at a time: the picture, and that the visit still ends properly; building
# must put a toy under the tree
for j in dance ball tag build; do
  echo "joint_${j}_160 $(PEEKER_JOINT=$j PEEKER_VISIT=host@2,stay=30 "$OUT/sim160" 100 10 7 39 1000 55 600 0.0166 raw 2>"$OUT/joint.log" | md5sum | cut -c1-16)" >> "$NEW"
  PEEKER_JOINT=$j PEEKER_VISIT=host@2,stay=30 "$OUT/sim160" 100 21 7 39 1000 55 600 0.0166 raw 2>"$OUT/joint.log" >/dev/null
  python3 tests/visit_timeline.py "$OUT/joint.log" 21 "jointtimes_$j" >> "$NEW"
  [ $j = build ] && echo "joint_build_toy $(grep -q "toy 0 under the tree, place 0" "$OUT/joint.log" && echo placed || echo NOT_PLACED)" >> "$NEW"
done
for j in dance ball tag build; do
  echo "joint_${j}_240 $(PEEKER_JOINT=$j PEEKER_VISIT=host@2,stay=30 "$OUT/sim240" 100 10 7 39 1000 55 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
  # orders in the middle of it (10 s after the friend came up): called home, gone at once, seen off; each ends in normal life
  for sc in "recall@up+10" "drop@up+10" "seeoff@up+10"; do
    PEEKER_JOINT=$j PEEKER_VISIT=host@2,$sc "$OUT/sim160" 80 30 7 39 1000 55 600 0.0166 raw 2>"$OUT/edge.log" >/dev/null
    python3 tests/visit_timeline.py "$OUT/edge.log" 30 "jointedge_${j}_$(echo "$sc" | tr -c 'a-z0-9\n' '_')" >> "$NEW"; done
done
# building cut short: a half-built toy is put away, a painted one still goes to its place
toyline() { grep -o "toy [0-9] under the tree, place [0-9]" "$1" | awk '{ printf "%s%s@%s", (NR > 1 ? "-" : ""), $2, $7 } END { if (!NR) printf "none" }'; }
for at in 12 19.5; do PEEKER_JOINT=build PEEKER_VISIT=host@2,recall@up+$at "$OUT/sim160" 80 30 7 39 1000 55 600 0.0166 raw 2>"$OUT/cut.log" >/dev/null
  echo "joint_build_cut_$at $(toyline "$OUT/cut.log")" >> "$NEW"; done
# toys from earlier visits: with three by the tree the next one is the kind that is not there, in the oldest one's place;
# and the toys with hide and seek (drawn again over the furniture he hides behind)
PEEKER_TOYS=3 PEEKER_JOINT=build PEEKER_VISIT=host@2,stay=30 "$OUT/sim160" 100 21 7 39 1000 55 600 0.0166 raw 2>"$OUT/toys.log" >/dev/null
echo "joint_build_fourth $(toyline "$OUT/toys.log")" >> "$NEW"
# the picture with toys from before by the tree (the row stands in front of their feet at the close look), and the cat,
# asleep when they start, getting up to watch
echo "joint_build_fourth_160 $(PEEKER_TOYS=3 PEEKER_JOINT=build PEEKER_VISIT=host@20,stay=30 "$OUT/sim160" 115 10 7 39 1000 55 600 0.0166 raw 2>"$OUT/toys.log" | md5sum | cut -c1-16) $(awk '/the cat got up to watch/ { print ($(NF-1) > 0) ? "cat_watches" : "CAT_SLEEPS_ON" }' "$OUT/toys.log")" >> "$NEW"
# asked to host in the first second of counting for hide and seek (he stands 21 pixels off the floor line there): the
# 12 s cut still comes, and he runs to the window from where he stands
echo "hostcut_160 $(PEEKER_VISIT=host@0.5,stay=10 "$OUT/sim160" 20 10 7 39 1000 d 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
echo "hidetoys_160 $(PEEKER_TOYS=3 "$OUT/sim160" 120 10 5 30 1000 cdcd 700 0.0166 raw 1 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
# a long visit where what they do is picked at random (never the same twice running); unpacking frames for the two of
# them stays under 26 a second at the boards' frame rates (each keeps his own unpacked frame)
for fps in 21 30; do PEEKER_VISIT=host@2,stay=75 "$OUT/sim240" 140 $fps 7 39 1000 55 600 0.0166 raw 2>"$OUT/mixed.log" >/dev/null
  python3 tests/visit_timeline.py "$OUT/mixed.log" $fps "jointmixed_240_${fps}fps" >> "$NEW"
  echo "visit_inflates_${fps}fps $(awk '/inflates/ { print ($(NF-2) <= 26.0) ? "ok" : "FAILS " $(NF-2) }' "$OUT/mixed.log")" >> "$NEW"; done
echo "jointmixed_order $(grep -o "together [0-9]*: [a-z]*" "$OUT/mixed.log" | awk '{print $3}' | tr '\n' ' ' | sed 's/ $//' | tr ' ' '-')" >> "$NEW"
for at in 0.5 3 9 27.5; do PEEKER_VISIT=host@$at,stay=10 "$OUT/sim160" 90 21 7 39 1000 3 600 0.0166 raw 2>"$OUT/meal.log" >/dev/null
  python3 tests/visit_timeline.py "$OUT/meal.log" 21 "hostmeal_$at" >> "$NEW"; done
# the toy car left by the door spot (he pushes it there first): it goes behind him as he grows
echo "visittoys_160 $(PEEKER_VISIT=leave@1,return@40 "$OUT/sim160" 70 10 7 39 1000 8 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
# asked to visit on the very frame hide and seek asks for the porthole: he must still get there, then park
PEEKER_VISIT=leave@24 "$OUT/sim160" 70 10 7 39 240 d555 600 0.0166 raw 2>"$OUT/seek.log" >/dev/null
echo "visitseek_160 $(awk '/wants to visit/ { late = ($2 + 0 > 24000) } /: parked/ { p = 1 } END { print !late ? "NOT_REFUSED_FIRST" : p ? "parks" : "NEVER_PARKS" }' "$OUT/seek.log")" >> "$NEW"
# a door updated over Wi-Fi keeps the house pack it had until the new one is sent: the 1.9.0 house must still run
# (without colour tags, so in his own colours whatever look is chosen)
OLD0="$OUT/pack0_v1.9.0.bin"
git show v1.9.0:packs/pack0.bin > "$OLD0" 2>/dev/null || { git fetch -q $DEPTH origin refs/tags/v1.9.0:refs/tags/v1.9.0 && git show v1.9.0:packs/pack0.bin > "$OLD0"; }
for sz in 160 240; do
  r=$(PEEKER_LOOK=2,1 PEEKER_PACKS="$OLD0" "$OUT/sim$sz" 300 10 7 39 1000 e3f97c 600 0.0166 raw 2>&1 >/dev/null | grep -c . || true)
  d=$(PEEKER_PACKS="$OLD0" "$OUT/sim$sz" 300 10 7 39 1000 e3f97c 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)
  echo "oldhouse_$sz $([ "$r" = 0 ] && echo runs || echo FAILS) $([ "$d" = "$(grep "^acts_$sz " "$NEW" | cut -d' ' -f2)" ] && echo same || echo differs)" >> "$NEW"
done
for how in op clip noend thing sync build toygo; do                    # damaged packs must be left out, and packs with steps that are for visits only
  python3 tests/breakpack.py packs/newyear.bin "$OUT/bad_$how.bin" $how
  r=$(PEEKER_PACKS="$OUT/bad_$how.bin:packs/pack0.bin" "$OUT/sim160" 1 10 7 359 1000 - 1020 0.0166 raw 2>&1 >/dev/null | grep -c "pack left out" || true)
  echo "damaged_$how $([ "$r" = 1 ] && echo refused || echo ACCEPTED)" >> "$NEW"
done
python3 tests/breakpack.py packs/newyear.bin "$OUT/bad_crc.bin" crc
r=$(PEEKER_PACKS="$OUT/bad_crc.bin:packs/pack0.bin" "$OUT/sim160" 1 10 2>&1 >/dev/null | grep -c "pack is damaged" || true)
echo "damaged_crc $([ "$r" = 1 ] && echo refused || echo ACCEPTED)" >> "$NEW"
# the door swing (visits, include/sweep.h): which screen column sees what, every 5 degrees, against the separate Python
# geometry in tools/doorview.py; and the swing itself (opens at 3 s, rests open, closes; no elf drawn)
(for sz in 160 240; do "$OUT/sim$sz" doorgeom; done) > "$OUT/doorgeom.txt"
python3 tools/doorview.py check "$OUT/doorgeom.txt" >> "$NEW"
for sz in 160 240; do echo "door_$sz $(PEEKER_DOOR=3 "$OUT/sim$sz" 11 30 3 39 1000 - 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"; done
# a door that gets the new house pack before its new firmware (the tag pre-visits is the firmware before visits):
# the pack must run there and look exactly as the pack it replaces
PREV="$OUT/prevfw"; rm -rf "$PREV"; mkdir -p "$PREV"
git rev-parse -q --verify "pre-visits^{commit}" > /dev/null 2>&1 || git fetch -q $DEPTH origin refs/tags/pre-visits:refs/tags/pre-visits 2>/dev/null || true
if git archive pre-visits include tools/sim.cpp lib packs/pack0.bin 2>/dev/null | tar -x -C "$PREV" 2>/dev/null; then
  for sz in 160 240; do
    x=; [ $sz = 240 ] && x=-DELF_XL
    g++ -O2 $FP $x -I"$PREV/include" -I"$PREV/lib/qrcodegen" "$PREV/tools/sim.cpp" "$OUT/pkqr.o" -lz -o "$PREV/sim$sz"
    r=$(PEEKER_PACKS=packs/pack0.bin "$PREV/sim$sz" 300 10 7 39 1000 e3f97c 600 0.0166 raw 2>&1 >/dev/null | grep -c . || true)
    a=$(PEEKER_PACKS=packs/pack0.bin "$PREV/sim$sz" 300 10 7 39 1000 e3f97c 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)
    b=$(PEEKER_PACKS="$PREV/packs/pack0.bin" "$PREV/sim$sz" 300 10 7 39 1000 e3f97c 600 0.0166 raw 2>/dev/null | md5sum | cut -c1-16)
    echo "prevfw_$sz $([ "$r" = 0 ] && echo runs || echo FAILS) $([ "$a" = "$b" ] && echo same || echo differs)" >> "$NEW"
  done
  # and the other way round: this firmware with that older house (no side-on wave): hosting still works (they wave facing us)
  PEEKER_PACKS="$PREV/packs/pack0.bin" PEEKER_VISIT=host@2,stay=25 "$OUT/sim160" 80 30 7 39 1000 55 600 0.0166 raw 2>"$OUT/hostold.log" >/dev/null
  python3 tests/visit_timeline.py "$OUT/hostold.log" 30 "hostoldhouse_160" >> "$NEW"
  echo "selftest2_oldhouse $(PEEKER_PACKS="$PREV/packs/pack0.bin" "$OUT/sim160" selftest2 | cut -d' ' -f2)" >> "$NEW"
  # asked to build toys in that house (no mallet, no toys): they do something else
  PEEKER_PACKS="$PREV/packs/pack0.bin" PEEKER_JOINT=build PEEKER_VISIT=host@2,stay=25 "$OUT/sim160" 80 30 7 39 1000 55 600 0.0166 raw 2>"$OUT/hostold.log" >/dev/null
  echo "hostoldhouse_build $(python3 tests/visit_timeline.py "$OUT/hostold.log" 30 x | cut -d' ' -f2-) $(grep -c "together [0-9]*: build" "$OUT/hostold.log" || true)_builds" >> "$NEW"
  # an older door hears a hello that carries a visit section: it must read it exactly as this firmware does (it skips the tail)
  g++ -O2 $FP -std=c++17 -I"$PREV/include" tests/hello_read.cpp -o "$OUT/hello_old"; g++ -O2 $FP -std=c++17 -Iinclude tests/hello_read.cpp -o "$OUT/hello_new"
  echo "hello_visit_oldfw $([ "$("$OUT/hello_old" tests/radio/hello_visit.hex)" = "$("$OUT/hello_new" tests/radio/hello_visit.hex)" ] && "$OUT/hello_new" tests/radio/hello_visit.hex | grep -q "read 0 name Juniper pairs 1 row 0" && echo same || echo DIFFERS)" >> "$NEW"
else echo "prevfw MISSING: the tag pre-visits is not in this clone and could not be fetched from origin" >> "$NEW"; fi
# every one of his activities, asked to host at every 0.2 s through it: READY within 20 s (tests/host_ready.cpp)
g++ -O2 $FP -Iinclude tests/host_ready.cpp -lz -o "$OUT/host_ready"
"$OUT/host_ready" quiet >> "$NEW"
# orders in any order at any moment, with the rules that must hold on every frame (tests/visit_fuzz.cpp)
for sz in 160 240; do x=; [ $sz = 240 ] && x=-DELF_XL
  g++ -O2 $FP $x -Iinclude -Ilib/qrcodegen tests/visit_fuzz.cpp -lz -o "$OUT/visit_fuzz$sz" && "$OUT/visit_fuzz$sz" check 2>/dev/null >> "$NEW"; done
# the radio link (include/radio.h): virtual doors near and far, strangers, reboots, damaged frames (tests/radio_test.cpp)
g++ -O2 $FP -std=c++17 -Iinclude tests/radio_test.cpp -o "$OUT/radiotest"
"$OUT/radiotest" checks >> "$NEW"
echo "radio_log $("$OUT/radiotest" log | md5sum | cut -c1-16)" >> "$NEW"
if g++ -O1 -g $FP -std=c++17 -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude tests/radio_test.cpp -o "$OUT/radiotest_san" 2>/dev/null \
   && "$OUT/radiotest_san" fuzz 200000 > /dev/null 2>&1; then echo "radio_fuzz ok" >> "$NEW"; else echo "radio_fuzz FAILS" >> "$NEW"; fi
# visits between doors (include/visit.h): real houses and visit engines for two or three doors over the virtual air, with
# a ledger checked on every frame (an elf never on two doors, never out of sight too long, everyone home at the end);
# what the engines did in three fixed scenarios; and random half hours under the address sanitizer (tests/visit_test.cpp)
g++ -O2 $FP -std=c++17 -Iinclude -Ilib/qrcodegen tests/visit_test.cpp -lz -o "$OUT/visittest"
"$OUT/visittest" checks >> "$NEW"
echo "visit_log $("$OUT/visittest" log | md5sum | cut -c1-16)" >> "$NEW"
# the two houses side by side as pictures, each in its own colours: Pip visits Juniper, they build a toy, he goes home
echo "visitpair_160 $("$OUT/visittest" pair 170 60 3 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
g++ -O2 $FP -std=c++17 -DELF_XL -Iinclude -Ilib/qrcodegen tests/visit_test.cpp -lz -o "$OUT/visittest240"
echo "visitpair_240 $("$OUT/visittest240" pair 170 60 3 2>/dev/null | md5sum | cut -c1-16)" >> "$NEW"
if g++ -O1 -g $FP -std=c++17 -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude -Ilib/qrcodegen tests/visit_test.cpp -lz -o "$OUT/visittest_san" 2>/dev/null \
   && "$OUT/visittest_san" storm 30 500 > /dev/null 2>&1; then echo "visit_storm_san ok" >> "$NEW"; else echo "visit_storm_san FAILS" >> "$NEW"; fi
if [ "$1" = --update ]; then cp "$NEW" tests/fingerprints.txt; echo "fingerprints written"; exit 0; fi
if diff -u tests/fingerprints.txt "$NEW"; then echo "all $(wc -l < "$NEW") checks match"; else echo "DIFFERENT: see above"; exit 1; fi
