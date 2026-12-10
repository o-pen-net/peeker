// Peeker firmware. The porthole shows the elf's house (include/house.h); now and then he comes to the door and
// looks out: his face pressed to the glass (include/show.h). Plus everything needed to work on it from a distance:
//  - First start, or when the saved Wi-Fi does not answer: the door opens its own hotspot "Peeker".
//    Join it with a phone and a page asks for the home Wi-Fi name, password and time zone. Nothing secret is
//    compiled into this file or the firmware image.
//  - Once on Wi-Fi: fetches the time, shows its address on the screen for a few seconds, and serves a small page
//    (http://peeker.local/). New firmware can be sent to /update over the network; that needs a token that only
//    the person who built the firmware holds (secrets/ota_token; the image carries just its SHA-256).
//  - Serial over USB (115200) still works: peek | stay | away | act n | rot n | gap s | fps | bars |
//    wifi <name> <password> | forget | info | visit [id | end]
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <time.h>
#include <initializer_list>
#include "mbedtls/sha256.h"
#include <esp_system.h>
#include <esp_partition.h>
#include <esp_ota_ops.h>
#ifdef ELF_XL
#include "lcd_xl.h"                       // Waveshare ESP32-S3-Touch-LCD-1.28 (GC9A01, 240 x 240)
#include "touch_xl.h"                     // and its touch controller
#else
#include "lcd_c3.h"                       // the small door's round screen, or the bare 1.47 inch board: found at start
#endif
#include "text.h"
#include "ui.h"                           // start-up animation and set-up screens (QR codes)
static const char *bufWhere = "internal";       // where the frame buffer lives (reported by /info)
#include "show.h"
#ifdef PEEKER_BENCH
#include "../tests/bench/sweep_float.h"
#endif
#include "look.h"                        // his name and colours
#include "radio_esp.h"                   // the radio link to other elf doors (README, "Friends nearby")
#include "greet.h"                       // ... and hello and goodbye at the porthole
#include "visitglue.h"                   // ... and visits between doors (visit.h, docs/VISITS.md)

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif
#ifndef OTA_HASH
#define OTA_HASH ""                     // SHA-256 (hex) of the update token; empty = updates over the network are off
#endif
#ifdef ELF_XL
static const char AP_NAME[] = "PeekerXL";        // its own names, so it can share a network with the small door
#define HOST "peeker-xl"
#else
static const char *AP_NAME = "Peeker";            // "Peeker147" and "peeker-147" on the bare 1.47 inch board (setup())
static const char *HOST = "peeker";
#endif
static const char DEFAULT_TZ[] = "GMT0BST,M3.5.0/1,M10.5.0";      // UK time until setup saves the zone picked on the page

static uint16_t *g_buf;
static Show show;
static Preferences prefs;
static WebServer web(80);
static DNSServer dns;
static uint8_t rot = 0;                 // the board sits upright in the door (USB socket down); "rot n" if the picture is turned
static uint32_t frames = 0, fpsT0 = 0; static float fps = 0, renderMs = 0, pushMs = 0;
static uint8_t fpsHist[60]; static uint32_t fpsHistN = 0, fpsHistT = 0;
const uint32_t FRAME_MS = 33;             // at most 30 pictures a second (see loop())
static float rowsAvg = 0;                 // how many screen rows are sent per picture, on average       // frames per second, one a minute (the page's graph)
static bool setupMode = false, updating = false; static String ssid, pass, tz;
static String setupPw; static int setupPage = 0; static uint32_t setupPageT = 0;     // the set-up screen (the small door turns its pages)
static uint32_t bannerUntil = 0, setupT0 = 0, webHits = 0;
static float chipC = 0;                 // the chip's own temperature sensor, read every 5 s (the chip is warmer than the case)
static const char *resetWhy = "?"; static uint32_t boots = 0;   // why the chip last started, and how many times it has, for /info
static const char *resetName(esp_reset_reason_t r) {
  switch (r) { case ESP_RST_POWERON: return "power on"; case ESP_RST_EXT: return "reset pin"; case ESP_RST_SW: return "restart";
    case ESP_RST_PANIC: return "crash"; case ESP_RST_INT_WDT: return "watchdog (interrupt)"; case ESP_RST_TASK_WDT: return "watchdog (task)";
    case ESP_RST_WDT: return "watchdog"; case ESP_RST_BROWNOUT: return "brownout (power dipped)"; case ESP_RST_USB: return "usb";
    case ESP_RST_DEEPSLEEP: return "deep sleep"; case ESP_RST_SDIO: return "sdio"; default: return "unknown"; } }

static bool fullNext = true;              // the next frame goes to the screen whole (something else was shown)
static bool touchOk = false;              // the XL's touch controller answered at start
static void screen(std::initializer_list<const char *> ls, uint16_t bg = 0x0000, uint16_t fg = 0xFFFF) {
  text::lines(g_buf, ls.begin(), (int)ls.size(), bg, fg); lcd::push(g_buf); fullNext = true;
}
// Only the rows that changed since the last frame are sent: each row gets a quick fingerprint, rows whose fingerprint
// moved are sent in a few strips (gaps of a few rows are sent too: one strip is cheaper than two). Once a second the
// whole screen goes, whatever happens. Returns how many rows were sent.
static int pushChanged(const uint16_t *buf, uint32_t now) {
  const int S = house::S; static uint32_t prev[house::S]; static uint32_t fullT = 0;
  const bool all = fullNext || now - fullT >= 1000; if (all) { fullNext = false; fullT = now; }
  int sent = 0, y0 = -1, last = -100;
  for (int y = 0; y <= S; y++) {
    bool changed = false;
    if (y < S) { const uint32_t *w = (const uint32_t *)(buf + y * S); uint32_t h = 2166136261u;
      for (int i = 0; i < S / 2; i++) h = (h ^ w[i]) * 16777619u;
      changed = all || h != prev[y]; prev[y] = h; }
    if (changed) { if (y0 < 0) y0 = y; last = y; }
    else if (y0 >= 0 && (y == S || y - last > 4)) { lcd::pushRows(buf, y0, last + 1); sent += last + 1 - y0; y0 = -1; }
  }
  if (y0 >= 0) { lcd::pushRows(buf, y0, last + 1); sent += last + 1 - y0; }
  return sent;
}
static void tally(uint32_t t0, uint32_t t1, uint32_t t2, uint32_t now) {       // drawing time, sending time, pictures per second
  renderMs = renderMs * 0.9f + (t1 - t0) / 1000.0f * 0.1f; pushMs = pushMs * 0.9f + (t2 - t1) / 1000.0f * 0.1f;
  frames++; if (now - fpsT0 >= 2000) { fps = frames * 1000.0f / (now - fpsT0); frames = 0; fpsT0 = now; }
  if (now - fpsHistT >= 60000) { fpsHistT = now; fpsHist[fpsHistN % 60] = (uint8_t)(fps > 255 ? 255 : fps + 0.5f); fpsHistN++; }    // one sample a minute, the last hour
}

// ---------------------------------------------------------------- update token
static bool tokenOk(const String &tok) {
  if (strlen(OTA_HASH) != 64 || tok.length() < 8) return false;
  uint8_t h[32]; mbedtls_sha256((const unsigned char *)tok.c_str(), tok.length(), h, 0);
  char hex[65]; for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", h[i]); hex[64] = 0;
  uint8_t diff = 0; for (int i = 0; i < 64; i++) diff |= (uint8_t)(hex[i] ^ OTA_HASH[i]);       // no early exit
  return diff == 0;
}

// ---------------------------------------------------------------- web pages
static String esc(const String &s) { String o; for (char c : s) { if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '&') o += "&amp;"; else if (c == '\'') o += "&#39;"; else if (c == '"') o += "&quot;"; else o += c; } return o; }
#include "webpage.h"                     // the door's web page and the setup page's look

