// How long a host takes to be ready (docs/VISITS.md section 7: READY within the host's PARK_MAX of 20 s after OK).
// For each of his activities he is asked to host at every 0.2 s through it; prints the longest wait from hostOk to
// EV_READY per activity, and "host_ready ok" or "host_ready FAILS" (any wait over LIMIT_MS, or never ready).
//   g++ -O2 -Iinclude tests/host_ready.cpp -lz -o host_ready && ./host_ready [quiet]      (from the repository's top folder)
#include "show.h"
#include "look.h"
#include <cstdio>
#include <cstring>
#include <vector>
int main(int argc, char **argv) {
  const bool quiet = argc > 1 && !strcmp(argv[1], "quiet"); const uint32_t LIMIT_MS = 20000; const int fps = 21;
  static std::vector<uint8_t> d; static pk::View v[1];
  FILE *f = fopen("packs/pack0.bin", "rb"); if (!f) { fprintf(stderr, "can't open packs/pack0.bin\n"); return 1; }
  uint8_t ch[65536]; size_t k; while ((k = fread(ch, 1, sizeof ch, f)) > 0) d.insert(d.end(), ch, ch + k); fclose(f);
  if (const char *e = pk::check(d.data(), (uint32_t)d.size(), v[0])) { fprintf(stderr, "%s\n", e); return 1; }
  if (const char *e = bindAssets(v, 1)) { fprintf(stderr, "%s\n", e); return 1; }
  house::loadExtras(v, 1); house::applyLook();
  int bad = 0; uint32_t worstAll = 0;
  for (int act = 0; act < house::ACT_COUNT; act++) { if (act == house::ACT_BED) continue;       // (in bed he is not asked)
    for (int hide = 0; hide < (act == house::ACT_HIDE ? 3 : 1); hide++) {
      uint32_t worst = 0, worstAt = 0; int n = 0, refused = 0, over = 0, never = 0;
      for (uint32_t ask = 400; ask < 90000; ask += 200) {
        static Show show; show.hs.guestRelease(); show = Show{}; show.gapS = 1000; show.begin(7, 0);
        house::House &h = show.hs; h.minute = 600; h.days = 39; h.hideAt = hide;
        static uint8_t order[4]; order[0] = order[1] = (uint8_t)act; order[2] = order[3] = 5; h.queue = order; h.queueN = 4;
        bool asked = false, done = false; uint32_t okAt = 0;
        for (uint32_t fr = 0; !done; fr++) { const uint32_t now = (uint32_t)((uint64_t)fr * 1000 / fps);
          Show::Ev ev;
          while (show.event(ev)) if (ev.kind == Show::EV_READY) { const uint32_t w = now - okAt; n++; if (w > worst) { worst = w; worstAt = ask; } if (w > LIMIT_MS) over++; done = true; }
          if (!asked && now >= ask) {
            if (h.act != act || h.queueI > 1) break;                                              // that activity is over
            if (show.hostOk(now, 2)) { asked = true; okAt = now; } else if (now > ask + 300) { refused++; break; }
          }
          if (asked && !done && now - okAt > 100000) { never++; break; }
          show.step(now);
        }
      }
      if (!quiet) printf("%-30s%s asked %3d times (refused %3d more): longest wait for READY %5u ms (asked %5u ms in)%s%s\n", house::actName(act),
        act == house::ACT_HIDE ? (hide == 0 ? " chest" : hide == 1 ? " chair" : " tree ") : "      ", n, refused, worst, worstAt, over ? "   OVER 20 s" : "", never ? "   NEVER READY" : "");
      bad += over + never; if (worst > worstAll) worstAll = worst;
    } }
  printf("host_ready %s\n", bad ? "FAILS" : "ok"); if (!quiet) printf("longest wait %u ms\n", worstAll);
  return 0;
}
