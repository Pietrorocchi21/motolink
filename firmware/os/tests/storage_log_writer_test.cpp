#include "motolink/storage_log_writer.hpp"
#include <cassert>
#include <cstring>

using namespace motolink;

int main(int argc, char** argv) {
  StorageLogWriter writer;
  EventEntry event{0x01020304, EVT_BOOT, 3, 0x05060708};
  EventEntry second{99, EVT_SHUTDOWN, 2, 0};
  assert(!writer.append(event) && !writer.finish(12));
  assert(!writer.begin(nullptr, LogType::events, 10));

  auto* f = std::tmpfile();
  assert(f);
  assert(!writer.begin(f, LogType::can, 10));
  assert(writer.begin(f, LogType::events, 10));
  assert(!writer.begin(f, LogType::events, 10));
  assert(!writer.append(ImuEntry{}));
  assert(writer.append(event) && writer.append(second) && writer.finish(14));
  assert(!writer.finish(15) && !writer.append(event));
  assert(!writer.begin(f, LogType::events, 10));
  std::rewind(f);
  const uint8_t expected[] = {
    0x4c, 0x54, 0x4f, 0x4d, 1, 0, 12, 0,
    2, 0, 0, 0, 10, 0, 0, 0, 14, 0, 0, 0,
    0x06, 0xb1, 0x97, 0xdf, // CRC verified independently with Python zlib
    4, 3, 2, 1, 1, 0, 3, 0, 8, 7, 6, 5,
    99, 0, 0, 0, 2, 0, 2, 0, 0, 0, 0, 0
  };
  uint8_t actual[sizeof(expected)]{};
  assert(std::fread(actual, 1, sizeof(actual), f) == sizeof(actual));
  assert(std::memcmp(expected, actual, sizeof(actual)) == 0);
  assert(std::fgetc(f) == EOF && std::feof(f));
  assert(std::fclose(f) == 0);

  f = std::tmpfile();
  assert(f && writer.begin(f, LogType::imu, 20) && writer.finish(21));
  std::rewind(f);
  LogHeader empty{};
  assert(std::fread(&empty, sizeof(empty), 1, f) == 1);
  assert(empty.entry_size == 20 && empty.entry_count == 0 && empty.crc32 == 0);
  assert(std::fgetc(f) == EOF && std::fclose(f) == 0);

  // /dev/full accepts opening (and sometimes buffering) but not a commit.
  f = std::fopen("/dev/full", "wb");
  assert(f);
  assert(std::setvbuf(f, nullptr, _IONBF, 0) == 0);
  assert(!writer.begin(f, LogType::gnss, 30));
  std::fclose(f);
  if (argc == 2) {
    // Produce a file from the actual writer for the independent host reader.
    f = std::fopen(argv[1], "wb");
    assert(f && writer.begin(f, LogType::events, 10));
    assert(writer.append(event) && writer.append(second) && writer.finish(14));
    assert(std::fclose(f) == 0);
  }

}