// ---------------------------------------------------------------- his look (name, clothes, cat)
static String hexOf(const uint8_t *c) { char b[8]; snprintf(b, sizeof b, "#%02x%02x%02x", c[0], c[1], c[2]); return b; }
static String jsonStr(const char *s) { String o = "\""; for (; *s; s++) { if (*s == '"' || *s == '\\') o += '\\'; o += *s; } return o + "\""; }
// his look and the choices, for his page and the set-up page: {"name":..,"outfit":n,"cat":n,"outfits":[[name,"#rrggbb"],..],"cats":[..]}
static String lookJson() {
  String j = "{\"name\":" + jsonStr(house::look.name) + ",\"outfit\":" + String(house::look.outfit) + ",\"cat\":" + String(house::look.cat) + ",\"outfits\":[";
  for (int i = 0; i < house::N_OUTFITS; i++) j += String(i ? "," : "") + "[\"" + house::OUTFIT_NAMES[i] + "\",\"" + hexOf(i ? house::OUTFITS[i] : house::OUTFIT_ART) + "\"]";
  j += "],\"cats\":[";
  for (int i = 0; i < house::N_CATS; i++) j += String(i ? "," : "") + "[\"" + house::CAT_NAMES[i] + "\",\"" + hexOf(i ? house::CATS[i] : house::CAT_ART) + "\"]";
  return j + "]}";
}
static void loadLook() {
  house::look.outfit = prefs.getUChar("outfit", 0); house::look.cat = prefs.getUChar("cat", 0);
  if (house::look.outfit >= house::N_OUTFITS) house::look.outfit = 0;
  if (house::look.cat >= house::N_CATS) house::look.cat = 0;
  house::setName(prefs.getString("name", "").c_str());
}
// takes name, outfit and cat from the request (each optional) and keeps them; true if any was there
static bool takeLook() {
  bool any = false;
  if (web.hasArg("outfit")) { const long v = web.arg("outfit").toInt(); if (v >= 0 && v < house::N_OUTFITS) { house::look.outfit = (uint8_t)v; prefs.putUChar("outfit", house::look.outfit); any = true; } }
  if (web.hasArg("cat")) { const long v = web.arg("cat").toInt(); if (v >= 0 && v < house::N_CATS) { house::look.cat = (uint8_t)v; prefs.putUChar("cat", house::look.cat); any = true; } }
  if (web.hasArg("name")) { house::setName(web.arg("name").c_str()); prefs.putString("name", house::look.name); any = true; }
  return any;
}
// /look: the look as JSON; with name=, outfit= or cat= it changes first, and he changes on the screen at once
static void pageLook() {
  if (takeLook()) { house::applyLook(); fullNext = true; }
  web.send(200, "application/json", lookJson());
}

