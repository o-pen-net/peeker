// PC simulator for the elf's house: runs the same house.h / show.h as the board and writes raw RGB frames to stdout.
//   gcc -O2 -c lib/qrcodegen/pkqr.c -o pkqr.o && g++ -O2 -Iinclude -Ilib/qrcodegen tools/sim.cpp pkqr.o -lz -o elfsim
//   (needs g++ and zlib: apt install g++ zlib1g-dev ffmpeg)
//   ./elfsim 60 30 7 39 240 1b 600 | ffmpeg -f rawvideo -pix_fmt rgb24 -s 1280x640 -r 30 -i - -pix_fmt yuv420p out.mp4
// Arguments, in order (leave the tail off for defaults):
//   1 seconds   2 frames per second   3 random seed   4 days to Christmas   5 seconds between his visits to the door
//   6 order of activities as hex digits, "-" = let him choose (see ActId in house.h: 0 calendar 1 cocoa 2 TV 3 meal
//     4 tree 5 wave 6 window 7 ball 8 toys 9 sofa a run about b bed c hide d seek e read f draw)
//   7 minute of the day at the start (-1 = unknown)   8 minutes of his day per second of video (default 1/60 = real time)
//   9 view: "both" 1280x640 (default), "port" 640x640, "raw" 160x160 (the screen's own pixels; 240x240 built with -DELF_XL)
//  10 hiding place for hide and seek (0 chest, 1 armchair, 2 tree; default random)
// Give ffmpeg the -s size of the view you picked.   "./elfsim selftest" prints the frame hash ("selftest2": of the
// clips added after 2.0's first house), "./elfsim doorgeom" what each screen column sees as the front door opens
// (tests/doorgeom.txt), and PEEKER_DOOR=<seconds> with the raw view plays the door swing's renderer from that second.
// The art comes from packs/pack0.bin (run it from the repository's top folder), or from the files listed in
// PEEKER_PACKS, newest first and separated by ":", e.g. PEEKER_PACKS=my_pack.bin:packs/pack0.bin.
// His look: PEEKER_LOOK=outfit,cat (numbers, see include/look.h, e.g. 1,2 blue clothes and a black cat), PEEKER_NAME=Pip.
// "both": left, what the porthole shows, 4 x enlarged; right, the whole house with a ring where the porthole is looking.
// Visits, his side (show.h trip), as the visit engine would drive it: PEEKER_VISIT=leave@20,return@100 etc., seconds:
//   leave@S   at S he wants to visit: at his next script boundary he goes to the round window; 3 s after that the
//             friend's door is ready (go@S instead gives that moment)      abort@S   the visit is off (before the door)
//   return@S  the friend sees him off at S: his door opens 8.5 s later (as the radio would time it; lead=S: S s later)
//   boot      the door starts with him away (PEEKER_NOELF=1 is the same)   nocommit  his record "cannot be written"
//   nogo      the friend's door never gets ready (his minute at the window runs out)
// PEEKER_LIFE=512: his size at the glass (default 512 on the 160 screen, 342 on the 240: one art pixel per pixel).
// Hosting (show.h host...): host@S asks him at S to host a friend (his colours: PEEKER_GUEST=outfit, default 2 red);
//   the friend's OUT is heard 3.8 s after READY (READY comes as the host sets off for the window) and the host's door
//   opens 12.02 s after READY; seeoff@S or stay=S (seconds after the friend came up) sees him off; recall@S calls the
//   friend home in a hurry; drop@S takes him away at once; nocome: OUT was heard but the friend is not there when the
//   host's door has shut (the host comes up alone); noup: no answer when the host's door has shut; noarrive: the friend
//   never sets off after READY; habort@S: the visit is off (before the guest is in). The log says how many frames
//   were unpacked while he was in, and how often the outside picture was unpacked (once per door at most).
//   PEEKER_JOINT=dance|ball|tag|build: what they do together is always that (default: picked at random, by weight).
//   PEEKER_TOYS=N: N toys (1 to 14) were built before the start (the last three are by the tree). The log ends with how far apart the two were at most.
//   Times can be given after an event instead: shut+S (the host's door shut), up+S (the guest came up), seeoff+S (the
//   see-off began), ready+S, out+S (the friend set off: hostArrive), hwalk+S (the host's walk out began), hdoor+S (the
//   host's door began), walk+S (his own walk to the glass began), door+S (his own door out began); e.g. drop@seeoff+0.3.
#include "show.h"
#include "sweep.h"
#include "ui.h"
#include "look.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
static int OW = 1280, OH = 640;
static std::vector<unsigned char> o;
static inline void put(int x, int y, int r, int g, int b) { if (x < 0 || y < 0 || x >= OW || y >= OH) return; unsigned char *p = &o[(y * OW + x) * 3]; p[0] = r; p[1] = g; p[2] = b; }
static inline void put565(int x, int y, uint16_t c) { put(x, y, ((c >> 11) & 31) * 255 / 31, ((c >> 5) & 63) * 255 / 63, (c & 31) * 255 / 31); }
// reads the packs and finds all the art in them; stops with a message if any of it is missing
static void loadPacks() {
  static std::vector<std::vector<uint8_t>> files; static pk::View views[8]; int n = 0;
  const char *env = getenv("PEEKER_PACKS"); std::string list = env && *env ? env : "packs/pack0.bin";
  for (size_t a = 0; a <= list.size() && n < 8;) {
    size_t b = list.find(':', a); if (b == std::string::npos) b = list.size();
    std::string path = list.substr(a, b - a); a = b + 1; if (path.empty()) continue;
    FILE *f = fopen(path.c_str(), "rb"); if (!f) { fprintf(stderr, "can't open %s\n", path.c_str()); exit(1); }
    files.emplace_back(); std::vector<uint8_t> &d = files.back(); uint8_t chunk[65536]; size_t k;
    while ((k = fread(chunk, 1, sizeof chunk, f)) > 0) d.insert(d.end(), chunk, chunk + k);
    fclose(f);
    if (const char *e = pk::check(d.data(), (uint32_t)d.size(), views[n])) { fprintf(stderr, "%s: %s\n", path.c_str(), e); exit(1); }
    n++;
  }
  if (const char *e = bindAssets(views, n)) { fprintf(stderr, "art: %s\n", e); exit(1); }
  if (const char *e = house::loadExtras(views, n)) { fprintf(stderr, "packs: %s\n", e); exit(1); }
  if (house::skipped[0]) fprintf(stderr, "pack left out: %s\n", house::skipped);
  if (const char *l = getenv("PEEKER_LOOK")) {                  // PEEKER_LOOK=outfit,cat (numbers, see look.h): his colours
    house::look.outfit = (uint8_t)atoi(l); if (const char *c = strchr(l, ',')) house::look.cat = (uint8_t)atoi(c + 1); }
  if (const char *nm = getenv("PEEKER_NAME")) house::setName(nm);      // his name (the start-up animation shows it)
  house::applyLook();
  for (int i = 0; i < house::nXActs; i++) fprintf(stderr, "pack activity %d: %s\n", house::ACT_COUNT + i, house::XACTS[i].name);
}
int main(int argc, char **argv) {
  loadPacks();
  const int secs = argc > 1 ? atoi(argv[1]) : 30, fps = argc > 2 ? atoi(argv[2]) : 30; const uint32_t seed = argc > 3 ? (uint32_t)atoi(argv[3]) : 7;
  const int SP = house::S; static uint16_t buf[SP * SP]; static Show show; house::House &h = show.hs;
  show.gapS = argc > 5 ? (uint32_t)atoi(argv[5]) : 240; show.begin(seed, 0);
  static uint8_t order[64];
  if (argc > 6 && argv[6][0] != '-') { int n = 0; for (const char *c = argv[6]; *c && n < 64; c++) order[n++] = (uint8_t)(*c <= '9' ? *c - '0' : *c - 'a' + 10); h.queue = order; h.queueN = (uint8_t)n; }
  h.days = argc > 4 ? atoi(argv[4]) : house::daysToChristmas(2026, 11, 16);
  house::dateBeforeChristmas(h.days, h.month, h.mday);                // pack activities go by the date: days 7 = 18 December
  const double minute0 = argc > 7 ? atof(argv[7]) : -1, rate = argc > 8 ? atof(argv[8]) : 1.0 / 60; const bool port = argc > 9 && !strcmp(argv[9], "port");
  const bool raw = argc > 9 && !strcmp(argv[9], "raw");          // the screen's own 160 x 160 pixels, nothing added
  // PEEKER_GREET=12:3,40:4 : at 12 s a friend's door comes near (3: hello), at 40 s it goes (4: goodbye), as the radio would
  std::vector<std::pair<uint32_t, uint8_t>> greets;
  if (const char *g = getenv("PEEKER_GREET")) for (const char *c = g; *c;) { char *e; const long sec = strtol(c, &e, 10); if (*e != ':') break;
    greets.push_back({ (uint32_t)sec * 1000, (uint8_t)strtol(e + 1, &e, 10) }); c = *e ? e + 1 : e; }
  // visits: a stand-in for the visit engine (PEEKER_VISIT, see the top)
  struct VisitCmd { char what[12]; uint32_t at; char after[8]; uint32_t plus; }; std::vector<VisitCmd> vcmds; bool vBoot = false, vNoCommit = false, vNoCome = false, vNoGo = false, vNoUp = false, vNoArrive = false; uint32_t vGoAt = 0, vLead = 8500, vDoors = 0;
  uint32_t vArriveAt = 0, vArriveDoor = 0, vStay = 0, vSeeOffAt = 0, vInfl0 = 0, vInflFrames = 0, vInflN = 0; int vOutfit = 2, vApart = 0;
  if (const char *g = getenv("PEEKER_GUEST")) vOutfit = atoi(g);
  if (const char *n = getenv("PEEKER_TOYS")) for (int i = 0; i < atoi(n) && i < 14; i++) { h.extras.toys[i % 3] = (int8_t)(i % house::Extras::TOY_KINDS); h.extras.toyCount = (uint8_t)(i + 1); }   // toys built on earlier visits
  if (const char *j = getenv("PEEKER_JOINT")) for (int i = 0; i < house::JT_COUNT; i++) if (!strcmp(j, house::JOINT_NAMES[i])) h.jointForce = (int8_t)i;
  if (const char *v = getenv("PEEKER_VISIT")) for (const char *c = v; *c;) {
    const char *e = strchr(c, ','); const std::string tok(c, e ? (size_t)(e - c) : strlen(c)); c = e ? e + 1 : c + tok.size();
    const size_t at = tok.find('@');
    if (tok == "boot") vBoot = true; else if (tok == "nocommit") vNoCommit = true; else if (tok == "nocome") vNoCome = true;
    else if (tok == "nogo") vNoGo = true; else if (tok == "noup") vNoUp = true; else if (tok == "noarrive") vNoArrive = true;
    else if (tok.rfind("stay=", 0) == 0) vStay = (uint32_t)(atof(tok.c_str() + 5) * 1000);
    else if (tok.rfind("lead=", 0) == 0) vLead = (uint32_t)(atof(tok.c_str() + 5) * 1000);
    else if (at != std::string::npos) { VisitCmd k{}; snprintf(k.what, sizeof k.what, "%s", tok.substr(0, at).c_str());
      const std::string when = tok.substr(at + 1); const size_t plus = when.find('+');
      if (plus != std::string::npos && !isdigit((unsigned char)when[0])) { snprintf(k.after, sizeof k.after, "%s", when.substr(0, plus).c_str()); k.plus = (uint32_t)(atof(when.c_str() + plus + 1) * 1000); k.at = UINT32_MAX - 1; }
      else k.at = (uint32_t)(atof(when.c_str()) * 1000);
      vcmds.push_back(k); }
  }
  if (const char *l = getenv("PEEKER_LIFE")) house::visitLife = atoi(l);
  if (getenv("PEEKER_NOELF")) vBoot = true;
  if (vBoot) { show.tripBoot(0); fprintf(stderr, "visit: starts away\n"); }
  auto visitAt = [&](uint32_t now) {
    Show::Ev ev;
    const auto anchor = [&](const char *name, uint32_t t) { for (auto &k : vcmds) if (k.at == UINT32_MAX - 1 && !strcmp(k.after, name)) k.at = t + k.plus; };
    static bool seeoffSeen = false; if (!seeoffSeen && show.trip == Show::H_SEEOFF) { seeoffSeen = true; anchor("seeoff", now); }
    static int tripWas = 0; static bool hwalkWas = false;
    if ((int)show.trip != tripWas) { tripWas = (int)show.trip; anchor(show.trip == Show::T_OUT ? "walk" : show.trip == Show::T_DOOR_OUT ? "door" : show.trip == Show::H_DOOR ? "hdoor" : "-", now); }
    if (show.hostWalking != hwalkWas) { hwalkWas = show.hostWalking; if (hwalkWas) anchor("hwalk", now); }
    while (show.event(ev)) {
      anchor(ev.kind == Show::EV_SHUT ? "shut" : ev.kind == Show::EV_GUEST_UP ? "up" : ev.kind == Show::EV_READY ? "ready" : "-", ev.at);
      static const char *const EVN[] = { "?", "parked", "commit, door shut at", "home", "ready", "host door shut", "guest up", "released, door shut at" };
      fprintf(stderr, "visit: %u ms: %s %u\n", now, EVN[ev.kind < 8 ? ev.kind : 0], ev.at);
      if (ev.kind == Show::EV_READY && !vNoArrive) { using namespace house;                  // the friend's door: go, his walk out, commit, OUT; his door, the way over
        vArriveAt = ev.at + 500 + VISIT_COME_MS + VISIT_DOWN_MS + 100; vArriveDoor = ev.at + 500 + VISIT_COME_MS + VISIT_DOWN_MS + DOOR_SEQ_MS + TRAVEL_MS; }
      if (ev.kind == Show::EV_SHUT && !vNoUp) fprintf(stderr, "visit: %u ms: host up %s\n", now, show.hostUp(now, !vNoCome) ? (vNoCome ? "alone" : "with the guest") : "(refused)");
      if (ev.kind == Show::EV_GUEST_UP && vStay) vSeeOffAt = ev.at + vStay;
      if (ev.kind == Show::EV_PARKED && !vGoAt && !vNoGo) { bool given = false; for (auto &k : vcmds) given |= !strcmp(k.what, "go"); if (!given) vGoAt = now + 3000; }
      if (ev.kind == Show::EV_COMMIT && vNoCommit) { show.tripAbort(now); fprintf(stderr, "visit: %u ms: record not written, back in\n", now); }
    }
    if (vGoAt && now >= vGoAt) { vGoAt = 0; fprintf(stderr, "visit: %u ms: go%s\n", now, show.tripGo(now) ? "" : " (refused)"); }
    if (vArriveAt && now >= vArriveAt) { vArriveAt = 0; fprintf(stderr, "visit: %u ms: friend out, host door at %u%s\n", now, vArriveDoor, show.hostArrive(now, vArriveDoor) ? "" : " (refused)"); anchor("out", now); }
    if (vSeeOffAt && now >= vSeeOffAt) { vSeeOffAt = 0; fprintf(stderr, "visit: %u ms: see off%s\n", now, show.hostSeeOff(now) ? "" : " (refused)"); }
    for (auto &k : vcmds) if (k.at < UINT32_MAX - 1 && now >= k.at) {
      if (!strcmp(k.what, "leave")) { if (!show.tripPark(now)) continue; fprintf(stderr, "visit: %u ms: wants to visit\n", now); }
      else if (!strcmp(k.what, "go")) fprintf(stderr, "visit: %u ms: go%s\n", now, show.tripGo(now) ? "" : " (refused)");
      else if (!strcmp(k.what, "abort")) fprintf(stderr, "visit: %u ms: off%s\n", now, show.tripAbort(now) ? "" : " (refused: he is out)");
      else if (!strcmp(k.what, "return")) fprintf(stderr, "visit: %u ms: seen off, door at %u%s\n", now, now + vLead, show.tripHome(now, now + vLead) ? "" : " (refused)");
      else if (!strcmp(k.what, "host")) { if (!show.hostOk(now, (uint8_t)vOutfit)) continue; fprintf(stderr, "visit: %u ms: hosts a friend (outfit %d)\n", now, vOutfit); }
      else if (!strcmp(k.what, "seeoff")) fprintf(stderr, "visit: %u ms: see off%s\n", now, show.hostSeeOff(now) ? "" : " (refused)");
      else if (!strcmp(k.what, "recall")) fprintf(stderr, "visit: %u ms: called home%s\n", now, show.hostRecall(now) ? "" : " (refused)");
      else if (!strcmp(k.what, "habort")) { vArriveAt = 0; fprintf(stderr, "visit: %u ms: host abort%s\n", now, show.hostAbort(now) ? "" : " (refused)"); }
      else if (!strcmp(k.what, "drop")) { vArriveAt = 0; vSeeOffAt = 0; show.hostDrop(now); fprintf(stderr, "visit: %u ms: dropped\n", now); }
      k.at = UINT32_MAX;
    }
  };
  // after each step: what changed, at the time it changed
  auto visitLog = [&](uint32_t now) {
    if (vcmds.empty() && !vBoot) return;
    static int was = -1; static uint16_t cuts = 0;
    const int gst = h.guest.on ? (int)h.guest.e.st : 15, st = ((int)show.trip * 256 + (int)h.elf.st * 16 + (int)show.view) * 16 + gst;
    if (st != was) {
      fprintf(stderr, "visit: %u ms: trip %d elf %d view %d", now, (int)show.trip, (int)h.elf.st, (int)show.view);
      if (h.guest.on) fprintf(stderr, " guest %d", gst);
      fprintf(stderr, "\n"); was = st;
    }
    static bool atWin = false, doorWas = false, memKept = false;
    if (!memKept && !show.hosting() && (h.guest.U.buf || h.guest.src || house::guestSrc || house::guestShade)) { memKept = true; fprintf(stderr, "visit: %u ms: guest memory kept outside hosting\n", now); }
    if (show.trip != Show::T_PARK) atWin = false; else if (!atWin && h.atWindow()) { atWin = true; fprintf(stderr, "visit: %u ms: at the window\n", now); }
    if ((show.view == Show::DOOR) != doorWas) { doorWas = !doorWas; if (doorWas) vDoors++; }
    if (h.guest.on) { if (!vInflFrames++) vInfl0 = house::nInflate; vInflN = house::nInflate - vInfl0; }      // frames unpacked while he is in
    if (h.hosting && h.guest.e.st == house::Elf::SCRIPT && h.elf.st == house::Elf::SCRIPT) { const int d = abs((h.elf.x - h.guest.e.x) >> 8); if (d > vApart) vApart = d; }
    static int8_t twas[3] = { -1, -1, -1 };
    for (int i = 0; i < 3; i++) if (h.extras.toys[i] != twas[i]) { twas[i] = h.extras.toys[i]; fprintf(stderr, "visit: %u ms: toy %d under the tree, place %d\n", now, twas[i], i); }
    static int8_t jwas = -2; static uint8_t nwas = 0;
    if (h.guest.on && h.jointN && (h.lastJoint != jwas || h.jointN != nwas)) { jwas = h.lastJoint; nwas = h.jointN;
      fprintf(stderr, "visit: %u ms: together %d: %s\n", now, h.jointN, h.jointN == 1 ? "arrive" : (h.jointN & 1) ? "talk" : h.lastJoint >= 0 ? house::JOINT_NAMES[h.lastJoint] : "?"); }
    if (show.doorCuts != cuts) { cuts = show.doorCuts; fprintf(stderr, "visit: %u ms: door cut (the camera was not at the door spot)\n", now); }
  };
  auto greetAt = [&](uint32_t now) {
    static uint8_t want = 0; static uint32_t until = 0;
    for (auto &g : greets) if (g.first && now >= g.first) { want = g.second; until = now + 60000; fprintf(stderr, "greet %u at %u ms\n", g.second, now); g.first = 0; }
    if (want && (int32_t)(now - until) > 0) want = 0;
    if (want && show.greet(want, now)) want = 0;
    static int was = -1; const int v = show.view == Show::FACE ? show.face : -1;
    if (!greets.empty() && v != was) { fprintf(stderr, "%u ms: %s %d\n", now, v < 0 ? "house" : "face", v); was = v; }
  };
  // door: the door swing's renderer by itself (sweep.h), raw frames; PEEKER_DOOR=<seconds> must be given. The house
  // runs args[1]... as usual until then; then the swing with a simple timing of its own (opens over 1.8 s, open 3 s,
  // closes over 1.6 s), the view held where it was and no elf drawn. This is not a visit's door: that one is
  // Show::doorDeg (latch, thud, the view on the door spot), covered by the visitleave and visithost tests.
  if (raw && getenv("PEEKER_DOOR")) {
    const double d0 = atof(getenv("PEEKER_DOOR")); static unsigned char px[SP * SP * 3];
    if (d0 <= 0) { fprintf(stderr, "PEEKER_DOOR: give the second the swing starts at (above 0), e.g. PEEKER_DOOR=3\n"); return 1; }
    auto ease = [](double t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return (1 - (double)sweep::cosP((float)(3.14159265 * t))) / 2; };     // (not the library's cos: its last bit differs between versions)
    for (int f = 0; f < secs * fps; f++) { const uint32_t now = (uint32_t)((int64_t)f * 1000 / fps); const double s = now / 1000.0 - d0;
      if (minute0 >= 0) { const double m = minute0 + now / 1000.0 * rate; h.minute = (int)m % 1440; h.dayNo = (int)m / 1440; }
      show.step(now); h.elf.y = 4000 * 256;                     // he has gone out of view under the window
      static decltype(h.cam) held; if (s < 0) held = h.cam; else h.cam = held;   // the view stays where he left it
      if (s < 0) show.render(buf, now);
      else { const double deg = s < 1.8 ? 110 * ease(s / 1.8) : s < 4.8 ? 110 : s < 6.4 ? 110 * ease(1 - (s - 4.8) / 1.6) : 0;
             if (deg > 0) sweep::render(buf, h, (float)deg, now); else show.render(buf, now); }
      for (int i = 0; i < SP * SP; i++) { const uint16_t c = buf[i]; px[i * 3] = ((c >> 11) & 31) * 255 / 31; px[i * 3 + 1] = ((c >> 5) & 63) * 255 / 63; px[i * 3 + 2] = (c & 31) * 255 / 31; }
      fwrite(px, 1, sizeof px, stdout); }
    return 0;
  }
  if (raw) {
    if (argc > 10) h.hideAt = atoi(argv[10]);
    static unsigned char px[SP * SP * 3];
    for (int f = 0; f < secs * fps; f++) { const uint32_t now = (uint32_t)((int64_t)f * 1000 / fps);
      if (minute0 >= 0) { const double m = minute0 + now / 1000.0 * rate; h.minute = (int)m % 1440; h.dayNo = (int)m / 1440; }
      greetAt(now); visitAt(now); show.step(now); visitLog(now);
      show.render(buf, now);
      for (int i = 0; i < SP * SP; i++) { const uint16_t c = buf[i]; px[i * 3] = ((c >> 11) & 31) * 255 / 31; px[i * 3 + 1] = ((c >> 5) & 63) * 255 / 63; px[i * 3 + 2] = (c & 31) * 255 / 31; }
      fwrite(px, 1, sizeof px, stdout); }
    if (vInflFrames) fprintf(stderr, "visit: inflates %u in %u frames with the guest in: %.2f per frame, %.1f per second\n", vInflN, vInflFrames, (double)vInflN / vInflFrames, (double)vInflN * fps / vInflFrames);
    if (vInflFrames) fprintf(stderr, "visit: apart at most %d px\n", vApart);
    if (vDoors) fprintf(stderr, "visit: %u ms: outside picture unpacked %u times in %u doors\n", (uint32_t)((int64_t)secs * 1000), house::nOutside, vDoors);
    if (vInflFrames) fprintf(stderr, "visit: %u ms: kicks at a ball behind him %u, the cat got up to watch %u times\n", (uint32_t)((int64_t)secs * 1000), h.kicksBehind, h.catWoken);
    return 0;
  }
  if (port) { OW = 640; OH = 640; }
  if (argc > 10) h.hideAt = atoi(argv[10]);
  if (argc > 1 && !strcmp(argv[1], "doorgeom")) {              // the door swing's column classes every 5 degrees (tests/doorgeom.txt)
    char line[400]; for (int d = 0; d <= doorgeom::REST_DEG; d += 5) { sweep::classes(d, line, sizeof line); printf("%d %s\n", SP, line); }
    return 0;
  }
  if (argc > 1 && !strcmp(argv[1], "selftest")) { printf("selftest %08x\n", house::selfTest()); return 0; }
  if (argc > 1 && !strcmp(argv[1], "selftest2")) { printf("selftest2 %08x\n", house::selfTest2()); return 0; }      // the clips added later
  if (argc > 1 && !strcmp(argv[1], "ui")) {                     // the door's own screens, as raw frames of the screen size:
    static uint16_t b[SP * SP]; static unsigned char px[SP * SP * 3];       // start-up animation, set-up QR, "all set" QR
    const auto out = [&]() { for (int i = 0; i < SP * SP; i++) { const uint16_t c = b[i]; px[i * 3] = ((c >> 11) & 31) * 255 / 31; px[i * 3 + 1] = ((c >> 5) & 63) * 255 / 63; px[i * 3 + 2] = (c & 31) * 255 / 31; } fwrite(px, 1, sizeof px, stdout); };
    for (uint32_t t = 0; ui::splash(b, t, "v1.9.0", house::look.name); t += 33) out();
    ui::setupScreen(b, SP >= 240 ? "PeekerXL" : "Peeker", "k7m3xq9a"); for (int i = 0; i < 60; i++) out();
    ui::setupScreen(b, SP >= 240 ? "PeekerXL" : "Peeker", "k7m3xq9a", 1); for (int i = 0; i < 60; i++) out();
    ui::doneScreen(b, "http://192.168.1.50/"); for (int i = 0; i < 60; i++) out();
    return 0;
  }
  o.resize(OW * OH * 3);
  static uint8_t line[ROOM_W];
  for (int f = 0; f < secs * fps; f++) {
    const uint32_t now = (uint32_t)((int64_t)f * 1000 / fps);
    if (minute0 >= 0) { const double m = minute0 + now / 1000.0 * rate; h.minute = (int)m % 1440; h.dayNo = (int)m / 1440; }
    greetAt(now); visitAt(now); show.step(now); visitLog(now); show.render(buf, now);
    for (auto &v : o) v = 18;
    for (int y = 0; y < 640; y++) for (int x = 0; x < 640; x++) {                       // porthole, with a red ring like the printed door
      const int dx = 2 * x - 639, dy = 2 * y - 639, d2 = dx * dx + dy * dy;
      if (d2 <= 600 * 600) { const int px = (x - 20) * SP / 600, py = (y - 20) * SP / 600; put565(x, y, buf[house::clampi(py, 0, SP - 1) * SP + house::clampi(px, 0, SP - 1)]); }
      else if (d2 <= 636 * 636) put(x, y, 170, 30, 26);
    }
    if (!port) {
      house::Cam c = h.cam; house::clampCam(c);
      const int ox = 644, oy = 250;                                                      // whole house at 2/5 size
      for (int y = 0; y < ROOM_H * 2 / 5; y++) { house::roomSpan(y * 5 / 2, 0, ROOM_W, line); for (int x = 0; x < ROOM_W * 2 / 5; x++) put565(ox + x, oy + y, house::pal[line[x * 5 / 2]]); }
      const int ex = ox + (h.elf.x >> 8) * 2 / 5, ey = oy + (h.elf.y >> 8) * 2 / 5;
      if (show.view == Show::HOUSE) for (int y = -44; y < 0; y++) for (int x = -8; x < 8; x++) if ((x * x) / 64.0 + ((y + 22) * (y + 22)) / 484.0 <= 1) put(ex + x, ey + y, 60, 220, 90);
      const int rad = 80 * 65536 / c.zoom * 2 / 5 / 256, ccx = ox + (c.x >> 8) * 2 / 5, ccy = oy + (c.y >> 8) * 2 / 5;
      for (int a = 0; a < 2000; a++) { const double t = a * 6.2831853 / 2000; for (int w = 0; w < 2; w++) put(ccx + (int)((rad + w) * __builtin_cos(t)), ccy + (int)((rad + w) * __builtin_sin(t)), 255, 255, 255); }
      if (h.minute >= 0) { char tx[16]; snprintf(tx, sizeof tx, "%02d%02d", h.minute / 60, h.minute % 60);          // the time as four small digits
        for (int k = 0; k < 4; k++) for (int y = 0; y < 7; y++) for (int x = 0; x < 5; x++) if (house::DIGIT[tx[k] - '0'][y] & (16 >> x)) for (int q = 0; q < 9; q++) put(ox + k * 22 + (k > 1 ? 10 : 0) + x * 3 + q % 3, oy - 40 + y * 3 + q / 3, 240, 240, 240); }
    }
    fwrite(o.data(), 1, o.size(), stdout);
  }
  return 0;
}
