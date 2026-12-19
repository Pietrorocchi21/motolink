#pragma once

#include <cmath>
#include <limits>
#include "motolink/minimap_observation.hpp"

namespace motolink {

enum class LocalProjectionStatus { invalid, too_far, ambiguous, unique };
struct LocalProjection {
  LocalProjectionStatus status;
  RoutePosition position;
};

// Offline, geometric feasibility only. All points use the same local metric
// plane. A unique candidate within this polyline says nothing about adjacent
// roads absent from it, sensor accuracy, direction of travel, or route age.
// Do not feed real GNSS fixes to this prototype as confirmed navigation.
inline LocalProjection project_local_route(const MapPointMm* vertices,
    const uint32_t* chainage_mm, std::size_t count, MapPointMm point,
    uint32_t sampled_ms, uint32_t radius_mm, uint32_t separation_mm) {
  LocalProjection result{LocalProjectionStatus::invalid, {false, 0, 0, sampled_ms}};
  constexpr int32_t bound_mm = 100000000;
  auto in_bounds = [&](MapPointMm p) {
    return p.east >= -bound_mm && p.east <= bound_mm &&
           p.north >= -bound_mm && p.north <= bound_mm;
  };
  if (!vertices || !chainage_mm || count < 2 || count > route_distance_max_vertices ||
      !radius_mm || !separation_mm || chainage_mm[0] != 0 ||
      !in_bounds(point) || !in_bounds(vertices[0])) return result;

  double best = std::numeric_limits<double>::infinity(), second = best, third = best, best_t = 0;
  std::size_t segment = 0, runner_up = 0;
  for (std::size_t i = 0; i + 1 < count; ++i) {
    const auto a = vertices[i], b = vertices[i + 1];
    if (!in_bounds(b) || chainage_mm[i + 1] <= chainage_mm[i]) return result;
    const double dx = double(b.east) - a.east, dy = double(b.north) - a.north;
    const double ux = double(point.east) - a.east, uy = double(point.north) - a.north;
    const double length_sq = dx * dx + dy * dy;
    if (length_sq == 0) return result;
    double t = (ux * dx + uy * dy) / length_sq;
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    const double rx = ux - t * dx, ry = uy - t * dy;
    const double distance_sq = rx * rx + ry * ry;
    if (distance_sq < best) {
      third = second;
      second = best;
      runner_up = segment;
      best = distance_sq;
      best_t = t;
      segment = i;
    } else if (distance_sq < second) {
      third = second;
      second = distance_sq;
      runner_up = i;
    } else if (distance_sq < third) {
      third = distance_sq;
    }
  }

  const double distance = std::sqrt(best);
  // Adjacent forward edges can share one local minimum at their joint.
  // Bound above keeps products and sums within signed 64-bit range.
  const auto single_minimum = [&]() {
    if (segment + 1 != runner_up && runner_up + 1 != segment) return false;
    if (std::sqrt(third) <= distance + separation_mm) return false;
    const auto i = segment < runner_up ? segment : runner_up;
    const auto a = vertices[i], b = vertices[i + 1], c = vertices[i + 2];
    const int64_t x = b.east - a.east, y = b.north - a.north;
    const int64_t u = c.east - b.east, v = c.north - b.north;
    if (x * u + y * v <= 0) return false; // right angle or reversal
    const int64_t px = point.east - b.east, py = point.north - b.north;
    // At least one projection must clamp to B. Otherwise the distance
    // decreases away from B on both sides and the two minima compete.
    return px * x + py * y >= 0 || px * u + py * v <= 0;
  };
  if (distance > radius_mm) {
    result.status = LocalProjectionStatus::too_far;
  } else if (std::sqrt(second) <= distance + separation_mm && !single_minimum()) {
    result.status = LocalProjectionStatus::ambiguous;
  } else {
    result.status = LocalProjectionStatus::unique;
    const auto span = chainage_mm[segment + 1] - chainage_mm[segment];
    // Convert the projected fraction to whole millimeters of route chainage.
    result.position = {true, segment, static_cast<uint32_t>(span * best_t), sampled_ms};
  }
  return result;
}

}  // namespace motolink