static void visitBye(uint8_t reason);      // (visits, further down: a guest is let go before the radio says goodbye)
static String netsJson = "[]";            // the networks heard when the hotspot started (the set-up page lists them)
static void pageSetup() { web.send_P(200, "text/html", PAGE_SETUP); }
static String scanJson() {                // the networks it can hear now, strongest first, each name once
  air::pause(true);                       // the scan hops channels: no hellos meanwhile
  const int n = WiFi.scanNetworks(); String j = "["; int k = 0; String seen = "\n";
  for (int pass = 0; pass < n && k < 15; pass++) {
    int best = -1; for (int i = 0; i < n; i++) { const String id = WiFi.SSID(i); if (!id.length() || seen.indexOf("\n" + id + "\n") >= 0) continue; if (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best)) best = i; }
    if (best < 0) break; const String id = WiFi.SSID(best); seen += id + "\n";
    String e; for (char c : id) { if (c == '"' || c == '\\') e += '\\'; if (c >= 32) e += c; }
    j += String(k++ ? "," : "") + "{\"n\":\"" + e + "\",\"r\":" + WiFi.RSSI(best) + ",\"s\":" + (WiFi.encryptionType(best) == WIFI_AUTH_OPEN ? 0 : 1) + "}";
  }
  WiFi.scanDelete(); air::pause(false); return j + "]";
}
static bool plain(const String &v, unsigned max) { if (v.length() > max) return false; for (char c : v) if (c < 32 || c == 127) return false; return true; }
static void pageSave() {
  const String id = web.arg("ssid"), pw = web.arg("pass"), z = web.arg("tz");
  if (!id.length() || !plain(id, 32) || !plain(pw, 64) || !plain(z, 64)) { web.send(400, "text/plain", "Check the network name and password"); return; }
  prefs.putString("ssid", id); prefs.putString("pass", pw); if (z.length()) prefs.putString("tz", z); prefs.putBool("fresh", true);
  takeLook();                                                    // his name and colours, if the set-up page sent them
  web.send_P(200, "text/html", PAGE_SAVED);
  visitBye(radio::BYE_WIFI); screen({ "Joining", id.c_str() }); delay(1200); ESP.restart();
}
static void pageStatus() { webHits++; web.send_P(200, "text/html", PAGE_STATUS); }      // filled in by its script from /info and /acts
// everything he can do, the house's and the packs', for the page's buttons (JSON list of names; index = activity number)
static void pageActs() {
  String j = "["; for (int i = 0; i < house::actCount(); i++) { if (i) j += ","; j += "\""; for (const char *c = house::actName(i); *c; c++) { if (*c == '"' || *c == '\\') j += '\\'; j += *c; } j += "\""; }
  web.send(200, "application/json", j + "]");
}
static uint32_t appKB = 0, slotKB = 0;    // firmware size and its slot, for the page (measured once at start)
static void back() { web.sendHeader("Location", "/"); web.send(303); }
static String touchJson() {
#ifdef ELF_XL
  char b[80]; snprintf(b, sizeof b, ",\"touch\":\"%s\",\"touch_chip\":\"%02x\",\"taps\":%u", touchOk ? "ok" : "not found", touch::chipId, (unsigned)touch::taps); return b;
#else
  return ",\"touch\":\"none\"";
#endif
}
static String fpsHistJson() {           // oldest first
  String j; const uint32_t n = fpsHistN < 60 ? fpsHistN : 60;
  for (uint32_t i = 0; i < n; i++) { if (i) j += ','; j += fpsHist[(fpsHistN - n + i) % 60]; }
  return j;
}
// ---------------------------------------------------------------- friends: the radio link to other elf doors
// (radio.h, radio_esp.h). On by default, off on his page (pref "friends"). Never in set-up.
static radio::Radio *rad;                      // the engine, once started
static greet::Greeter greeter;                 // hello when a door comes near, goodbye when it goes
static uint8_t greetWant = 0; static uint32_t greetUntil = 0;     // a greeting waiting for him (not while asleep, in bed or hiding)
// ---------------------------------------------------------------- visits (docs/VISITS.md; visit.h decides, show.h walks)
// His elf can walk out of his door and come up in a friend's house nearby, and friends come over. On by default,
// off on his page (pref "visits"); needs friends on, and a house that has the picture of the yard. While he is away
// this door keeps a record in flash ("vrec"): a restart finds him away and brings him home properly.
struct DoorPort : visit::ShowPort {
  using visit::ShowPort::ShowPort;
  uint8_t nextVid() override { uint8_t v = prefs.getUChar("vid", 0); v = v >= 255 ? 1 : (uint8_t)(v + 1); prefs.putUChar("vid", v); return v; }
  bool saveRecord(const visit::Record &r) override {
    uint8_t b[10] = { r.ver, 0, 0, 0, 0, 0, 0, r.vid, r.who, r.stay }; memcpy(b + 1, r.host, 6);
    return prefs.putBytes("vrec", b, sizeof b) == sizeof b;
  }
  void clearRecord() override { prefs.remove("vrec"); }
  // room for a guest: one frame of the largest picture (about 12 KB) and 1 KB of colours. On the small door that comes
  // from the heap (about 52 KB free in a normal day): it is given when 45 KB are free with one block of 26 KB, which
  // leaves about 32 KB while he is in. The XL has PSRAM for it
  bool memOk() override {
#ifdef BOARD_HAS_PSRAM
    return ESP.getFreePsram() >= 64 * 1024 && ESP.getFreeHeap() >= 14 * 1024;
#else
    return ESP.getMaxAllocHeap() >= 26 * 1024 && ESP.getFreeHeap() >= 45 * 1024;
#endif
  }
  // while he is in: memory running out (then he is called home). A web page being fetched takes 10 to 20 KB for a
  // moment, so only two seconds below the line count
  bool memLow() override {
#ifdef BOARD_HAS_PSRAM
    const uint32_t line = 8 * 1024;
#else
    const uint32_t line = 12 * 1024;
#endif
    const uint32_t now = millis();
    if (ESP.getFreeHeap() >= line) { lowSince = 0; return false; }
    if (!lowSince) lowSince = now | 1;
    return now - lowSince >= 2000;
  }
  uint32_t lowSince = 0;
};
static visit::Engine visitEng; static DoorPort visitPort(show);
static bool offPending = false;                // friends switched off during a visit: once he is home (or the guest has gone)
static radio::Radio *lone;                     // he is away and the radio is off (set-up mode, or it would not start): see visitTick
static bool tripOn() { return show.trip != Show::T_NONE; }      // on a trip, away, or hosting: no peeks, no chosen activities
static bool visitsWanted() { return prefs.getBool("visits", true) && OUTSIDE_PIC.z != nullptr; }
static bool readRecord(visit::Record &r) {
  uint8_t b[10]; if (prefs.getBytesLength("vrec") != sizeof b || prefs.getBytes("vrec", b, sizeof b) != sizeof b || b[0] != 1) return false;
  r.ver = b[0]; memcpy(r.host, b + 1, 6); r.vid = b[7]; r.who = b[8]; r.stay = b[9]; return true;
}
// before the radio goes quiet (a restart, an update, set-up again, friends off): a guest in this house is gone at once,
// and only then the goodbye (he must never be on two doors). His own elf away stays away: the record brings him home
static void visitBye(uint8_t reason) { visitEng.hardRelease(millis(), visitPort); air::bye(reason); }
static const char *visitWord() {
  switch (visitEng.st) { case visit::Engine::IDLE: return "idle"; case visit::Engine::G_PARK: case visit::Engine::G_ASK: case visit::Engine::G_WAIT: return "asking";
    case visit::Engine::G_WALK: return "leaving"; case visit::Engine::G_AWAY: case visit::Engine::G_RECALL: return "away"; case visit::Engine::G_RETURN: return "coming_home";
    case visit::Engine::H_OKED: case visit::Engine::H_READY: case visit::Engine::H_ARRIVE: return "expecting"; case visit::Engine::H_HOST: return "guest"; default: return "seeing_off"; }
}
// the toys built on visits stay by the tree across restarts (4 bytes: the three places and how many were built)
static uint8_t toysSaved[4] = { 255, 255, 255, 0 };
static void toysLoad() {
  uint8_t b[4]; if (prefs.getBytesLength("toys") != 4 || prefs.getBytes("toys", b, 4) != 4) return;
  house::Extras &x = show.hs.extras; if (b[3] >= 3 * house::Extras::TOY_KINDS) return;
  for (int i = 0; i < 3; i++) x.toys[i] = b[i] < house::Extras::TOY_KINDS ? (int8_t)b[i] : -1;
  x.toyCount = b[3]; memcpy(toysSaved, b, 4);
}
static void toysSave() {
  const house::Extras &x = show.hs.extras; const uint8_t b[4] = { (uint8_t)x.toys[0], (uint8_t)x.toys[1], (uint8_t)x.toys[2], x.toyCount };
  if (memcmp(b, toysSaved, 4)) { memcpy(toysSaved, b, 4); prefs.putBytes("toys", b, 4); }
}
static void friendsBegin() {
  visit::Record rec;
  if (!prefs.getBool("friends", true) && !readRecord(rec)) return;       // (off, but he is away at a friend's: the radio runs until he is home)
  rad = air::begin(prefs.getUChar("nwin", 20), millis()); if (!rad) return;
  rad->tune.in = prefs.getChar("nin", rad->tune.in); rad->tune.out = prefs.getChar("nout", rad->tune.out); rad->me.trim = prefs.getChar("trim", 0);
}
static void friendsSwitch(bool on) {
  prefs.putBool("friends", on); air::retries = 0;
  if (on) { offPending = false; if (!air::on) friendsBegin(); visitEng.on = visitsWanted(); }
  else if (!visitEng.idle() || visitEng.mineOn || tripOn()) { offPending = true; visitEng.on = false; }     // a visit first ends as it should
  else { visitBye(radio::BYE_OFF); air::end(); }
}
static const char *const FR_EV[] = { "?", "arrived", "near", "far", "on Wi-Fi only", "gone", "said goodbye", "group", "a door with newer firmware nearby" };
static void friendsTick(uint32_t now) {        // every loop pass; the work inside is spread out by time
  if (rad) {                                   // who he is, as the others see him (the look can change at any time)
    radio::Me &m = rad->me; memset(m.name, 0, sizeof m.name); memcpy(m.name, house::look.name, strnlen(house::look.name, radio::NAME));
    m.outfit = house::look.outfit; m.cat = house::look.cat; m.size = house::S;
    if (visitsWanted()) m.caps |= radio::C_VISIT; else m.caps &= ~radio::C_VISIT;
  }
  air::tick(now, prefs.getBool("friends", true) || visitEng.away());
  if (!rad && air::on) rad = &air::B->r;       // started by a retry
  // visits: the house's events to the engine, the engine's orders to the house, my section into the next hello
  if (rad && air::on) {
    if (lone) { free(lone); lone = nullptr; }
    if (visit::pump(visitEng, *rad, show, visitPort, millis())) air::rebuild();
  } else if (visitEng.away()) {                // he is away and there is no radio: the engine runs against silence, and brings him home
    if (!lone) { lone = (radio::Radio *)calloc(1, sizeof(radio::Radio)); if (lone) { new (lone) radio::Radio(); const uint8_t id[6] = { 2, 0, 0, 0, 0, 1 }; lone->begin(id, 1, 1, now); } }
    if (lone) visit::pump(visitEng, *lone, show, visitPort, millis());
  } else if (lone) { free(lone); lone = nullptr; }
  if (offPending && visitEng.idle() && !visitEng.mineOn && !tripOn()) { offPending = false; if (!prefs.getBool("friends", true)) { visitBye(radio::BYE_OFF); air::end(); } }
  static uint32_t toysT = 0; if (now - toysT > 5000) { toysT = now; toysSave(); }
  if (const uint8_t g = greeter.due(now)) { greetWant = g; greetUntil = now + greet::WAIT_MS; Serial.printf("greeting: %s\n", g == greet::HELLO ? "hello" : "goodbye"); }
  if (greetWant && (int32_t)(now - greetUntil) > 0) greetWant = 0;                 // too late for it now
  if (greetWant && show.greet(greetWant, now)) { greetWant = 0; fullNext = true; }
  radio::Event e;
  while (rad && rad->popEvent(e)) {
    const int i = rad->find(e.id);
    if (e.kind == radio::E_NEAR) greeter.nearNow(e.id, rad->grpRank, memcmp(rad->me.id, e.id, 6) < 0, now);
    else if (e.kind == radio::E_FAR || e.kind == radio::E_GONE || e.kind == radio::E_BYE) greeter.farNow(e.id, now);
    if (e.kind == radio::E_BYE) visitEng.radioBye(e.id);
    if (e.kind == radio::E_GROUP) Serial.printf("friends: group of %u\n", rad->grpN);
    else Serial.printf("friend %s (%02x%02x%02x) %s\n", i >= 0 && rad->p[i].name[0] ? rad->p[i].name : "an elf", e.id[3], e.id[4], e.id[5], e.kind < 9 ? FR_EV[e.kind] : "?");
  }
}
[[maybe_unused]] static void friendsTouched(uint32_t now) { if (rad && air::on) rad->quiet(now); }     // a hand on the glass changes the signal
static String friendsInfo() {                  // for /info
  char b[220]; const uint8_t *a = air::apBssid; int nNear = 0, nAll = 0;
  if (rad && air::on) for (const radio::Peer &q : rad->p) { if (q.shown >= radio::S_FAR && q.shown != radio::S_GONE) nAll++; if (q.shown == radio::S_NEAR) nNear++; }
  snprintf(b, sizeof b, ",\"friends\":\"%s\",\"fr_n\":%d,\"fr_near\":%d,\"ch\":%u,\"ap\":\"%02x:%02x:%02x:%02x:%02x:%02x\",\"tick\":\"%s\",\"near_flips\":%lu,\"heap_big\":%u,\"psram_free\":%u",
           air::stateWord(), nAll, nNear, (unsigned)WiFi.channel(), a[0], a[1], a[2], a[3], a[4], a[5], air::timerMode ? "timer" : "wake", rad ? (unsigned long)rad->st.flips : 0UL,
           (unsigned)ESP.getMaxAllocHeap(), (unsigned)ESP.getFreePsram());
  String o = b; const uint32_t now = millis();
  // visits: the switch, what is going on and with whom, the last reason an ask or a visit ended early (visit.h Why), counts
  snprintf(b, sizeof b, ",\"visits\":%d,\"visit\":\"%s\",\"visit_st\":%d,\"visit_with\":", visitsWanted() ? 1 : 0, visitWord(), (int)visitEng.st);
  o += b; o += jsonStr(visitEng.idle() && !visitEng.mineOn ? "" : visitEng.otherName);
  snprintf(b, sizeof b, ",\"visit_why\":%u,\"v_asked\":%u,\"v_went\":%u,\"v_hosted\":%u,\"v_failed\":%u,\"v_refused\":%u,\"v_next_s\":%ld,\"trip\":%d,\"toys\":%u,\"fr_off_pending\":%d",
           visitEng.lastWhy, visitEng.nAsked, visitEng.nWent, visitEng.nHosted, visitEng.nFailed, visitEng.nRefused, visitEng.askAt ? (long)((int32_t)(visitEng.askAt - now) / 1000) : -1L, (int)show.trip,
           show.hs.extras.toyCount, offPending ? 1 : 0);
  return o + b;
}
static bool hexId(const String &h, uint8_t id[6]) {
  if (h.length() != 12) return false;
  for (int i = 0; i < 6; i++) { char p[3] = { h[2 * i], h[2 * i + 1], 0 }, *e; id[i] = (uint8_t)strtoul(p, &e, 16); if (e != p + 2) return false; }
  return true;
}
// /visit?on=0|1 the switch (saved); ?to=<id> send him to that door now (it must be right next to his); ?end=1 see the guest off
static void pageVisit() {
  if (web.hasArg("on")) { const bool on = web.arg("on") != "0"; prefs.putBool("visits", on); visitEng.on = on && visitsWanted(); }
  uint8_t id[6]; if (web.hasArg("to") && hexId(web.arg("to"), id)) visitEng.forceAsk(id, millis());
  if (web.hasArg("end")) visitEng.endNow();
  web.send(200, "application/json", String("{\"visits\":") + (visitsWanted() ? 1 : 0) + ",\"visit\":\"" + visitWord() + "\"}");
}
static void pageFriends() {                    // /friends (?on=0|1 switches; ?raw=1&since=N for calibrating): sent in pieces
  if (web.hasArg("on")) friendsSwitch(web.arg("on") != "0");
  web.setContentLength(CONTENT_LENGTH_UNKNOWN); web.send(200, "application/json", "");
  air::friendsJson(millis(), [](const char *t) { web.sendContent(t); }, web.arg("raw") == "1", (uint32_t)web.arg("since").toInt());
  web.sendContent("");
}
static String hhmm(int m) { char b[6]; snprintf(b, sizeof b, "%02d:%02d", (m / 60) % 24, m % 60); return b; }
static int nPacks = 0; static String packNames;          // the packs the door found at start (/info)
// ---------------------------------------------------------------- writing a pack that came over Wi-Fi (see /pack)
static struct { bool ok = false, done = false, house = false; const esp_partition_t *p = nullptr; uint32_t at = 0, n = 0, erased = 0; const char *why = ""; } packUp;
static const esp_partition_t *packsPart() { return esp_partition_find_first(ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t)0x40, "packs"); }
// A new house (slot 0) can't be written over the old one as it arrives: a cut-off upload would leave the door without
// its art. It goes first into the firmware slot that isn't running (the one the next update would use; nothing
// starts from it unless an update says so), is checked there, and only then copied over the old house. While it is
// copied, prefs "house" holds its size: if the power goes, the next start finishes the copy from the same place.
// The packs after the house stay where they are if the new house takes the same number of 4 kB blocks.
static const char *copyHouse(uint32_t n) {
  const esp_partition_t *src = esp_ota_get_next_update_partition(nullptr), *dst = packsPart();
  if (!src || !dst) return "no room to keep it";
  if (n > src->size || n > dst->size) return "too big for the house's place";
  const void *mem; esp_partition_mmap_handle_t mh; pk::View v;              // the waiting copy must be whole
  if (esp_partition_mmap(src, 0, n, ESP_PARTITION_MMAP_DATA, &mem, &mh) != ESP_OK) return "can't read it back";
  const char *e = pk::check((const uint8_t *)mem, n, v); esp_partition_munmap(mh); if (e) return e;
  pk::Head old; const bool had = esp_partition_read(dst, 0, &old, sizeof old) == ESP_OK && !memcmp(old.magic, "PEEK", 4);
  const uint32_t oldEnd = had ? (old.size + 4095) & ~4095u : 0, end = (n + 4095) & ~4095u;
  uint8_t *buf = (uint8_t *)malloc(4096); if (!buf) return "out of memory";
  prefs.putUInt("house", n); screen({ "NEW HOUSE", "don't unplug" }, 0x0010);
  for (uint32_t at = 0; at < n; at += 4096) {
    const uint32_t len = n - at < 4096 ? n - at : 4096;
    if (esp_partition_read(src, at, buf, len) != ESP_OK || esp_partition_erase_range(dst, at, 4096) != ESP_OK || esp_partition_write(dst, at, buf, len) != ESP_OK) { free(buf); return "flash write failed"; }
    delay(1);
  }
  free(buf);
  if (oldEnd != end && end + 4096 <= dst->size) esp_partition_erase_range(dst, end, 4096);     // the packs after it moved: no longer found
  prefs.remove("house"); return nullptr;
}
static void packStart(bool allowed, int slot) {
  packUp = {}; packUp.why = "wrong password"; if (!allowed) return;
  packUp.why = "slot must be 0 (the house) or more"; if (slot < 0) return;
  if (slot == 0) {                                               // the house: into the spare firmware slot first (see copyHouse)
    packUp.why = "no room to keep it"; packUp.p = esp_ota_get_next_update_partition(nullptr); if (!packUp.p) return;
    packUp.house = packUp.ok = true; screen({ "NEW HOUSE" }, 0x0010); return;
  }
  packUp.why = "no packs partition"; packUp.p = packsPart(); if (!packUp.p) return;
  uint32_t at = 0;                                               // where slot N starts: after the packs before it
  for (int i = 0; i < slot; i++) {
    pk::Head h; if (esp_partition_read(packUp.p, at, &h, sizeof h) != ESP_OK || memcmp(h.magic, "PEEK", 4) || at + h.size > packUp.p->size) { packUp.why = "the slots before it are empty"; return; }
    at = (at + h.size + 4095) & ~4095u;
  }
  packUp.at = packUp.erased = at; packUp.ok = true; screen({ "NEW PACK" }, 0x0010);
}
static void packWrite(const uint8_t *b, size_t n) {
  if (!packUp.ok) return;
  const uint32_t to = packUp.at + packUp.n + n;
  if (to > packUp.p->size) { packUp.ok = false; packUp.why = "too big for the room left"; return; }
  while (packUp.erased < to) { if (esp_partition_erase_range(packUp.p, packUp.erased, 4096) != ESP_OK) { packUp.ok = false; packUp.why = "flash erase failed"; return; } packUp.erased += 4096; }
  if (esp_partition_write(packUp.p, packUp.at + packUp.n, b, n) != ESP_OK) { packUp.ok = false; packUp.why = "flash write failed"; return; }
  packUp.n += n;
}
static void packEnd() {
  if (!packUp.ok) return;
  if (packUp.house) { if (const char *e = copyHouse(packUp.n)) { packUp.ok = false; packUp.why = e; } else packUp.done = true; return; }
  // the sector after it is cleared, so packs that were further along are no longer found
  const uint32_t end = (packUp.at + packUp.n + 4095) & ~4095u;
  if (end + 4096 <= packUp.p->size && packUp.erased <= end) esp_partition_erase_range(packUp.p, end, 4096);
  const void *mem; esp_partition_mmap_handle_t mh;              // check it as the door will read it
  if (esp_partition_mmap(packUp.p, packUp.at, packUp.n, ESP_PARTITION_MMAP_DATA, &mem, &mh) != ESP_OK) { packUp.ok = false; packUp.why = "can't read it back"; return; }
  pk::View v; const char *e = pk::check((const uint8_t *)mem, packUp.n, v); esp_partition_munmap(mh);
  if (e) { esp_partition_erase_range(packUp.p, packUp.at, 4096); packUp.ok = false; packUp.why = e; return; }      // a bad pack is wiped again
  packUp.done = true;
}

