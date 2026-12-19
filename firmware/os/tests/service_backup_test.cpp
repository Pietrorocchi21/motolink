#include "motolink/service_backup.hpp"
#include <array>
#include <cassert>
#include <fstream>

using namespace motolink;
namespace codec = service_backup_detail;

int main(int argc, char** argv) {
  using B = BackupResult;
  using I = HistoryInsert;
  ServiceHistory<6> source, restored;
  const ServiceScope oil{21, ServiceKind::oil_change}, tire{21, ServiceKind::front_tire_change};
  const ServiceScope other{7, ServiceKind::rear_tire_change};
  const auto manual = MileageSource::manually_read_odometer;
  assert(source.add({tire, {true, 20}, {21, MileageSource::missing, 0}}, "Città", 6) == I::added);
  assert(source.add({oil, {true, 10}, {21, manual, 2100}}) == I::added);
  assert(source.add({other, {true, 40}, {7, MileageSource::validated_odometer, 1000}}) == I::added);
  std::array<uint8_t, codec::max_bytes> snapshot{}, roundtrip{};
  using Bytes = decltype(snapshot);
  std::size_t size = 0, output_size = 0;
  assert(make_service_backup(source, snapshot.data(), snapshot.size(), size) == B::ok);
  assert(size == codec::header + 3 * codec::fixed_record + 6 + codec::footer);
  if (argc == 3 && std::strcmp(argv[1], "save-fixture") == 0) {
    std::ofstream out(argv[2], std::ios::binary);
    out.write(reinterpret_cast<const char*>(snapshot.data()), size);
    out.close();
    return out ? 0 : 2;
  }
  if (argc == 3 && std::strcmp(argv[1], "restore-fixture") == 0) {
    std::ifstream in(argv[2], std::ios::binary);
    std::array<uint8_t, codec::max_bytes + 1> from_disk{};
    in.read(reinterpret_cast<char*>(from_disk.data()), from_disk.size());
    const auto length = static_cast<std::size_t>(in.gcount());
    if (!in.eof() || merge_service_backup(from_disk.data(), length, restored) != B::ok ||
        make_service_backup(restored, roundtrip.data(), roundtrip.size(), output_size) != B::ok ||
        output_size != size || roundtrip != snapshot) return 3;
    return 0;
  }
  assert(argc == 1);
  assert(merge_service_backup(snapshot.data(), size, restored) == B::ok && restored.count() == 3);
  assert(make_service_backup(restored, roundtrip.data(), roundtrip.size(), output_size) == B::ok);
  assert(size == output_size && snapshot == roundtrip);
  assert(merge_service_backup(snapshot.data(), size, restored) == B::ok && restored.count() == 3);
  assert(codec::crc32(reinterpret_cast<const uint8_t*>("123456789"), 9) == 0xcbf43926u);
  Bytes short_out{};
  short_out.fill(0x7f);
  auto original = short_out;
  assert(make_service_backup(source, short_out.data(), size - 1, output_size) == B::no_space);
  assert(short_out == original && output_size == 0);

  // The target already has a later record, unrelated to the backup.
  ServiceHistory<6> target;
  assert(target.add({other, {true, 50}, {7, manual, 1400}}) == I::added);
  ServiceEntry row{};
  auto intact = [&] {
    assert(target.count() == 1 && target.latest(other, row) && row.record.at_service.km == 1400);
  };
  for (std::size_t cut = 0; cut < size; ++cut) {
    assert(merge_service_backup(snapshot.data(), cut, target) != B::ok);
    intact();
  }
  auto rewrite_crc = [&](Bytes& altered) {
    codec::put32(altered.data() + size - 4, codec::crc32(altered.data(), size - 4));
  };
  auto changed = snapshot;
  const auto second = codec::header + codec::fixed_record;
  changed[second + 14] = 49;
  assert(merge_service_backup(changed.data(), size, target) == B::checksum_error);
  rewrite_crc(changed);
  assert(merge_service_backup(changed.data(), size, target) == B::bad_input);
  intact();
  changed = snapshot;
  changed[second + 13] = 3;  // A non-odometer source is not allowed.
  rewrite_crc(changed);
  assert(merge_service_backup(changed.data(), size, target) == B::bad_input);
  intact();
  changed = snapshot;
  changed[4] = 2;
  rewrite_crc(changed);
  assert(merge_service_backup(changed.data(), size, target) == B::unsupported_version);
  intact();
  changed = snapshot;
  changed[5] = 2;  // Correct CRC, but an extra record is still trailing.
  rewrite_crc(changed);
  assert(merge_service_backup(changed.data(), size, target) == B::bad_input);
  intact();
  assert(merge_service_backup(snapshot.data(), size, target) == B::ok && target.count() == 4);
  assert(target.latest(other, row) && row.record.day.ordinal == 50);

  ServiceHistory<3> tight;
  assert(tight.add({other, {true, 50}, {7, manual, 1400}}) == I::added);
  assert(merge_service_backup(snapshot.data(), size, tight) == B::capacity && tight.count() == 1);
  ServiceHistory<6> conflict;
  assert(conflict.add({other, {true, 40}, {7, manual, 1400}}) == I::added);
  assert(merge_service_backup(snapshot.data(), size, conflict) == B::conflict && conflict.count() == 1);
  assert(!conflict.latest(oil, row));
  ServiceHistory<6> empty;
  assert(make_service_backup(empty, roundtrip.data(), roundtrip.size(), output_size) == B::ok);
  assert(merge_service_backup(roundtrip.data(), output_size, target) == B::ok && target.count() == 4);
}
