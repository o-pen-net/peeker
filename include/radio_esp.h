// The radio link on the chip (the frames themselves are in radio.h): ESP-NOW broadcasts between elf doors on the
// home Wi-Fi's channel, plus a UDP broadcast on the home Wi-Fi now and then (presence only: it says nothing about
// distance). Arduino core 3.3 / ESP-IDF 5.5, the raw esp_now.h API (Arduino's ESP_NOW class puts peers on the AP
// interface, which the doors don't use).
//
// Wi-Fi power saving stays on (the boards run hot without it). Left to its defaults, ESP-NOW would keep the radio
// listening all the time (esp_now.h: the wake window defaults to the maximum; the connectionless wake interval's
// default mode keeps RF on), which costs as much as power saving off. So after every esp_now_init the door listens
// only `nwin` ms (20) in every 100 ms (esp_now_set_wake_window, esp_wifi_connectionless_module_set_wake_interval);
// if either call fails, ESP-NOW is shut again at once. While connected, those 100 ms intervals start at the access
// point's beacons, so doors on the same access point listen at the same moments; each hello goes out 1-8 ms after
// the interval starts (the WAKE_INTERVAL_START event), every 4 to 6 intervals at random (about twice a second).
// Doors on another access point of the same mesh listen at other moments: for them a hello can go out as a burst of
// 6 copies 17 ms apart, so any 20 ms window catches one.
//
// Who runs what: onRecv runs in the Wi-Fi task (on the XL on the other core, on the small door it interrupts loop()):
// it only copies the frame into a queue. onWifi runs in the event task (2 KB stack): flags and counters. onTx and
// onWatch run in the esp_timer task: they send what the loop prepared. Everything else runs in loop(), via tick().
#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_mac.h>
#include <esp_timer.h>
#include <esp_event.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/idf_additions.h>
#include <lwip/sockets.h>
#include <new>
#include "radio.h"

