#pragma once

#include <cstddef>
#include <cstring>
#include "motolink/service_interval.hpp"

namespace motolink {

struct ServiceEntry {
  ServiceRecord record{};
  // User's label. No fitment, wear estimate or manufacturer lookup.
  char tire_label[49]{};
};

enum class HistoryInsert { added, duplicate, invalid, same_day_conflict, odometer_conflict, full };

inline bool same_service_scope(ServiceScope a, ServiceScope b) {
  return a.vehicle == b.vehicle && a.kind == b.kind;
}

// User-entered history in memory, not persisted or sent over the wire.
// The caller supplies a known civil day. One entry per day and exact
// scope; different details on that day require explicit reconciliation.
template <std::size_t Capacity>
class ServiceHistory {
 public:
  static_assert(Capacity > 0, "service history must have capacity");

  HistoryInsert add(ServiceRecord record, const char* tire_label = nullptr, std::size_t len = 0) {
    const auto kind = record.scope.kind;
    if (!record.scope.vehicle || !record.day.known ||
        (kind != ServiceKind::oil_change && kind != ServiceKind::front_tire_change &&
         kind != ServiceKind::rear_tire_change)) return HistoryInsert::invalid;

    ServiceEntry entry{};
    if (len >= sizeof(entry.tire_label) || (len && (!tire_label || kind == ServiceKind::oil_change)))
      return HistoryInsert::invalid;
    for (std::size_t i = 0; i < len; ++i) {
      const auto byte = static_cast<unsigned char>(tire_label[i]);
      if (byte < 32 || byte == 127) return HistoryInsert::invalid;
      entry.tire_label[i] = tire_label[i];
    }
    const bool mileage_known = usable_odometer(record.at_service.source);
    if (mileage_known) {
      if (record.at_service.vehicle != record.scope.vehicle) return HistoryInsert::invalid;
    } else {
      if (record.at_service.source != MileageSource::missing || record.at_service.km ||
          (record.at_service.vehicle && record.at_service.vehicle != record.scope.vehicle))
        return HistoryInsert::invalid;
      record.at_service.vehicle = record.scope.vehicle;
    }
    entry.record = record;

    std::size_t pos = count_;
    bool mileage_conflict = false;
    for (std::size_t i = 0; i < count_; ++i) {
      const auto& row = rows_[i];
      const auto& old = row.record;
      const auto day = record.day.ordinal;
      if (pos == count_ && old.day.ordinal > day) pos = i;
      if (old.scope.vehicle != record.scope.vehicle) continue;
      if (old.day.ordinal == day && same_service_scope(old.scope, record.scope)) {
        const auto& a = old.at_service;
        const auto& b = record.at_service;
        return a.source == b.source && a.km == b.km && std::strcmp(row.tire_label, entry.tire_label) == 0
            ? HistoryInsert::duplicate : HistoryInsert::same_day_conflict;
      }
      if (!mileage_known || !usable_odometer(old.at_service.source)) continue;
      const auto km = record.at_service.km;
      // Different interventions on the same day aren't time-ordered.
      if ((old.day.ordinal < day && old.at_service.km > km) ||
          (old.day.ordinal > day && old.at_service.km < km)) mileage_conflict = true;
    }
    if (mileage_conflict) return HistoryInsert::odometer_conflict;
    if (count_ == Capacity) return HistoryInsert::full;
    for (std::size_t i = count_; i > pos; --i) rows_[i] = rows_[i - 1];
    rows_[pos] = entry;
    ++count_;
    return HistoryInsert::added;
  }

  std::size_t count() const { return count_; }

  bool at(std::size_t index, ServiceEntry& entry) const {
    entry = index < count_ ? rows_[index] : ServiceEntry{};
    return index < count_;
  }

  bool latest(ServiceScope scope, ServiceEntry& entry) const {
    for (std::size_t i = count_; i > 0; --i) {
      if (same_service_scope(rows_[i - 1].record.scope, scope)) return at(i - 1, entry);
    }
    entry = ServiceEntry{};
    return false;
  }

 private:
  ServiceEntry rows_[Capacity]{};
  std::size_t count_ = 0;
};

}  // namespace motolink
