#include "motolink/service_interval.hpp"
#include <cassert>
#include <limits>

int main() {
  using namespace motolink;
  const ServiceScope scope{1, ServiceKind::oil_change};
  const ServiceRecord last{scope, {true, 20}, {1, MileageSource::manually_read_odometer, 10000}};
  ServiceInterval interval{scope, IntervalSource::manual, nullptr, 1000, 100};
  Mileage now{1, MileageSource::manually_read_odometer, 10600};
  const auto progress = [&](CivilDay day) { return service_progress(scope, last, interval, day, now); };

  auto report = progress({true, 50});
  assert(report.due == ServiceDue::below_limits && report.distance.percent == 60 &&
         report.time.percent == 30);
  report = progress({false, 0});
  assert(report.due == ServiceDue::unknown && report.distance.percent == 60 &&
         report.time.state == IntervalAxis::missing);
  now.km = 11000;
  report = progress({false, 0});
  assert(report.due == ServiceDue::due && report.distance.percent == 100);

  now.source = MileageSource::recorded_trip_distance;
  report = progress({true, 50});
  assert(report.due == ServiceDue::unknown && report.distance.state == IntervalAxis::unusable_source);
  assert(progress({true, 120}).due == ServiceDue::due);   // Time alone can be due.
  now.source = MileageSource::validated_odometer;
  now.vehicle = 2;
  report = progress({true, 50});
  assert(report.due == ServiceDue::unknown && report.distance.state == IntervalAxis::inconsistent);
  now = {1, MileageSource::manually_read_odometer, 9999};
  report = progress({true, 19});
  assert(report.due == ServiceDue::unknown && report.distance.state == IntervalAxis::inconsistent &&
         report.time.state == IntervalAxis::inconsistent);

  interval.km = 0;
  assert(progress({true, 50}).due == ServiceDue::below_limits);
  interval.days = 0;
  assert(progress({true, 50}).due == ServiceDue::unknown);
  interval.days = 100;
  interval.source = IntervalSource::documented_schedule;
  assert(progress({true, 120}).due == ServiceDue::unknown);
  interval.reference = "SIM ONLY, no manufacturer interval";
  assert(progress({true, 120}).due == ServiceDue::due);
  interval.scope.kind = ServiceKind::front_tire_change;
  assert(progress({true, 120}).due == ServiceDue::scope_mismatch);
  interval.scope = scope;
  interval.scope.vehicle = 2;
  assert(progress({true, 120}).due == ServiceDue::scope_mismatch);

  const auto huge = std::numeric_limits<uint32_t>::max();
  assert(interval_progress(0, huge - 1, huge).percent == 99);
  assert(interval_progress(0, huge, huge).percent == 100);
}