namespace air {
const uint16_t PORT = 47335;                                   // the UDP port on the home Wi-Fi
const uint16_t IVL_MS = 100;                                   // the wake interval (multiples of 100 recommended)
const int BURST = 6; const uint32_t BURST_GAP_US = 17000;      // a burst: 6 copies 17 ms apart
#ifdef BOARD_HAS_PSRAM
const uint32_t CAPS = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;     // the XL: its internal RAM is short (the frame buffer)
#else
const uint32_t CAPS = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
#endif

struct Rx { uint32_t t; int8_t rssi; uint8_t n; uint8_t mac[6]; uint8_t d[radio::MAX_FRAME]; };
// for calibrating "near": every radio sample, kept in a ring of 128 when /friends?raw=1 first asks for it
struct Raw { uint32_t t; uint8_t id[6]; int8_t rssi, txq; uint16_t seq; uint8_t flags, ch; };
const int NRAW = 128;
struct Block { radio::Radio r; uint8_t tx[2][radio::MAX_FRAME]; uint8_t txN[2]; Rx scratch; };
struct Stats { uint32_t rx, drop, wake, tx, txErr, lanTx, lowmem; };

static Block *B;                       // the engine and the hellos: in PSRAM on the XL, from the heap on the small door
static QueueHandle_t rxQ;
static Raw *raw; static uint32_t rawN;  // raw[rawN % NRAW] is the next one
static Stats st;
static esp_timer_handle_t txTimer, watchTimer;
static esp_event_handler_instance_t evInst;
static int sock = -1;
static const uint8_t BCAST[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
static volatile bool on, paused, assoc, heapOk = true, reapply, chMoved, timerMode, bursting, firstCopy, failed, seekNow;
static volatile uint8_t txCur, copies, count = 5, inSend;
static volatile uint16_t seq;
static volatile uint32_t hellos;
static volatile int64_t lastWakeUs;
static uint8_t nwin = 20; static int8_t forceBurst = -1;       // bursts: -1 auto, 0 never, 1 always (/cmd burst=)
static uint8_t apBssid[6];

static bool gate() { return on && !paused && assoc && heapOk; }
// 10 times a second (the wake event, or the watch timer when there is none): every 4th to 6th time, a hello. A burst
// while the engine seeks (a door on another access point), in timer mode, and every 10th hello anyway, so two doors
// on different access points find each other even when the home Wi-Fi doesn't carry their presence
static void tickTx() {
  if (--count) return; count = 4 + esp_random() % 3;
  if (!gate() || copies) return;
  bursting = forceBurst == 1 || (forceBurst < 0 && (timerMode || seekNow || ++hellos % 10 == 0)); copies = bursting ? BURST : 1; firstCopy = true;
  esp_timer_start_once(txTimer, 1000 + esp_random() % 7000);  // 1-8 ms into the window, which opens with the event
}
static void onWifi(void *, esp_event_base_t, int32_t id, void *) {
  if (id == WIFI_EVENT_CONNECTIONLESS_MODULE_WAKE_INTERVAL_START) { st.wake++; lastWakeUs = esp_timer_get_time(); if (!timerMode) tickTx(); }
  else if (id == WIFI_EVENT_STA_CONNECTED) { assoc = true; reapply = true; chMoved = true; }
  else if (id == WIFI_EVENT_STA_DISCONNECTED) assoc = false;
  else if (id == WIFI_EVENT_HOME_CHANNEL_CHANGE) chMoved = true;
}
static void onWatch(void *) { timerMode = esp_timer_get_time() - lastWakeUs > 1000000; if (timerMode && on) tickTx(); }
static void onTx(void *) {
  if (!gate() || !copies) { copies = 0; return; }
  inSend = 1; uint8_t b[radio::MAX_FRAME]; uint8_t k, n;
  do { k = __atomic_load_n(&txCur, __ATOMIC_ACQUIRE); n = B->txN[k]; memcpy(b, B->tx[k], n); }
  while (k != __atomic_load_n(&txCur, __ATOMIC_ACQUIRE));     // the loop published a newer one meanwhile: copy again
  if (firstCopy) { seq++; firstCopy = false; }                 // copies of a burst share the number
  radio::stamp(b, seq, millis(), bursting);
  if (!n) copies = 1;                                          // nothing prepared yet
  else if (esp_now_send(BCAST, b, n) == ESP_OK) st.tx++; else st.txErr++;
  inSend = 0;
  if (--copies) esp_timer_start_once(txTimer, BURST_GAP_US);
}
static void onRecv(const esp_now_recv_info_t *i, const uint8_t *d, int n) {
  if (!on || n < radio::PREFIX || d[0] != 'E' || d[1] != 'L' || d[2] != 'F') return;    // other ESP-NOW gadgets stop here
  Rx &r = B->scratch;                                          // one producer (the Wi-Fi task): one scratch slot
  r.t = (uint32_t)(esp_timer_get_time() / 1000); r.rssi = i->rx_ctrl->rssi;
  r.n = n > radio::MAX_FRAME ? radio::MAX_FRAME : (uint8_t)n; memcpy(r.mac, i->src_addr, 6); memcpy(r.d, d, r.n);
  if (xQueueSend(rxQ, &r, 0) == pdTRUE) st.rx++; else st.drop++;
}

static bool window() {                                          // listen nwin ms of every 100 (255: always, for comparison)
  return esp_now_set_wake_window(nwin == 255 ? 65535 : nwin) == ESP_OK && esp_wifi_connectionless_module_set_wake_interval(IVL_MS) == ESP_OK;
}
static void lanOpen() {
  if (sock >= 0) return;
  sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP); if (sock < 0) return;
  int one = 1; setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &one, sizeof one); setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in a = {}; a.sin_family = AF_INET; a.sin_port = htons(PORT); a.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(sock, (sockaddr *)&a, sizeof a) < 0) { close(sock); sock = -1; return; }
  fcntl(sock, F_SETFL, fcntl(sock, F_GETFL, 0) | O_NONBLOCK);
}
static void lanClose() { if (sock >= 0) close(sock); sock = -1; }