static void startWeb() {
  web.on("/save", HTTP_POST, pageSave);
  web.on("/look", pageLook);
  if (setupMode) { web.on("/", pageSetup); web.on("/nets", []() { web.send(200, "application/json", netsJson); }); web.onNotFound(pageSetup); web.begin(); return; }
  web.on("/", pageStatus); web.on("/setup", pageSetup); web.on("/acts", pageActs);
  web.on("/nets", []() { web.send(200, "application/json", scanJson()); });          // "Change Wi-Fi" lists them too
  web.on("/again", HTTP_POST, []() {                             // forget the Wi-Fi and start set-up again (the QR code)
    if (web.arg("sure") != "yes") { web.send(400, "text/plain", "not confirmed"); return; }
    prefs.remove("ssid"); prefs.remove("pass"); web.send(200, "text/plain", "starting set-up again");
    visitBye(radio::BYE_WIFI); screen({ "Set-up", "again" }); delay(1000); ESP.restart(); });
  web.on("/bedtime", []() {          // /bedtime?bed=20:30&wake=07:00, saved
    auto mins = [](const String &v, int def) { const int c = v.indexOf(':'); if (c < 1) return def; const int h = v.substring(0, c).toInt(), m = v.substring(c + 1).toInt();
                                                return (h >= 0 && h < 24 && m >= 0 && m < 60) ? h * 60 + m : def; };
    show.hs.bedMin = mins(web.arg("bed"), show.hs.bedMin); show.hs.wakeMin = mins(web.arg("wake"), show.hs.wakeMin);
    prefs.putUShort("bed", (uint16_t)show.hs.bedMin); prefs.putUShort("wake", (uint16_t)show.hs.wakeMin); back(); });
  web.on("/selftest", []() {         // unpack every animation frame with the chip's own decompressor; must match the PC's hash
    const uint32_t t0 = millis(), h = house::selfTest(), h2 = house::selfTest2();      // (hash2: the clips added later, 811c9dc5 without them)
    web.send(200, "application/json", String("{\"hash\":\"") + String(h, HEX) + "\",\"hash2\":\"" + String(h2, HEX) + "\",\"ms\":" + String(millis() - t0) + "}"); });
  web.on("/friends", pageFriends);
  web.on("/visit", pageVisit);
  web.on("/do", []() { if (!tripOn()) show.hs.forceAct = (int)web.arg("act").toInt(); back(); });      // (not while he is out, on his way, or has a guest)
  web.on("/peek", []() { if (!tripOn()) { show.stay = false; show.peek(); } back(); });
  web.on("/shot", []() {                        // the picture on the screen right now, as it is in memory (RGB565, S x S): for checking from a computer
    if (!tokenOk(web.arg("token")) && !tokenOk(web.header("X-Token"))) { web.send(403, "text/plain", "token"); return; }
    const size_t n = (size_t)house::S * house::S * 2; web.setContentLength(n); web.send(200, "application/octet-stream", "");
    for (size_t at = 0; at < n; at += 1024) { web.sendContent((const char *)g_buf + at, n - at < 1024 ? n - at : 1024); delay(3); }      // (slowly: the Wi-Fi's buffers come from the same memory as a guest's frames)
  });
  web.on("/turn", []() { rot = (rot + 1) & 3; prefs.putUChar("rot", rot); lcd::rotation(rot); fullNext = true; back(); });
  web.on("/info", []() {
    webHits++;
    web.send(200, "application/json", String("{\"version\":\"" FW_VERSION "\",\"fps\":") + String(fps, 1) + ",\"render_ms\":" + String(renderMs, 1) + ",\"push_ms\":" + String(pushMs, 1) +
             ",\"temp_c\":" + String(chipC, 1) + ",\"wifi_ps\":" + String(prefs.getBool("ps", true) ? 1 : 0) + ",\"heap\":" + String(ESP.getFreeHeap()) + ",\"min_heap\":" + String(ESP.getMinFreeHeap()) + ",\"view\":" + String((int)show.view) + ",\"days\":" + String(show.hs.days) + ",\"minute\":" + String(show.hs.minute) + ",\"act\":" + String((int)show.hs.act) + ",\"rot\":" + String(rot) + ",\"rssi\":" + String(WiFi.RSSI()) +
             ",\"time\":" + String((uint32_t)time(nullptr)) + ",\"uptime_s\":" + String(millis() / 1000) + ",\"reset\":\"" + resetWhy + "\",\"boots\":" + String(boots) + ",\"buf\":\"" + bufWhere + "\",\"psram\":" + String(ESP.getPsramSize()) + ",\"packs\":\"" + packNames + "\",\"left_out\":\"" + String(house::skipped) + "\",\"asleep\":" + String(show.hs.asleep ? 1 : 0) +
             ",\"bed\":\"" + hhmm(show.hs.bedMin) + "\",\"wake\":\"" + hhmm(show.hs.wakeMin) + "\",\"chip\":\"" + ESP.getChipModel() + "\",\"app_kb\":" + String(appKB) + ",\"slot_kb\":" + String(slotKB) + ",\"fps_hist\":[" + fpsHistJson() + "],\"rows_pct\":" + String(100.0f * rowsAvg / house::S, 0) + touchJson() +
             ",\"name\":" + jsonStr(house::look.name) + ",\"outfit\":" + String(house::look.outfit) + ",\"cat\":" + String(house::look.cat) + friendsInfo() + "}"); });
  web.on("/cmd", []() {                         // tuning from a computer: /cmd?token=...&rot=1 | gap=20 | stay=1 | bars=1
    if (!tokenOk(web.arg("token"))) { web.send(403, "text/plain", "token"); return; }
    if (web.hasArg("rot")) { rot = (uint8_t)(web.arg("rot").toInt() & 3); prefs.putUChar("rot", rot); lcd::rotation(rot); fullNext = true; }
    if (web.hasArg("gap")) { show.gapS = (uint32_t)max(10L, web.arg("gap").toInt()); prefs.putUInt("gap", show.gapS); show.nextDoor = millis() + show.gapS * 1000; }
    if (web.hasArg("stay") && !tripOn()) { show.stay = web.arg("stay") == "1"; if (show.stay) show.peek(); }
    if (web.hasArg("ps")) { const bool on = web.arg("ps") != "0"; prefs.putBool("ps", on); WiFi.setSleep(on); }      // Wi-Fi power saving on or off, saved
    if (web.hasArg("act") && !tripOn()) show.hs.forceAct = (int)web.arg("act").toInt();          // make him do activity n next (see ActId in house.h)
    if (web.hasArg("visit")) { uint8_t id[6]; if (web.arg("visit") == "end") visitEng.endNow(); else if (hexId(web.arg("visit"), id)) visitEng.forceAsk(id, millis()); }   // send him to that door (12 hex digits), or see the guest off
    if (web.hasArg("toys")) { const long v = web.arg("toys").toInt(); house::Extras &x = show.hs.extras;        // toys by the tree as after n builds (0: none), for trying
      for (int i = 0; i < 3; i++) x.toys[i] = -1; x.toyCount = 0; for (long i = 0; i < v && i < 14; i++) { x.toys[i % 3] = (int8_t)(i % house::Extras::TOY_KINDS); x.toyCount = (uint8_t)(i + 1); } }
    if (web.hasArg("greet") && !tripOn()) { greetWant = web.arg("greet") == "bye" ? greet::BYE : greet::HELLO; greetUntil = millis() + greet::WAIT_MS; }   // try the hello (or goodbye)
    if (web.hasArg("nwin")) { const long w = web.arg("nwin").toInt(); if ((w >= 0 && w <= 50) || w == 255) { prefs.putUChar("nwin", (uint8_t)w); air::setWindow((uint8_t)w); } }   // radio: ms listened per 100 (255 = always)
    if (web.hasArg("burst")) air::forceBurst = web.arg("burst") == "1" ? 1 : web.arg("burst") == "0" ? 0 : -1;   // radio: hellos as bursts (1), never (0), auto
    if (web.hasArg("nin")) { const long v = web.arg("nin").toInt(); if (v >= -90 && v <= -10) { prefs.putChar("nin", (int8_t)v); if (rad) rad->tune.in = (int8_t)v; } }    // radio: near from this path gain (dB)
    if (web.hasArg("nout")) { const long v = web.arg("nout").toInt(); if (v >= -90 && v <= -10) { prefs.putChar("nout", (int8_t)v); if (rad) rad->tune.out = (int8_t)v; } }  // ... and far again at or below this
    if (web.hasArg("trim")) { const long v = web.arg("trim").toInt(); if (v >= -10 && v <= 10) { prefs.putChar("trim", (int8_t)v); if (rad) rad->me.trim = (int8_t)v; } }    // radio: this door's signal trim (dB)
#ifdef PEEKER_BENCH
    if (web.hasArg("bench")) {                  // the door swing's cost per frame (us): the house alone, then the swing
      // in whole numbers and in floats per pixel, each over the opening (0..110 degrees) and held open (no room drawn)
      const uint32_t now = millis(); int64_t us[5] = {};
      for (int d = 0; d <= 110; d += 2) for (int v = 0; v < 5; v++) {
        const int64_t t0 = esp_timer_get_time();
        if (v == 0) show.hs.render(g_buf, now);
        else if (v == 1) sweep::render(g_buf, show.hs, (float)d, now);
        else if (v == 2) sweepf::render(g_buf, show.hs, (float)d, now);
        else if (v == 3) sweep::render(g_buf, show.hs, 110.0f, now);
        else sweepf::render(g_buf, show.hs, 110.0f, now);
        us[v] += esp_timer_get_time() - t0; delay(1);
      }
      String o = "{\"house\":"; const char *nm[5] = { "", ",\"swing_int\":", ",\"swing_float\":", ",\"open_int\":", ",\"open_float\":" };
      for (int v = 0; v < 5; v++) { if (v) o += nm[v]; o += String((long)(us[v] / 56)); }
      o += ",\"chip\":\""; o += ESP.getChipModel(); o += "\"}"; fullNext = true; web.send(200, "application/json", o); return;
    }
#endif
    if (web.hasArg("bars")) { lcd::fill(0xF800); delay(700); lcd::fill(0x07E0); delay(700); lcd::fill(0x001F); delay(700); lcd::fill(0xFFFF); delay(700); fullNext = true; }
    web.send(200, "text/plain", "ok");
  });
  web.on("/update", HTTP_POST,
    []() { const bool ok = updating && !Update.hasError() && Update.isFinished();
           web.send(ok ? 200 : 403, "text/plain", ok ? "updated, restarting" : "update refused or failed"); if (ok) { delay(600); ESP.restart(); } else air::pause(false); },
    []() {
      HTTPUpload &u = web.upload();
      if (u.status == UPLOAD_FILE_START) {
        updating = tokenOk(web.arg("token")) || tokenOk(web.header("X-Token"));
        if (updating) { screen({ "UPDATING" }, 0x0010); if (!Update.begin(UPDATE_SIZE_UNKNOWN)) updating = false; }
        if (updating) visitBye(radio::BYE_RESTART);              // only once the password was right
      } else if (u.status == UPLOAD_FILE_WRITE) { if (updating && Update.write(u.buf, u.currentSize) != u.currentSize) updating = false; }
      else if (u.status == UPLOAD_FILE_END) { if (updating && !Update.end(true)) updating = false; }
      else if (u.status == UPLOAD_FILE_ABORTED) { if (updating) Update.abort(); updating = false; air::pause(false); }
    });
  // a pack sent over Wi-Fi: /pack?slot=N (1 = right after the house), same password as updates. It is written
  // straight into flash as it arrives, after the packs before it; whatever was beyond it no longer counts.
  // slot=0 is a new house (packs/pack0.bin): it waits in the spare firmware slot until it has all arrived and is
  // checked, and only then replaces the old one (see copyHouse).
  web.on("/pack", HTTP_POST,
    []() { const bool ok = packUp.ok && packUp.done;
           web.send(ok ? 200 : 403, "text/plain", ok ? "pack installed, restarting" : String("pack refused: ") + packUp.why); if (ok) { delay(600); ESP.restart(); } else air::pause(false); },
    []() {
      HTTPUpload &u = web.upload();
      if (u.status == UPLOAD_FILE_START) { packStart(tokenOk(web.arg("token")) || tokenOk(web.header("X-Token")), web.arg("slot").length() ? web.arg("slot").toInt() : 1); if (packUp.ok) visitBye(radio::BYE_RESTART); }
      else if (u.status == UPLOAD_FILE_WRITE) packWrite(u.buf, u.currentSize);
      else if (u.status == UPLOAD_FILE_END) packEnd();
      else if (u.status == UPLOAD_FILE_ABORTED) { packUp.ok = false; packUp.why = "upload stopped"; air::pause(false); }
    });
  static const char *keep[] = { "X-Token" }; web.collectHeaders(keep, 1);
  web.begin();
}

