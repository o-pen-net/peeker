// Reads a hello from a hex file with whichever radio.h it is built against, and prints what it made of it. regress.sh
// builds it twice, with this radio.h and with the one from before visits (tests/old/pre-visits.tar.gz): an older door must read
// a hello that carries a visit section exactly as it reads one without (it skips the tail).
// The first line is the file's hello as it is. Then the same hello in four shapes, each beside its twin without the
// section: one pair (the file's, 74 and 58 bytes), eight pairs (144 and 128, the longest hello a door sends), and none
// (64 and 48). Each line prints what a door keeps of that hello; "twins same" says every hello with the section was
// read as its twin without it. Only bytes are changed here, so this builds against either radio.h.
//   g++ -O2 -std=c++17 -I<include dir> tests/hello_read.cpp -o hello_read && ./hello_read tests/radio/hello_visit.hex
#include "radio.h"
#include <cstdio>
#include <string>
using namespace radio;
static const uint8_t ME[6] = { 0x02, 0, 0, 0, 0, 0x02 };
// what a door makes of four copies of the hello (new numbers): the frame, and the row it keeps of the sender
static std::string readAs(const uint8_t *f, int n) {
  uint8_t b[MAX_FRAME + 16]; memcpy(b, f, n); Frame fr; const Read rd = readFrame(b, n, fr);
  Radio r; r.begin(ME, 1, 1, 0);
  for (int k = 0; k < 4; k++) { put16(b + O_SEQ, (uint16_t)(0x1234 + k)); r.heard(b, n, AIR, -40, b + O_ID, 0, 1000 + k * 500); }
  const int i = r.find(b + O_ID); char s[200];
  snprintf(s, sizeof s, "read %d name %s pairs %d row %d echo %d word %d shown %d got %u words %d caps %d", (int)rd, rd == FR_OK ? fr.name : "?",
           rd == FR_OK ? fr.npairs : -1, i, i >= 0 ? r.p[i].eMed : 0, i >= 0 ? wSt(Radio::held(r.p[i], ME)) : -1, i >= 0 ? r.p[i].shown : -1,
           i >= 0 ? (unsigned)r.p[i].got : 0u, i >= 0 ? r.p[i].nWords : -1, i >= 0 ? r.p[i].caps : -1);
  return s;
}
int main(int argc, char **argv) {
  FILE *f = fopen(argc > 1 ? argv[1] : "tests/radio/hello_visit.hex", "r"); if (!f) { printf("no file\n"); return 1; }
  uint8_t b[MAX_FRAME + 16]; int n = 0; unsigned v; while (n < MAX_FRAME && fscanf(f, "%2x", &v) == 1) b[n++] = (uint8_t)v; fclose(f);
  Frame fr; const Read rd = readFrame(b, n, fr);
  Radio r; r.begin(ME, 1, 1, 0);
  for (int k = 0; k < 4; k++) { put16(b + O_SEQ, (uint16_t)(0x1234 + k)); r.heard(b, n, AIR, -40, b + O_ID, 0, 1000 + k * 500); }
  const int i = r.find(b + O_ID);
  printf("read %d name %s pairs %d row %d echo %d word %d\n", (int)rd, rd == FR_OK ? fr.name : "?", rd == FR_OK ? fr.npairs : -1, i, i >= 0 ? r.p[i].eMed : 0, i >= 0 ? wSt(Radio::held(r.p[i], ME)) : -1);
  // the parts: the fixed bytes, the file's pairs, the tail (the sections) after them
  const int hlen = b[O_HLEN], plen = b[O_PLEN], np = b[O_NPAIRS], at = hlen + np * plen; if (n < at || !np) { printf("no pair to copy\n"); return 1; }
  const uint8_t *tail = b + at; const int tn = n - at;
  bool same = true;
  for (int want : { 1, 8, 0 }) {
    uint8_t g[MAX_FRAME + 16]; memcpy(g, b, hlen); g[O_NPAIRS] = (uint8_t)want; int k = hlen;
    for (int p = 0; p < want; p++, k += plen) { memcpy(g + k, b + hlen + (p % np) * plen, plen); if (p) g[k + 5] = (uint8_t)(0x10 + p); }   // more doors
    const std::string without = readAs(g, k); memcpy(g + k, tail, tn); const std::string with = readAs(g, k + tn);
    printf("%d pairs, %d bytes: %s\n%d pairs, %d bytes, no section: %s\n", want, k + tn, with.c_str(), want, k, without.c_str());
    same = same && with == without;
  }
  printf("twins %s\n", same ? "same" : "DIFFER");
  return 0;
}