// start: only on the home Wi-Fi (never in set-up mode). Returns the engine, or null if ESP-NOW would not start as it must
static radio::Radio *begin(uint8_t win, uint32_t now) {
  if (on) { paused = false; return &B->r; }
  nwin = win;
  if (!B) {
    B = (Block *)heap_caps_calloc(1, sizeof(Block), CAPS); if (!B) B = (Block *)calloc(1, sizeof(Block));
    rxQ = xQueueCreateWithCaps(6, sizeof(Rx), CAPS);
    const esp_timer_create_args_t a1 = { onTx, nullptr, ESP_TIMER_TASK, "fr_tx", false }, a2 = { onWatch, nullptr, ESP_TIMER_TASK, "fr_watch", false };
    esp_timer_create(&a1, &txTimer); esp_timer_create(&a2, &watchTimer);
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, onWifi, nullptr, &evInst);
    seq = (uint16_t)esp_random();
    if (B) new (&B->r) radio::Radio();                        // its defaults (calloc gave zeros)
  }
  if (!B || !rxQ || !txTimer) { failed = true; return nullptr; }
  uint8_t id[6]; esp_read_mac(id, ESP_MAC_WIFI_STA); B->r.begin(id, (uint16_t)esp_random(), esp_random(), now);
  if (esp_now_init() != ESP_OK) { failed = true; return nullptr; }
  esp_now_peer_info_t p = {}; memcpy(p.peer_addr, BCAST, 6); p.channel = 0; p.ifidx = WIFI_IF_STA; p.encrypt = false;
  if (!window() || esp_now_add_peer(&p) != ESP_OK || esp_now_register_recv_cb(onRecv) != ESP_OK) { esp_now_deinit(); failed = true; return nullptr; }
  assoc = WiFi.isConnected(); chMoved = true; lastWakeUs = esp_timer_get_time(); failed = false; paused = false; on = true;
  lanOpen(); esp_timer_start_periodic(watchTimer, 100000);
  return &B->r;
}
static void end() {
  failed = false;
  if (!on) return;
  on = false; esp_timer_stop(watchTimer); esp_timer_stop(txTimer); copies = 0;
  for (int i = 0; i < 50 && inSend; i++) delay(1);
  esp_now_unregister_recv_cb(); esp_now_deinit();             // also takes the wake window away again
  lanClose(); xQueueReset(rxQ); B->r.clear(); paused = false;
}
static void setWindow(uint8_t w) { nwin = w; if (on) window(); }
static void pause(bool p) { if (on && !p && paused) xQueueReset(rxQ); paused = p; }     // frames from before are stale
static const char *stateWord() { return on ? (paused ? "paused" : heapOk ? "on" : "lowmem") : failed ? "error" : "off"; }

static void lanSend(const uint8_t *f, int n) {
  if (sock < 0 || !assoc || paused || !heapOk || !(uint32_t)WiFi.localIP()) return;
  sockaddr_in to = {}; to.sin_family = AF_INET; to.sin_port = htons(PORT); to.sin_addr.s_addr = (uint32_t)WiFi.broadcastIP();
  if (sendto(sock, f, n, 0, (sockaddr *)&to, sizeof to) == n) st.lanTx++;
}
// goodbye before a restart or when switched off: one copy on the home Wi-Fi, then quiet, then 6 copies by radio (no
// hello can come after one of them and bring the door back)
static void bye(uint8_t reason) {
  if (!on || paused) return;
  uint8_t f[radio::HLEN_BYE]; const int n = B->r.bye(f, reason); radio::stamp(f, seq, millis(), false);
  lanSend(f, n);
  paused = true; esp_timer_stop(txTimer); copies = 0; for (int i = 0; i < 50 && inSend; i++) delay(1);
  if (assoc) for (int i = 0; i < BURST; i++) { esp_now_send(BCAST, f, n); delay(17); }
}

