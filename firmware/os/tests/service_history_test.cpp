#include "motolink/service_history.hpp"
#include <cassert>
#include <cstring>

using namespace motolink;

int main() {
  using Result = HistoryInsert;
  const ServiceScope front{1, ServiceKind::front_tire_change};
  const ServiceScope rear{1, ServiceKind::rear_tire_change};
  const ServiceScope other_rear{2, ServiceKind::rear_tire_change};
  const ServiceScope oil{1, ServiceKind::oil_change};
  const auto manual = MileageSource::manually_read_odometer;
  const auto missing = MileageSource::missing;
  ServiceHistory<6> log;
  ServiceEntry row{};
  assert(!log.latest(front, row));
  assert(log.add({front, {true, 120}, {1, manual, 4000}}, "Road B", 6) == Result::added);
  assert(log.add({rear, {true, 115}, {1, manual, 3500}}, "Tour A", 6) == Result::added);
  assert(log.add({other_rear, {true, 125}, {2, manual, 600}}, "Tour B", 6) == Result::added);
  assert(log.add({front, {true, 101}, {1, manual, 2000}}, "Road A", 6) == Result::added);
  assert(log.add({oil, {true, 118}, {1, manual, 3700}}) == Result::added);
  assert(log.add({front, {true, 120}, {1, manual, 4000}}, "Road B", 6) == Result::duplicate);
  assert(log.add({front, {true, 120}, {1, manual, 4000}}, "Road D", 6) == Result::same_day_conflict);
  assert(log.add({oil, {true, 117}, {1, manual, 3888}}) == Result::odometer_conflict);
  assert(log.add({rear, {true, 112}, {1, manual, 1900}}) == Result::odometer_conflict);
  assert(log.add({oil, {true, 119}, {1, MileageSource::recorded_trip_distance, 3900}}) == Result::invalid);
  assert(log.add({oil, {true, 119}, {2, manual, 3900}}) == Result::invalid);
  assert(log.add({rear, {false, 0}, {1, manual, 3900}}) == Result::invalid);
  assert(log.add({rear, {true, 121}, {1, missing, 123}}) == Result::invalid);
  assert(log.add({rear, {true, 121}, {0, missing, 0}}, "bad\nlabel", 9) == Result::invalid);

  assert(log.count() == 5 && log.at(0, row) && row.record.day.ordinal == 101);
  assert(log.at(2, row) && same_service_scope(row.record.scope, oil));
  assert(log.latest(front, row) && row.record.day.ordinal == 120 &&
         std::strcmp(row.tire_label, "Road B") == 0);
  assert(log.latest(rear, row) && row.record.day.ordinal == 115 &&
         std::strcmp(row.tire_label, "Tour A") == 0);
  assert(log.latest(other_rear, row) && row.record.at_service.km == 600);
  assert(!log.latest({2, ServiceKind::front_tire_change}, row) && !row.record.day.known);

  // The newer intervention has unknown mileage; do not borrow 3500 from
  // an older tire to generate a falsely reassuring interval number.
  assert(log.add({rear, {true, 121}, {0, missing, 0}}, "Tour C", 6) == Result::added);
  assert(log.latest(rear, row) && row.record.at_service.source == missing);
  ServiceInterval interval{rear, IntervalSource::manual, nullptr, 1000, 60};
  auto state = service_progress(rear, row.record, interval, {true, 150}, {1, manual, 4500});
  assert(state.due == ServiceDue::unknown && state.distance.state == IntervalAxis::missing);
  state = service_progress(rear, row.record, interval, {true, 181}, {1, manual, 4500});
  assert(state.due == ServiceDue::due && state.time.state == IntervalAxis::reached);
  assert(log.add({oil, {true, 119}, {1, manual, 3900}}) == Result::full);
  assert(log.add({rear, {true, 121}, {1, missing, 0}}, "Tour C", 6) == Result::duplicate);

  ServiceHistory<2> same_day;
  assert(same_day.add({oil, {true, 120}, {1, manual, 4100}}) == Result::added);
  assert(same_day.add({front, {true, 120}, {1, manual, 4000}}) == Result::added);
  assert(same_day.at(0, row) && same_service_scope(row.record.scope, oil));
}
