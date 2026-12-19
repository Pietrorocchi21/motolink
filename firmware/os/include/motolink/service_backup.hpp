#pragma once

#include "motolink/service_history.hpp"

namespace motolink {

// Private PC snapshot, not an app/wire format. Identity numbers are scoped
// to one existing garage, not VINs and not a migration across garages.
enum class BackupResult { ok, bad_input, unsupported_version, checksum_error, conflict, capacity, no_space };

namespace service_backup_detail {
constexpr uint8_t magic[] = {'O', 'M', 'H', 'S'};
constexpr std::size_t header = 8, fixed_record = 15, footer = 4;
constexpr std::size_t max_records = 64, max_label = 48;
constexpr std::size_t max_bytes = header + max_records * (fixed_record + max_label) + footer;

inline void put32(uint8_t* p, uint32_t v) {
  for (unsigned i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(v >> (8u * i));
}
inline uint32_t get32(const uint8_t* p) {
  uint32_t v = 0;
  for (unsigned i = 0; i < 4; ++i) v |= static_cast<uint32_t>(p[i]) << (8u * i);
  return v;
}
// Detect accidental damage only; this does not authenticate a backup.
inline uint32_t crc32(const uint8_t* p, std::size_t count) {
  uint32_t crc = 0xffffffffu;
  while (count--) {
    crc ^= *p++;
    for (unsigned i = 0; i < 8; ++i)
      crc = (crc >> 1u) ^ ((crc & 1u) ? 0xedb88320u : 0u);
  }
  return ~crc;
}

inline uint8_t kind_code(ServiceKind k) {
  switch (k) {
    case ServiceKind::oil_change: return 1;
    case ServiceKind::front_tire_change: return 2;
    case ServiceKind::rear_tire_change: return 3;
  }
  return 0;
}
inline uint8_t odometer_code(MileageSource s) {
  return s == MileageSource::validated_odometer ? 2 :
         s == MileageSource::manually_read_odometer ? 1 : 0;
}
}  // namespace service_backup_detail

template <std::size_t N>
BackupResult make_service_backup(const ServiceHistory<N>& source, uint8_t* bytes,
                                 std::size_t capacity, std::size_t& written) {
  using namespace service_backup_detail;
  written = 0;
  if (source.count() > max_records) return BackupResult::capacity;
  std::size_t size = header + footer;
  ServiceEntry row{};
  for (std::size_t i = 0; i < source.count(); ++i) {
    source.at(i, row);
    size += fixed_record + std::strlen(row.tire_label);
  }
  if (!bytes || capacity < size) return BackupResult::no_space;

  std::memcpy(bytes, magic, sizeof(magic));
  bytes[4] = 1;
  bytes[5] = static_cast<uint8_t>(source.count());
  bytes[6] = bytes[7] = 0;
  std::size_t pos = header;
  for (std::size_t i = 0; i < source.count(); ++i) {
    source.at(i, row);
    auto* out = bytes + pos;
    put32(out, row.record.scope.vehicle);
    put32(out + 4, row.record.day.ordinal);
    put32(out + 8, row.record.at_service.km);
    out[12] = kind_code(row.record.scope.kind);
    out[13] = odometer_code(row.record.at_service.source);
    const auto len = std::strlen(row.tire_label);
    out[14] = static_cast<uint8_t>(len);
    std::memcpy(out + fixed_record, row.tire_label, len);
    pos += fixed_record + len;
  }
  put32(bytes + pos, crc32(bytes, pos));
  written = size;
  return BackupResult::ok;
}

// Same garage only. Existing entries are never removed. Build privately and
// publish only if every row passes the ordinary history checks.
template <std::size_t N>
BackupResult merge_service_backup(const uint8_t* bytes, std::size_t size,
                                  ServiceHistory<N>& destination) {
  using namespace service_backup_detail;
  if (!bytes || size < header + footer || size > max_bytes ||
      std::memcmp(bytes, magic, sizeof(magic))) return BackupResult::bad_input;
  if (bytes[4] != 1) return BackupResult::unsupported_version;
  if (bytes[6] || bytes[7]) return BackupResult::bad_input;
  const std::size_t count = bytes[5], end = size - footer;
  if (count > max_records || count > N) return BackupResult::capacity;
  if (get32(bytes + end) != crc32(bytes, end)) return BackupResult::checksum_error;

  ServiceHistory<N> merged = destination;
  std::size_t pos = header;
  for (std::size_t i = 0; i < count; ++i) {
    if (end - pos < fixed_record) return BackupResult::bad_input;
    const auto* in = bytes + pos;
    const std::size_t len = in[14];
    if (len > max_label || len > end - pos - fixed_record) return BackupResult::bad_input;
    ServiceKind kind;
    switch (in[12]) {
      case 1: kind = ServiceKind::oil_change; break;
      case 2: kind = ServiceKind::front_tire_change; break;
      case 3: kind = ServiceKind::rear_tire_change; break;
      default: return BackupResult::bad_input;
    }
    MileageSource odometer;
    switch (in[13]) {
      case 0: odometer = MileageSource::missing; break;
      case 1: odometer = MileageSource::manually_read_odometer; break;
      case 2: odometer = MileageSource::validated_odometer; break;
      default: return BackupResult::bad_input;
    }
    const auto vehicle = get32(in);
    const auto result = merged.add({{vehicle, kind}, {true, get32(in + 4)},
        {vehicle, odometer, get32(in + 8)}}, reinterpret_cast<const char*>(in + fixed_record), len);
    if (result == HistoryInsert::full) return BackupResult::capacity;
    if (result == HistoryInsert::invalid) return BackupResult::bad_input;
    if (result != HistoryInsert::added && result != HistoryInsert::duplicate)
      return BackupResult::conflict;
    pos += fixed_record + len;
  }
  if (pos != end) return BackupResult::bad_input;
  destination = merged;
  return BackupResult::ok;
}
}  // namespace motolink