// every loop pass; the work inside is spread out by time. Everything that touches the engine runs here (loop task)
static uint32_t lanT, apT, buildT, txqT, udpT, retryT; static uint8_t retries;
static void tick(uint32_t now, bool want) {
  if (!on) {
    if (want && failed && retries < 3 && now - retryT > 30000) { retryT = now; retries++; begin(nwin, now); }
    return;
  }
  radio::Radio &r = B->r; Rx rx;
  for (int k = 0; k < 12 && xQueueReceive(rxQ, &rx, 0) == pdTRUE; k++) {
    r.heard(rx.d, rx.n, radio::AIR, rx.rssi, rx.mac, 0, rx.t);
    if (raw && rx.n >= radio::HDR && !memcmp(rx.mac, rx.d + radio::O_ID, 6) && rx.d[radio::O_KIND] == radio::HELLO && rx.n >= radio::HLEN_HELLO) {
      Raw &w = raw[rawN++ % NRAW]; w.t = rx.t; memcpy(w.id, rx.mac, 6); w.rssi = rx.rssi; w.txq = (int8_t)rx.d[radio::O_TXQ];
      w.seq = radio::get16(rx.d + radio::O_SEQ); w.flags = rx.d[radio::O_FLAGS]; w.ch = rx.d[radio::O_CH];
    }
  }
  if (reapply) { reapply = false; window(); }                  // after every (re)connect, in case it was reset
  if (now - udpT >= 50 && sock >= 0) {                          // the home Wi-Fi: at most 4 datagrams per pass
    udpT = now; uint8_t b[256]; sockaddr_in from; socklen_t fl;
    const uint32_t mine = (uint32_t)WiFi.localIP(), mask = (uint32_t)WiFi.subnetMask();
    for (int k = 0; k < 4; k++) {
      fl = sizeof from; const int n = recvfrom(sock, b, sizeof b, MSG_DONTWAIT, (sockaddr *)&from, &fl); if (n <= 0) break;
      if (ntohs(from.sin_port) != PORT) continue;
      const uint32_t ip = from.sin_addr.s_addr; 
      r.heard(b, n > radio::MAX_FRAME ? radio::MAX_FRAME : n, radio::LAN, 0, nullptr, (ip & mask) == (mine & mask) ? ip : 0, millis());
    }
  }
  if (chMoved || now - apT >= 1000) {                          // which access point and channel (roams, scans)
    apT = now; const bool moved = chMoved; chMoved = false; wifi_ap_record_t ap;
    if (assoc && !paused && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
      const uint8_t oldCh = r.me.ch; r.me.ch = ap.primary; r.me.bss = radio::bssHash(ap.bssid); memcpy(apBssid, ap.bssid, 6);
      if (oldCh && oldCh != r.me.ch) r.channelChanged(now);
      if (moved || oldCh != r.me.ch) lanT = now - 10000;      // tell the home Wi-Fi at once
    }
  }
  if (now - txqT >= 5000 || !txqT) { txqT = now | 1; int8_t q; if (esp_wifi_get_max_tx_power(&q) == ESP_OK) r.me.txq = q; }
  if (now - buildT >= 500) {                                   // the engine's step and the next hello; the internal-memory guard
    buildT = now; const uint32_t fh = ESP.getFreeHeap(); const bool ok = fh >= (heapOk ? 12288u : 16384u); if (!ok && heapOk) st.lowmem++; heapOk = ok;
    const uint32_t sn = millis();                               // after the frames above: none of them is "from the future"
    r.step(sn); seekNow = r.seek;
    const uint8_t k = txCur ^ 1; B->txN[k] = (uint8_t)r.hello(B->tx[k], sn); __atomic_store_n(&txCur, k, __ATOMIC_RELEASE);
  }
  if ((int32_t)(now - lanT) >= 5000) {                          // presence on the home Wi-Fi every 5 s (+-1 s)
    lanT = now - 1000 + esp_random() % 2000; uint8_t b[radio::MAX_FRAME]; const uint8_t k = txCur; const int n = B->txN[k];
    memcpy(b, B->tx[k], n); radio::stamp(b, seq, millis(), false); if (n) lanSend(b, n);
  }
}

// my hello changed in a way that should not wait (a visit's next phase): build it now, and send it at the next wake
// (within 100 ms) instead of at the next of the two-a-second hellos
static void rebuild() {
  if (!on || !B) return;
  const uint8_t k = txCur ^ 1; B->txN[k] = (uint8_t)B->r.hello(B->tx[k], millis()); __atomic_store_n(&txCur, k, __ATOMIC_RELEASE);
  count = 1;
}