// ---------------------------------------------------------------- art packs
// The pictures live in the "packs" partition (see partitions/*.csv and include/pack.h), written there by the full
// image. They are read in place: the partition is mapped into memory, so the art costs no RAM and draws as fast as
// when it was part of the firmware. Returns nullptr when all the art was found, else what is wrong.
// Pack 0 (the house) is at the start of the partition; packs added later follow it, each starting on a 4 kB
// boundary. The newest is looked in first, so a seasonal pack can replace pictures of the house.
static const char *mountPacks() {
  if (const uint32_t n = prefs.getUInt("house", 0)) {             // a new house was being copied when the power went
    const char *e = copyHouse(n); Serial.printf("new house: copy %s\n", e ? e : "finished"); if (e) prefs.remove("house"); }
  const esp_partition_t *p = packsPart();
  if (!p) return "no packs partition (old layout)";
  uint32_t used = 0; uint32_t at[house::MAX_XPACKS + 1]; int n = 0;
  while (n < house::MAX_XPACKS + 1 && used + sizeof(pk::Head) <= p->size) {
    pk::Head h; if (esp_partition_read(p, used, &h, sizeof h) != ESP_OK) break;
    if (memcmp(h.magic, "PEEK", 4) || h.size < sizeof h || used + h.size > p->size) break;
    at[n++] = used; used = (used + h.size + 4095) & ~4095u;
  }
  if (!n) return "no art pack in flash";
  const void *mem; esp_partition_mmap_handle_t mh;
  if (esp_partition_mmap(p, 0, used, ESP_PARTITION_MMAP_DATA, &mem, &mh) != ESP_OK) return "can't map the art packs";
  static pk::View packs[house::MAX_XPACKS + 1]; int good = 0;
  for (int i = n - 1; i >= 0; i--) {                              // newest first
    const uint8_t *b = (const uint8_t *)mem + at[i];
    if (const char *e = pk::check(b, used - at[i], packs[good])) { if (i == 0) return e; Serial.printf("pack %d skipped: %s\n", i, e); continue; }
    char nm[17]; memcpy(nm, packs[good].head()->name, 16); nm[16] = 0; packNames += String(packNames.length() ? ", " : "") + nm; good++;
  }
  // the newest packs may replace the house's pictures; if one replaces something wrongly, leave the newest out and try again
  while (good > 1 && bindAssets(packs, good)) { Serial.printf("pack %.16s left out: it does not fit the house\n", packs[0].head()->name); memmove(packs, packs + 1, --good * sizeof packs[0]); }
  nPacks = good;
  if (const char *e = bindAssets(packs, good)) return e;
  const char *e = house::loadExtras(packs, good);
  if (house::skipped[0]) Serial.printf("pack left out: %s\n", house::skipped);
  return e;
}

