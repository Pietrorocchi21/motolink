#pragma once
#include "motolink/gnss_demo_itineraries.hpp"
#include "motolink/local_route_observation.hpp"
#include "motolink/local_route_projection.hpp"
#include "motolink/navigation_presentation.hpp"
#include "motolink/nmea.hpp"
#include "motolink/status.hpp"

namespace motolink {
// Bench only. Local routes.
// Geometric uniqueness here is not a real-world road or heading match.
class GnssDemoRoute {
 public:
  GnssDemoRoute() { tracker_.begin_route(generation_); }

  void switch_itinerary(uint32_t now) {
    west_ = !west_;
    reset_route(now);
  }

  void handle_button(ButtonEvent event, uint32_t now) {
    if (event == ButtonEvent::short_press) toggle_layout();
    if (event == ButtonEvent::double_click) switch_itinerary(now);
  }

  void toggle_layout() {
    tracker_.select(tracker_.layout() == NavigationLayout::arrow ?
                    NavigationLayout::minimap : NavigationLayout::arrow);
  }
  const MapObservation& geometry() const { return geometry_; }

  NavigationFrame update(const Nmea& receiver, uint32_t now) {
    return update_for(receiver, now, demo_itinerary(west_));
  }

 private:
  friend class BenchRouteSession;
  void reset_route(uint32_t now) {
    finish_ = Finish::unknown;
    outside_ = confirmed_outside_ = false;
    geometry_ = {};
    display_ = NavigationPresentation{};
    tracker_.begin_route(++generation_);
    // The tracker rejects cached or same-tick samples until a newer fix.
    tracker_.update(generation_, ++sequence_, 0, {TurnCue::none, 0, now}, true);
  }

  NavigationFrame update_for(const Nmea& receiver, uint32_t now, const DemoItinerary& route) {
    const auto fix = receiver.navigation(now);
    if (fix.valid && (!current_ || fix.updated_ms != last_sample_)) {
      // Require two distinct, consecutive distant fixes within GNSS freshness.
      if (!current_ || fix.updated_ms - last_sample_ > freshness_ms) {
        outside_ = false;
        finish_ = Finish::unknown;
      }
      last_sample_ = fix.updated_ms;
      observe(fix, route);
    }
    if (!fix.valid) {
      geometry_ = {};
      finish_ = Finish::unknown;
      outside_ = confirmed_outside_ = false;
    }
    current_ = fix.valid;
    auto frame = display_.draw(tracker_, current_, now, freshness_ms, true, true);
    if (confirmed_outside_ && frame.status == NavigationFrameStatus::matching)
      frame.status = NavigationFrameStatus::off_route;
    if (finish_ == Finish::arrived && frame.status == NavigationFrameStatus::matching)
      frame.status = NavigationFrameStatus::arrived;
    return frame;
  }

  void observe(const Navigation& fix, const DemoItinerary& route) {
    // Local equirectangular projection. Bound before conversion.
    const auto& points = route.points;
    const auto& chain = route.chain;
    RoutePosition match{false, 0, 0, fix.updated_ms};
    const double north = (fix.latitude - route.latitude) * 111320000;
    const double east = (fix.longitude - route.longitude) * route.east_scale;
    bool distant = false;
    if (std::abs(north) <= 100000000 && std::abs(east) <= 100000000) {
      const MapPointMm point{static_cast<int32_t>(std::lround(east)),
                             static_cast<int32_t>(std::lround(north))};
      const auto projection = project_local_route(points, chain, route.count, point, fix.updated_ms, 8000, 3000);
      match = projection.position;
      distant = projection.status == LocalProjectionStatus::too_far;
    }
    confirmed_outside_ = outside_ && distant;
    outside_ = distant;
    // A unique projection may clamp to the endpoint even on the first fix.
    // Require a previous interior observation on this same final segment.
    Finish next = Finish::unknown;
    if (match.confirmed && match.segment + 2 == route.count) {
      const auto length = chain[match.segment + 1] - chain[match.segment];
      if (match.offset_mm > 0 && match.offset_mm < length) next = Finish::approach;
      if (match.offset_mm == length && finish_ != Finish::unknown) next = Finish::arrived;
    }
    auto vertex = static_cast<uint32_t>(match.segment + 1);
    while (vertex < route.count && route.turns[vertex] == TurnCue::none) ++vertex;
    const auto turn = vertex < route.count ? route.turns[vertex] : TurnCue::none;
    if (turn == TurnCue::none) match.confirmed = false;
    const auto result = apply_local_route_observation(tracker_, generation_, ++sequence_, vertex, chain, route.count, match,
                                  vertex, turn);
    finish_ = result == RouteObservationResult::ignored ? Finish::unknown : next;
    geometry_ = result == RouteObservationResult::updated
        ? MapObservation{generation_, sequence_, vertex, match, chain, points, route.count, vertex}
        : MapObservation{};
  }

  enum class Finish : uint8_t { unknown, approach, arrived };
  Finish finish_ = Finish::unknown;
  MapObservation geometry_{};
  ManeuverTracker tracker_;
  NavigationPresentation display_;
  uint32_t sequence_ = 0, last_sample_ = 0;
  uint32_t generation_ = 1;
  bool west_ = false;
  static constexpr uint32_t freshness_ms = 3000;
  bool current_ = false;
  bool outside_ = false, confirmed_outside_ = false;
};
}  // namespace motolink
