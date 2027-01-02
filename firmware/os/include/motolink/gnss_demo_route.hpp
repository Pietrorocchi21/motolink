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

  void select_layout(NavigationLayout layout) { tracker_.select(layout); }
  void toggle_layout() {
    tracker_.select(tracker_.layout() == NavigationLayout::arrow ?
                    NavigationLayout::minimap : NavigationLayout::arrow);
  }
  const MapObservation& geometry() const { return geometry_; }

  NavigationFrame update(const Nmea& receiver, uint32_t now) {
    return update_for(receiver, now, demo_itinerary(west_), nullptr);
  }

 private:
  friend class BenchRouteSession;
  void reset_route(uint32_t now) {
    awaiting_route_fix_ = true;
    activated_ms_ = now;
    finish_ = Finish::unknown;
    outside_ = confirmed_outside_ = false;
    geometry_ = {};
    display_ = NavigationPresentation{};
    tracker_.begin_route(++generation_);
    // The tracker rejects cached or same-tick samples until a newer fix.
    tracker_.update(generation_, ++sequence_, 0, {TurnCue::none, 0, now}, true);
  }

  // Loaded routes retain completed turns. Built-in replay remains repeatable.
  struct RouteProgress {
    uint32_t previous_mm = 0, passed_mm = 0;
    void observe(uint32_t position) {
      // Two consecutive unique projections strictly beyond a turn retire it.
      const auto confirmed = position < previous_mm ? position : previous_mm;
      if (confirmed > passed_mm) passed_mm = confirmed;
      previous_mm = position;
    }
  };

  NavigationFrame update_for(const Nmea& receiver, uint32_t now, const DemoItinerary& route, RouteProgress* progress) {
    const auto fix = receiver.navigation(now);
    // A void and a valid RMC can arrive in the same UART batch.
    const auto loss = receiver.latest_explicit_void().sequence;
    if (loss != last_void_) {
      last_void_ = loss;
      current_ = false;  // A void ends the ordering run even if recovery is already buffered.
      outside_ = confirmed_outside_ = false;
      finish_ = Finish::unknown;
    }
    // Order RMC observations only within a fresh run. Dates are YYMMDD:
    // allow the next year (including 99 -> 00) without assigning a century.
    const auto date = receiver.last_date_;
    const bool newer = date == sample_date_ ? receiver.last_utc_ms_ > sample_utc_ms_ :
        date / 10000 == sample_date_ / 10000 ? date > sample_date_ :
        date / 10000 == (sample_date_ / 10000 + 1) % 100;
    const bool resume = !current_ || fix.updated_ms - last_sample_ > freshness_ms;
    // The tracker gates arrows, but off-route evidence is collected before
    // tracker.update(). Exclude cached and activation-tick fixes here too.
    // A sentence begun before publication can finish on the next poll.
    const auto elapsed = receiver.nav_frame_started_ms_ - activated_ms_;
    const bool eligible = !awaiting_route_fix_ || (elapsed && elapsed < 0x80000000u);
    if (fix.valid && eligible && (resume || (fix.updated_ms != last_sample_ && newer))) {
      awaiting_route_fix_ = false;
      if (resume) {
        if (progress) progress->previous_mm = 0;
        outside_ = false;
        finish_ = Finish::unknown;
      }
      // A split RMC ages from its first byte. A new endpoint can replace
      // an expired approach in the same UART poll, before the next draw.
      if (fix.updated_ms - approach_started_ms_ > gnss_fix_max_age_ms) {
        if (progress) progress->previous_mm = 0;
        finish_ = Finish::unknown;
      }
      approach_started_ms_ = receiver.nav_frame_started_ms_;
      sample_date_ = receiver.last_date_;
      sample_utc_ms_ = receiver.last_utc_ms_;
      last_sample_ = fix.updated_ms;
      observe(fix, route, progress);
    }
    if (!fix.valid) {
      geometry_ = {};
      finish_ = Finish::unknown;
      outside_ = confirmed_outside_ = false;
    }
    current_ = fix.valid;
    auto frame = display_.draw(tracker_, current_, now, freshness_ms, true, true);
    // A delayed RMC can refresh receiver activity without refreshing the match.
    if (now - last_sample_ >= freshness_ms) return frame;
    if (confirmed_outside_ && frame.status == NavigationFrameStatus::matching)
      frame.status = NavigationFrameStatus::off_route;
    if ((finish_ == Finish::remaining || finish_ == Finish::approach || finish_ == Finish::closing) &&
        frame.status == NavigationFrameStatus::matching) {
      frame.status = NavigationFrameStatus::final_leg;
      // Keep a positive remainder distinct from arrival, even below one metre.
      frame.final_meters = remaining_mm_ / 1000 + (remaining_mm_ % 1000 != 0);
    }
    if (finish_ == Finish::arrived && frame.status == NavigationFrameStatus::matching)
      frame.status = NavigationFrameStatus::arrived;
    return frame;
  }

  void observe(const Navigation& fix, const DemoItinerary& route, RouteProgress* progress) {
    // Local equirectangular projection. Bound before conversion.
    const auto& points = route.points;
    const auto& chain = route.chain;
    RoutePosition match{false, 0, 0, fix.updated_ms};
    const double north = (fix.latitude - route.latitude) * 111320000;
    const double east = (fix.longitude - route.longitude) * route.east_scale;
    constexpr uint32_t radius = 8000, separation = 3000;
    bool distant = false, loop_end = false;
    if (std::abs(north) <= 100000000 && std::abs(east) <= 100000000) {
      const MapPointMm point{static_cast<int32_t>(std::lround(east)),
                             static_cast<int32_t>(std::lround(north))};
      const auto projection = project_local_route(points, chain, route.count, point, fix.updated_ms, radius, separation);
      match = projection.position;
      // Display only. Never promote an ambiguous position to guidance.
      const auto end = points[route.count - 1];
      if (projection.status == LocalProjectionStatus::ambiguous &&
          (finish_ == Finish::closing || finish_ == Finish::arrived) &&
          point.east == end.east && point.north == end.north &&
          end.east == points[0].east && end.north == points[0].north) {
        loop_end = true;
        // Only the first and last segments may meet here.
        for (std::size_t i = 1; i + 2 < route.count; ++i) {
          const uint32_t local[] = {0, chain[i + 1] - chain[i]};
          if (project_local_route(points + i, local, 2, point, fix.updated_ms,
                                  radius, separation).status != LocalProjectionStatus::too_far) {
            loop_end = false;
            break;
          }
        }
      }
      distant = projection.status == LocalProjectionStatus::too_far;
    }
    confirmed_outside_ = outside_ && distant;
    outside_ = distant;
    // A unique projection may clamp to the endpoint even on the first fix.
    // Require a previous interior observation on this same final segment.
    Finish next = loop_end ? Finish::arrived : Finish::unknown;
    if (match.confirmed && match.segment + 2 == route.count) {
      const auto length = chain[match.segment + 1] - chain[match.segment];
      if (match.offset_mm > 0 && match.offset_mm < length) {
        const auto remaining = length - match.offset_mm;
        // Two unique interior fixes. The last step to the seam must fit
        // both the existing projection radius and the observed advance.
        const bool progressing = (finish_ == Finish::approach || finish_ == Finish::closing) &&
            remaining_mm_ <= radius && remaining * 2 <= remaining_mm_;
        next = progressing ? Finish::closing : Finish::approach;
        remaining_mm_ = remaining;
      }
      if (match.offset_mm == length && finish_ != Finish::unknown && finish_ != Finish::remaining) next = Finish::arrived;
    }
    auto vertex = static_cast<uint32_t>(match.segment + 1);
    while (vertex < route.count && route.turns[vertex] == TurnCue::none) ++vertex;
    if (progress) {
      progress->observe(match.confirmed ? chain[match.segment] + match.offset_mm : 0);
      if (vertex < route.count && chain[vertex] < progress->passed_mm) match.confirmed = false;
    }
    const auto turn = vertex < route.count ? route.turns[vertex] : TurnCue::none;
    // After the last cue, show chainage across intermediate shape points.
    // Only the last segment can arm arrival, including at a loop seam.
    if (match.confirmed && turn == TurnCue::none &&
        (match.segment + 2 < route.count || match.offset_mm == 0)) {
      auto prior = match.segment;
      while (prior > 0 && route.turns[prior] == TurnCue::none) --prior;
      if (route.turns[prior] != TurnCue::none) {
        remaining_mm_ = chain[route.count - 1] - chain[match.segment] - match.offset_mm;
        next = Finish::remaining;
      }
    }
    if (turn == TurnCue::none) match.confirmed = false;
    const auto result = apply_local_route_observation(tracker_, generation_, ++sequence_, vertex, chain, route.count, match,
                                  vertex, turn);
    finish_ = result == RouteObservationResult::ignored ? Finish::unknown : next;
    geometry_ = result == RouteObservationResult::updated
        ? MapObservation{generation_, sequence_, vertex, match, chain, points, route.count, vertex}
        : MapObservation{};
  }

  enum class Finish : uint8_t { unknown, remaining, approach, closing, arrived };
  uint32_t remaining_mm_ = 0;
  uint32_t approach_started_ms_ = 0;
  Finish finish_ = Finish::unknown;
  MapObservation geometry_{};
  ManeuverTracker tracker_;
  NavigationPresentation display_;
  uint32_t sequence_ = 0, last_sample_ = 0;
  uint32_t generation_ = 1;
  bool west_ = false;
  static constexpr uint32_t freshness_ms = 3000;
  uint32_t activated_ms_ = 0;
  bool awaiting_route_fix_ = false;
  bool current_ = false;
  uint32_t sample_date_ = 0, sample_utc_ms_ = 0;
  uint32_t last_void_ = 0;
  bool outside_ = false, confirmed_outside_ = false;
};
}  // namespace motolink