// ---------------------------------------------------------------- where his page is (long press on the XL)
static void showPage(const char *title, uint32_t ms) {
  static String url; url = "http://" + WiFi.localIP().toString() + "/";
  ui::doneScreen(g_buf, url.c_str(), title); lcd::push(g_buf); fullNext = true; bannerUntil = millis() + ms;
}
static void showAddress() { showPage("My page", 15000); }

// ---------------------------------------------------------------- Wi-Fi
// The setup hotspot has a WPA2 password, so nobody nearby can join it and read the home Wi-Fi password as it is
// typed in. It is made once per door from the chip's random generator, kept, and shown on the screen during setup
// (and by the serial command "info"). 8 characters from a set without look-alikes (no 0/o, 1/l/i), easy to type.
static String apPass() {
  String pw = prefs.getString("appw", "");
  if (pw.length() != 8) {
    static const char SET[] = "abcdefghjkmnpqrstuvwxyz23456789";
    pw = ""; for (int i = 0; i < 8; i++) pw += SET[esp_random() % (sizeof SET - 1)];
    prefs.putString("appw", pw);
  }
  return pw;
}
static void startSetupHotspot() {
  setupMode = true; setupT0 = millis(); WiFi.mode(WIFI_AP_STA);    // radio on first: esp_random() is truly random from then on
  screen({ "Looking for", "Wi-Fi..." });
  // the networks it can hear, strongest first, each name once: the set-up page offers them to tap
  netsJson = scanJson();
  const String pw = apPass(); WiFi.softAP(AP_NAME, pw.c_str());
  dns.start(53, "*", WiFi.softAPIP());                           // any address a phone asks for leads to the setup page
  setupPw = pw; ui::setupScreen(g_buf, AP_NAME, setupPw.c_str(), 0); lcd::push(g_buf); fullNext = true; setupPage = 0; setupPageT = millis();
  Serial.printf("setup hotspot %s, password %s\n", AP_NAME, pw.c_str());
}
static void startWifi() {
  ssid = prefs.getString("ssid", ""); pass = prefs.getString("pass", ""); tz = prefs.getString("tz", DEFAULT_TZ);
  if (!ssid.length()) { startSetupHotspot(); return; }
  screen({ "Wi-Fi...", ssid.c_str() });
  WiFi.mode(WIFI_STA); WiFi.setHostname(HOST);
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN); WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);     // with several access points (mesh): the nearest
  WiFi.begin(ssid.c_str(), pass.c_str());
  // Wi-Fi power saving: on by default (the board ran at 45 to 47 C with it off; it was switched off in 0.3 for a
  // reachability problem that turned out to be the guest network). /cmd?ps=0 turns it off again for comparison.
  WiFi.setSleep(prefs.getBool("ps", true));
  const uint32_t t0 = millis(); while (WiFi.status() != WL_CONNECTED && millis() - t0 < 25000) delay(200);
  if (WiFi.status() != WL_CONNECTED) { screen({ "no Wi-Fi", "setup again" }, 0x4000); delay(2500); startSetupHotspot(); return; }
  configTzTime(tz.c_str(), "pool.ntp.org", "time.google.com");
  MDNS.begin(HOST); MDNS.addService("http", "tcp", 80);
  const bool fresh = prefs.getBool("fresh", false); if (fresh) prefs.putBool("fresh", false);
  showPage(fresh ? "All set!" : "Online", fresh ? 30000 : 8000);       // a code for his page (a tap on the XL closes it)
}

