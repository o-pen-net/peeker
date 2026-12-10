// Visits: the visit engine (visit.h) joined to the house (show.h). Shared by the board (src/main.cpp), the simulator
// (tools/sim.cpp, the two-house mode) and the tests (tests/visit_test.cpp). What differs between them (where the
// record is kept, how much memory there is) is left to a subclass.
#pragma once
#include "show.h"
#include "visit.h"

namespace visit {
static_assert((int)EV_PARKED == (int)Show::EV_PARKED && (int)EV_COMMIT == (int)Show::EV_COMMIT && (int)EV_HOME == (int)Show::EV_HOME &&
              (int)EV_READY == (int)Show::EV_READY && (int)EV_SHUT == (int)Show::EV_SHUT && (int)EV_GUEST_UP == (int)Show::EV_GUEST_UP &&
              (int)EV_RELEASED == (int)Show::EV_RELEASED, "the engine's events are the house's (show.h)");
static_assert(HOST_WALK == (uint32_t)(house::VISIT_COME_MS + house::VISIT_DOWN_MS) && TRAVEL == (uint32_t)house::TRAVEL_MS, "the engine's times are the house's (script.h)");
static_assert(RELEASE_MAX >= (uint32_t)(house::VISIT_COME_MS + house::VISIT_DOWN_MS + 100), "a recalled guest is out of view within RELEASE_MAX");
static_assert(RECALL_WAIT + (uint32_t)house::DOOR_SEQ_MS > HOST_SILENT + RELEASE_MAX + BUILD_MAX, "S3");


struct ShowPort : Port {
  Show &s;
  explicit ShowPort(Show &sh) : s(sh) {}
  bool busy() override { return s.trip != Show::T_NONE; }
  bool tripPark(uint32_t now) override { return s.tripPark(now); }
  bool tripGo(uint32_t now) override { return s.tripGo(now); }
  bool tripAbort(uint32_t now) override { return s.tripAbort(now); }
  bool tripHome(uint32_t now, uint32_t at) override { return s.tripHome(now, at); }
  bool hostOk(uint32_t now, uint8_t outfit, uint32_t seed) override { return s.hostOk(now, outfit, seed); }
  bool hostArrive(uint32_t now, uint32_t at) override { return s.hostArrive(now, at); }
  bool hostUp(uint32_t now, bool withGuest) override { return s.hostUp(now, withGuest); }
  bool hostSeeOff(uint32_t now) override { return s.hostSeeOff(now); }
  bool hostRecall(uint32_t now) override { return s.hostRecall(now); }
  void hostDrop(uint32_t now) override { s.hostDrop(now); }
  bool hostAbort(uint32_t now) override { return s.hostAbort(now); }
  int minute() override { return s.hs.minute; }
  int bedMin() override { return s.hs.bedMin; }
};
// one pass: the house's events go to the engine, then the engine's step. True: my hello changed, send it at once
inline bool pump(Engine &e, radio::Radio &r, Show &s, Port &p, uint32_t now) {
  Show::Ev ev; while (s.event(ev)) e.event(ev.kind, ev.at, now, p);
  return e.step(now, r, p);
}
}  // namespace visit
