#include "motolink/trip_badge.hpp"
#include <cassert>
#include <initializer_list>
#include <cstring>

int main() {
  using motolink::TripBadge;
  TripBadge queried;
  for (const auto end : {TripBadge::End::failed, TripBadge::End::saved}) {
    queried.start();
    assert(!std::strcmp(queried.current(true), "waiting"));
    queried.accepted();
    assert(!std::strcmp(queried.current(false), "gps_gap"));
    queried.stop();
    assert(!std::strcmp(queried.current(true), "saving"));
    queried.finish(end, 42);
    const auto expected = end == TripBadge::End::saved ? "saved" : "failed";
    assert(!std::strcmp(queried.current(true), expected));
    assert(!std::strcmp(queried.current(false), expected));
  }
  TripBadge badge;
  auto at = [&](uint32_t t, bool gps, const char* key) {
    assert(std::strcmp(badge.key(t, gps), key) == 0);
  };
  at(0, false, "idle");
  badge.start();
  at(1, true, "waiting");  // Not yet accepted by the recorder.
  badge.accepted();
  at(2, true, "recording");
  at(3, false, "gps_gap");
  at(4, true, "recording");
  badge.stop();
  at(10000, false, "saving");  // No timeout can turn this into “saved”.
  badge.finish(TripBadge::End::incomplete, 11000);
  at(18999, true, "incomplete");
  at(19000, true, "idle");
  badge.start();
  badge.finish(TripBadge::End::failed, 0xffffff00u);
  at(7743, true, "failed");
  at(7744, true, "idle");
  badge.finish(TripBadge::End::saved, 100000);
  at(103999, true, "saved");
  at(104000, true, "idle");
  badge.finish(TripBadge::End::empty, 105000);
  at(105010, false, "empty");
  badge.start();
  at(105011, false, "waiting");
}