// ---------------------------------------------------------------- serial
static void handleSerial(uint32_t now) {
  static String line;
  while (Serial.available()) {
    const char ch = (char)Serial.read();
    if (ch != '\n' && ch != '\r') { line += ch; continue; }
    line.trim(); if (!line.length()) continue;
    if (tripOn() && (line == "peek" || line == "stay" || line == "away" || line.startsWith("act"))) Serial.println("not now: a visit is on");
    else if (line == "peek") { show.stay = false; show.peek(); }
    else if (line == "stay") { show.stay = true; show.peek(); }
    else if (line == "away") show.away(now);
    else if (line.startsWith("act")) { show.hs.forceAct = atoi(line.c_str() + 3); Serial.printf("next: activity %d\n", show.hs.forceAct); }
    else if (line.startsWith("visit")) {                           // visit: what is going on; visit <id>: send him there; visit end: see the guest off
      uint8_t id[6]; String a = line.substring(5); a.trim();
      if (a == "end") visitEng.endNow(); else if (hexId(a, id)) visitEng.forceAsk(id, now);
      Serial.printf("visits %s: %s with '%s' (state %d, why %u), asked %u went %u hosted %u failed %u\n", visitsWanted() ? "on" : "off", visitWord(), visitEng.otherName, (int)visitEng.st, visitEng.lastWhy, visitEng.nAsked, visitEng.nWent, visitEng.nHosted, visitEng.nFailed); }
    else if (line.startsWith("rot")) { rot = (uint8_t)(atoi(line.c_str() + 3) & 3); prefs.putUChar("rot", rot); lcd::rotation(rot); fullNext = true; Serial.printf("rotation %u saved\n", rot); }
    else if (line.startsWith("gap")) { show.gapS = (uint32_t)max(10, atoi(line.c_str() + 3)); prefs.putUInt("gap", show.gapS); show.nextDoor = now + show.gapS * 1000; Serial.printf("gap %u s saved\n", (unsigned)show.gapS); }
    else if (line == "fps") Serial.printf("fps %.1f  render %.1f ms  push %.1f ms  view %d\n", fps, renderMs, pushMs, (int)show.view);
    else if (line == "bars") { lcd::fill(0xF800); delay(600); lcd::fill(0x07E0); delay(600); lcd::fill(0x001F); delay(600); lcd::fill(0xFFFF); delay(600); fullNext = true; }
    else if (line.startsWith("wifi ")) { const int sp = line.indexOf(' ', 5); if (sp > 5) { prefs.putString("ssid", line.substring(5, sp)); prefs.putString("pass", line.substring(sp + 1)); Serial.println("saved, restarting"); visitBye(radio::BYE_WIFI); delay(300); ESP.restart(); } }
    else if (line.startsWith("look ")) {                         // look <outfit> <cat> [name]
      int o = -1, c = -1, k = 0; sscanf(line.c_str() + 5, "%d %d %n", &o, &c, &k);
      if (o >= 0 && o < house::N_OUTFITS && c >= 0 && c < house::N_CATS) { house::look.outfit = (uint8_t)o; house::look.cat = (uint8_t)c; prefs.putUChar("outfit", o); prefs.putUChar("cat", c); }
      if (k > 0 && line.length() > 5u + (unsigned)k) { house::setName(line.c_str() + 5 + k); prefs.putString("name", house::look.name); }
      house::applyLook(); fullNext = true;
      Serial.printf("look: outfit %s, cat %s, name '%s'\n", house::OUTFIT_NAMES[house::look.outfit], house::CAT_NAMES[house::look.cat], house::look.name); }
    else if (line == "forget") { prefs.remove("ssid"); prefs.remove("pass"); Serial.println("Wi-Fi forgotten, restarting"); visitBye(radio::BYE_WIFI); delay(300); ESP.restart(); }
    else if (line == "friends on" || line == "friends off") { friendsSwitch(line == "friends on"); Serial.printf("friends: %s\n", air::stateWord()); }
    else if (line == "friends") { air::friendsJson(millis(), [](const char *t) { Serial.print(t); }, false, 0); Serial.println(); }
    else if (line == "hello") {                                  // one line for the web installer's check after installing: who is here and what next
#ifdef ELF_XL
      const char *board = "xl";
#else
      const char *board = lcd::is147 ? "147" : "small";
#endif
      if (setupMode) Serial.printf("peeker hello version=%s board=%s mode=setup wifi=%s\n", FW_VERSION, board, AP_NAME);
      else if (WiFi.status() == WL_CONNECTED) Serial.printf("peeker hello version=%s board=%s mode=home host=%s addr=%s\n", FW_VERSION, board, HOST, WiFi.localIP().toString().c_str());
      else Serial.printf("peeker hello version=%s board=%s mode=joining\n", FW_VERSION, board); }
    else if (line == "info") Serial.printf("version %s  wifi %s  ip %s  time %lu  heap %u  setup hotspot %s password %s\n", FW_VERSION, ssid.c_str(), WiFi.localIP().toString().c_str(), (unsigned long)time(nullptr), (unsigned)ESP.getFreeHeap(), AP_NAME, apPass().c_str());
    else Serial.println("commands: peek | stay | away | act <n> | rot <0..3> | gap <seconds> | fps | bars | look <outfit> <cat> [name] | friends [on|off] | visit [<id> | end] | wifi <name> <password> | forget | info | hello");
    line = "";
  }
}