// /friends: the doors it hears, as JSON pieces handed to out(text). raw: also the radio samples after `since` (for calibrating)
static const char *const SHOWN[] = { "", "", "far", "near", "lan", "gone" };
template <typename Out> static void friendsJson(uint32_t now, Out out, bool wantRaw, uint32_t since) {
  char b[640]; auto hex = [](char *o, const uint8_t *id) { sprintf(o, "%02x%02x%02x%02x%02x%02x", id[0], id[1], id[2], id[3], id[4], id[5]); };
  if (!B) { out("{\"state\":\""); out(stateWord()); out("\",\"friends\":[]}"); return; }
  const radio::Radio &r = B->r; char me[13], lead[13]; hex(me, r.me.id); hex(lead, r.grpN ? r.grpLead : r.me.id);
  const int li = r.find(r.grpLead); const radio::Stats &e = r.st;
  snprintf(b, sizeof b, "{\"state\":\"%s\",\"id\":\"%s\",\"ch\":%u,\"ap_hash\":\"%04x\",\"txq\":%d,\"tick\":\"%s\",\"seek\":%d,\"nwin\":%u,\"burst\":\"%s\","
           "\"tune\":{\"in\":%d,\"out\":%d,\"trim\":%d},\"group\":{\"n\":%u,\"leader\":\"%s\",\"lead_name\":\"%s\",\"stable_s\":%lu},\"newer\":%d,\"up_ms\":%lu,",
           stateWord(), me, r.me.ch, r.me.bss, r.me.txq, timerMode ? "timer" : "wake", r.seek ? 1 : 0, nwin, forceBurst < 0 ? "auto" : forceBurst ? "1" : "0",
           r.tune.in, r.tune.out, r.me.trim, r.grpN ? r.grpN : 1, lead, li >= 0 ? r.p[li].name : "", (unsigned long)((now - r.grpSince) / 1000),
           r.newerAt && now - r.newerAt < 60000 ? 1 : 0, (unsigned long)now);
  out(b);
  snprintf(b, sizeof b, "\"stats\":{\"rx\":%lu,\"drop\":%lu,\"bad\":%lu,\"spoof\":%lu,\"newer\":%lu,\"kinds\":%lu,\"adm_drop\":%lu,\"full\":%lu,\"evicted\":%lu,\"flips\":%lu,"
           "\"reboots\":%lu,\"wake\":%lu,\"tx\":%lu,\"tx_err\":%lu,\"lan_rx\":%lu,\"lan_tx\":%lu,\"lowmem\":%lu},\"friends\":[",
           (unsigned long)st.rx, (unsigned long)st.drop, (unsigned long)e.bad, (unsigned long)e.spoof, (unsigned long)e.newer, (unsigned long)e.kinds, (unsigned long)e.admDrop,
           (unsigned long)e.full, (unsigned long)e.evicted, (unsigned long)e.flips, (unsigned long)e.reboots, (unsigned long)st.wake, (unsigned long)st.tx, (unsigned long)st.txErr,
           (unsigned long)e.lanRx, (unsigned long)st.lanTx, (unsigned long)st.lowmem);
  out(b); bool first = true;
  for (int i = 0; i < radio::MAX_PEERS; i++) {
    const radio::Peer &q = r.p[i]; if (q.shown < radio::S_FAR) continue;
    char id[13]; hex(id, q.id); char ip[16] = ""; if (q.ip) snprintf(ip, sizeof ip, "%u.%u.%u.%u", (unsigned)(q.ip & 255), (unsigned)(q.ip >> 8 & 255), (unsigned)(q.ip >> 16 & 255), (unsigned)(q.ip >> 24));
    const bool echo = q.eT && now - q.eT <= r.tune.echoMs;
    const char *why = q.shown != radio::S_LAN ? "" : (r.me.ch && q.ch && q.ch != r.me.ch) ? "other_channel" : (q.bss && r.me.bss && q.bss != r.me.bss) ? "other_ap" : "no_radio";
    snprintf(b, sizeof b, "%s{\"id\":\"%s\",\"name\":\"%s\",\"outfit\":%u,\"cat\":%u,\"size\":%u,\"state\":\"%s\",\"via\":\"%s\",\"lead\":%d,\"med\":%d,\"p75\":%d,\"n\":%u,"
             "\"echo\":%d,\"pair\":%d,\"loss\":%d,\"got\":%lu,\"lost\":%lu,\"seen_ms\":%lu,\"since_s\":%lu,\"ch\":%u,\"same_ap\":%d,\"why\":\"%s\",\"ip\":\"%s\",\"clk_off\":%ld,\"visits\":%d,\"vis\":%d}",
             first ? "" : ",", id, q.name, q.outfit, q.cat, q.size, SHOWN[q.shown], (q.via & radio::AIR) ? ((q.via & radio::LAN) ? "radio+wifi" : "radio") : (q.via & radio::LAN) ? "wifi" : "",
             r.leads(q) ? 1 : 0, q.med, q.p75, q.n, echo ? q.eMed : radio::UNKNOWN, r.pairMed(i, now), 100 - 5 * r.heardOf(i, now), (unsigned long)q.got, (unsigned long)q.lost,
             (unsigned long)(now - q.lastAny), (unsigned long)((now - q.firstT) / 1000), q.ch, q.bss && r.me.bss ? (q.bss == r.me.bss ? 1 : 0) : -1, why, ip, (long)(int32_t)q.off, (q.caps & radio::C_VISIT) ? 1 : 0, q.visOn ? q.vis[7] : 0);
    out(b); first = false;
  }
  out("]");
  if (wantRaw) {
    if (!raw) { raw = (Raw *)heap_caps_calloc(NRAW, sizeof(Raw), CAPS); rawN = 0; }
    const uint32_t from = rawN > NRAW ? rawN - NRAW : 0, start = since > from ? (since < rawN ? since : rawN) : from;
    snprintf(b, sizeof b, ",\"raw\":{\"next\":%lu,\"s\":[", (unsigned long)rawN); out(b);
    for (uint32_t k = start; raw && k < rawN; k++) {
      const Raw &w = raw[k % NRAW]; char id[13]; hex(id, w.id);
      snprintf(b, sizeof b, "%s[%lu,\"%s\",%d,%d,%u,%u,%u]", k == start ? "" : ",", (unsigned long)w.t, id, w.rssi, w.txq, w.seq, w.flags, w.ch); out(b);
    }
    out("]}");
  }
  out("}");
}
}  // namespace air
