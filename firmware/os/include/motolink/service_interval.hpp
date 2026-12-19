#pragma once
#include <cstdint>

namespace motolink {

enum class ServiceKind { oil_change, front_tire_change, rear_tire_change };
enum class IntervalSource { unspecified, manual, documented_schedule };
enum class MileageSource { missing, manually_read_odometer, validated_odometer, recorded_trip_distance };

struct ServiceScope {
  uint32_t vehicle;
  ServiceKind kind;
};
struct CivilDay {
  bool known;
  // Calendar days from a common fixed epoch, not uptime or local time of day.
  uint32_t ordinal;
};
struct Mileage {
  uint32_t vehicle;
  MileageSource source;
  uint32_t km;
};
struct ServiceRecord {
  ServiceScope scope;
  CivilDay day;
  Mileage at_service;
};
struct ServiceInterval {
  ServiceScope scope;
  IntervalSource source;
  const char* reference;  // Required if attributed to a documented schedule.
  uint32_t km;  // Zero means not configured, not “due immediately”.
  uint32_t days;
};

enum class IntervalAxis { not_configured, missing, unusable_source, inconsistent, below_limit, reached };
enum class ServiceDue { unknown, below_limits, due, scope_mismatch };

struct IntervalProgress {
  IntervalAxis state;
  uint32_t elapsed;
  uint8_t percent;  // Valid only for below_limit/reached; capped at 100.
};
struct ServiceProgress {
  ServiceDue due;
  IntervalProgress distance;
  IntervalProgress time;
};

inline IntervalProgress interval_progress(IntervalAxis state) {
  return {state, 0, 0};
}

inline IntervalProgress interval_progress(uint32_t from, uint32_t to, uint32_t limit) {
  if (!limit) return interval_progress(IntervalAxis::not_configured);
  if (to < from) return interval_progress(IntervalAxis::inconsistent);
  const uint32_t elapsed = to - from;
  if (elapsed >= limit) return {IntervalAxis::reached, elapsed, 100};
  return {IntervalAxis::below_limit, elapsed, static_cast<uint8_t>(uint64_t{elapsed} * 100 / limit)};
}

inline bool usable_odometer(MileageSource source) {
  return source == MileageSource::manually_read_odometer ||
         source == MileageSource::validated_odometer;
}

inline IntervalProgress distance_progress(uint32_t vehicle, Mileage from, Mileage to, uint32_t limit) {
  if (!limit) return interval_progress(IntervalAxis::not_configured);
  if (from.source == MileageSource::missing || to.source == MileageSource::missing)
    return interval_progress(IntervalAxis::missing);
  if (from.vehicle != vehicle || to.vehicle != vehicle)
    return interval_progress(IntervalAxis::inconsistent);
  if (!usable_odometer(from.source) || !usable_odometer(to.source))
    return interval_progress(IntervalAxis::unusable_source);
  return interval_progress(from.km, to.km, limit);
}

inline ServiceProgress service_progress(ServiceScope selected, const ServiceRecord& last,
                                        const ServiceInterval& interval, CivilDay today, Mileage current) {
  const auto missing = interval_progress(IntervalAxis::missing);
  if (!selected.vehicle || last.scope.vehicle != selected.vehicle || interval.scope.vehicle != selected.vehicle ||
      last.scope.kind != selected.kind || interval.scope.kind != selected.kind)
    return {ServiceDue::scope_mismatch, missing, missing};
  const auto by_hand = interval.source == IntervalSource::manual;
  const auto cited = interval.source == IntervalSource::documented_schedule &&
                     interval.reference && interval.reference[0];
  if (!by_hand && !cited) return {ServiceDue::unknown, missing, missing};
  const auto distance = distance_progress(selected.vehicle, last.at_service, current, interval.km);
  const auto time = !interval.days ? interval_progress(IntervalAxis::not_configured)
      : last.day.known && today.known ? interval_progress(last.day.ordinal, today.ordinal, interval.days)
      : missing;
  if (distance.state == IntervalAxis::reached || time.state == IntervalAxis::reached)
    return {ServiceDue::due, distance, time};
  const bool all_known =
      (distance.state == IntervalAxis::below_limit || distance.state == IntervalAxis::not_configured) &&
      (time.state == IntervalAxis::below_limit || time.state == IntervalAxis::not_configured);
  return {all_known && (interval.km || interval.days) ? ServiceDue::below_limits : ServiceDue::unknown,
          distance, time};
}
// This model tracks configured service intervals, not component condition.
}  // namespace motolink