void setup() {
  Serial.begin(115200);
  prefs.begin("elfdoor", false);     // the name the toy had before it was Peeker: kept, so doors keep their settings
  resetWhy = resetName(esp_reset_reason()); boots = prefs.getUInt("boots", 0) + 1; prefs.putUInt("boots", boots);
  rot = prefs.getUChar("rot", 0); show.gapS = prefs.getUInt("gap", 240);
  show.hs.bedMin = prefs.getUShort("bed", 20 * 60 + 30); show.hs.wakeMin = prefs.getUShort("wake", 7 * 60);
  lcd::begin(rot);
#ifndef ELF_XL
  if (lcd::is147) { AP_NAME = "Peeker147"; HOST = "peeker-147"; }
  Serial.printf("board: %s\n", lcd::is147 ? "ESP32-C3-LCD-1.47 (its helper chip answered on I2C 0x24)" : "ESP32-C3-LCD-0.71, the small door");
#endif
#ifdef ELF_XL
  // 115 KB: fast internal RAM if a block that big is free, otherwise the board's 2 MB PSRAM (slower to draw into)
  g_buf = (uint16_t *)heap_caps_malloc(house::S * house::S * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  bufWhere = "internal";
  if (!g_buf) { g_buf = (uint16_t *)heap_caps_malloc(house::S * house::S * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); bufWhere = "psram"; }
#else
  g_buf = (uint16_t *)malloc(house::S * house::S * 2);
#endif
  if (!g_buf) { while (true) { Serial.println("out of memory for the frame buffers"); delay(2000); } }
  if (const char *e = mountPacks()) {                              // without its art the elf can't be drawn: say so and wait
    screen({ "NO ART", "flash the full", "file over USB" }, 0x4000);
    while (true) { Serial.printf("art: %s. Flash the full image (..._full.bin) over USB.\n", e); delay(3000); }
  }
  // the start-up animation: the ring, the elf peeking in, the name (the test colours are still there: "bars")
  loadLook(); house::applyLook();                                // his name and colours, before he first shows himself
  visit::Record awayRec; const bool awayBoot = readRecord(awayRec);   // he was away on a visit when the door went off: he is still away
  { const uint32_t a0 = millis(); for (uint32_t t = 0; ui::splash(g_buf, t, "v" FW_VERSION, house::look.name, !awayBoot); t = millis() - a0) lcd::push(g_buf); fullNext = true; }
  appKB = ESP.getSketchSize() / 1024; slotKB = ESP.getFreeSketchSpace() / 1024;     // the update slot, the same size as this one
#ifdef ELF_XL
  touchOk = touch::begin();
  Serial.printf("touch: %s (chip %02x, firmware %u)\n", touchOk ? "ok" : "not found", touch::chipId, touch::fwVersion);
#endif
  startWifi(); startWeb(); if (!setupMode) friendsBegin();
  fpsT0 = millis(); show.begin(esp_random() | 1, millis()); toysLoad();
  { uint8_t id[6]; esp_read_mac(id, ESP_MAC_WIFI_STA); visitEng.begin(id, esp_random(), millis()); visitEng.on = visitsWanted() && prefs.getBool("friends", true); }
  if (awayBoot) { show.tripBoot(millis()); visitEng.beginAway(awayRec, millis()); offPending = !prefs.getBool("friends", true); Serial.printf("he is away on a visit (visit %u): waiting for word from his host\n", awayRec.vid); }
  Serial.println("Peeker ready. Type a command and Enter; anything else lists them.");
}

void loop() {
  const uint32_t now = millis();
  handleSerial(now);
  web.handleClient();
  if (setupMode) {                                                // the setup screen stays up until Wi-Fi is saved
    dns.processNextRequest();
    if (house::S < 240 && now - setupPageT > (setupPage == 0 ? 6000u : 3000u)) {       // small screen: the code, then the name and password
      setupPage ^= 1; setupPageT = now; ui::setupScreen(g_buf, AP_NAME, setupPw.c_str(), setupPage); lcd::push(g_buf); }
    // a router that was only slow to come back (power cut): with saved Wi-Fi and nobody on the hotspot, try again every 5 minutes
    if (ssid.length() && now - setupT0 > 300000 && WiFi.softAPgetStationNum() == 0) ESP.restart();
    delay(5); return;
  }
  friendsTick(now);
#ifdef ELF_XL
  if (touchOk) {
    const touch::Event te = touch::poll();
    if (te != touch::NONE) friendsTouched(now);                  // a hand on the glass changes the radio signal: not measured
    switch (te) {                                                // a tap on the glass: he comes to the porthole
      case touch::TAP: case touch::DOUBLE_TAP: if (bannerUntil) bannerUntil = 0; else if (!tripOn()) { show.stay = false; show.peek(); } break;
      case touch::LONG_PRESS: showAddress(); break;               // where his page is
      default: break;
    }
  }
#endif
  if (now < bannerUntil) { delay(10); return; }                   // leave the address on the screen for a moment
  bannerUntil = 0;
  // the chip stays with the access point it first joined, even when that one is now far away (mesh Wi-Fi, a moved
  // door). After three minutes of a very weak signal it lets go and joins again, which picks the nearest one.
  static uint32_t weakT = 0, roamT = 0;
  if (now - roamT > 60000) { roamT = now; const int r = WiFi.RSSI();
    if (WiFi.status() == WL_CONNECTED && r < -80) { if (++weakT >= 3) { weakT = 0; Serial.printf("signal %d dBm: joining again to find a nearer access point\n", r); WiFi.disconnect(false); WiFi.begin(ssid.c_str(), pass.c_str()); } }
    else weakT = 0; }
  static uint32_t tempT = 0;
  if (!tempT || now - tempT > 5000) { tempT = now; chipC = temperatureRead(); }
  static uint32_t statT = 0;                                      // a line on the USB serial port every 10 s, for checking from a computer
  if (now - statT > 10000) { statT = now;
    Serial.printf("status v%s temp %.1f C ip %s rssi %d fps %.1f draw %.1f ms send %.1f ms heap %u view %d rot %u days %d web %u visit %s\n", FW_VERSION, chipC, WiFi.localIP().toString().c_str(), (int)WiFi.RSSI(),
                  fps, renderMs, pushMs, (unsigned)ESP.getFreeHeap(), (int)show.view, rot, show.hs.days, (unsigned)webHits, visitWord()); }
  static uint32_t dayT = 0;                                       // today's number for the wall calendar, checked every 30 s
  if (!dayT || now - dayT > 30000) { dayT = now; const time_t tt = time(nullptr); struct tm tm; localtime_r(&tt, &tm);
    const bool known = tt > 1700000000;
    show.hs.days = known ? house::daysToChristmas(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday) : -1;
    show.hs.minute = known ? tm.tm_hour * 60 + tm.tm_min : -1; show.hs.dayNo = tm.tm_yday;
    show.hs.month = known ? tm.tm_mon + 1 : 0; show.hs.mday = known ? tm.tm_mday : 0; }       // pack activities go by the date
  // at most 30 pictures a second: his animations run at 5 to 12, camera moves look smooth at 30, and the chip
  // idles in between (cooler, less power, quicker web answers). Movement goes by the clock, not by frames.
  static uint32_t nextFrame = 0;
  if ((int32_t)(now - nextFrame) < 0) { delay(1); return; }
  nextFrame = (now - nextFrame > 100 ? now : nextFrame) + FRAME_MS;
  const uint32_t t0 = micros();
  show.step(now); show.render(g_buf, now);
  const uint32_t t1 = micros();
  const int rows = pushChanged(g_buf, now);
  rowsAvg = rowsAvg * 0.95f + rows * 0.05f;
  tally(t0, t1, micros(), now);
}
