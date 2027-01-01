#include <vector>
#include <algorithm>
#include "fake_idf.hpp"
#include "motolink/storage.hpp"
#include "motolink/storage_probe.hpp"
#include "motolink/gnss_storage_probe.hpp"
#include "motolink/gnss_trip_session.hpp"
#include "motolink/gnss_trip_writer.hpp"
#include "motolink/bench_route_import.hpp"
#include "motolink/gnss_demo_route.hpp"
#include <chrono>
#include <future>
#include <thread>
#include <cassert>
#include <cstring>
#include <string>
#include <cerrno>
#include <unistd.h>

static sdmmc_card_t card{};
static int mount_calls, unmount_calls, mount_error, unmount_error;
static int64_t ms;

int esp_vfs_fat_sdmmc_mount(const char* path, sdmmc_host_t*, sdmmc_slot_config_t* slot,
                            esp_vfs_fat_mount_config_t* mount, sdmmc_card_t** out) {
  assert(std::strcmp(path, MOTOLINK_STORAGE_MOUNT_PATH) == 0);
  assert(!mount->format_if_mount_failed && slot->width == 1 && slot->cmd == 13 && slot->d0 == 12);
  ++mount_calls;
  if (mount_error) return mount_error;
  *out = &card;
  return ESP_OK;
}
int esp_vfs_fat_sdcard_unmount(const char*, sdmmc_card_t* in) {
  assert(in == &card);
  ++unmount_calls;
  return unmount_error;
}
static unsigned capacity_queries;
static bool bad_capacity;
int esp_vfs_fat_info(const char*, uint64_t* total, uint64_t* free) {
  ++capacity_queries;
  *total = uint64_t{1} << 34;
  *free = bad_capacity ? *total + 1 : 2048;
  return ESP_OK;
}
int64_t esp_timer_get_time() { return ms * 1000; }
const char* esp_err_to_name(int) { return "test error"; }

static bool fail_append, fail_gnss_append;
static std::promise<void>* gnss_write_entered;
static std::future<void>* gnss_write_continue;
extern "C" size_t __real_fwrite(const void*, size_t, size_t, std::FILE*);
extern "C" size_t __wrap_fwrite(const void* data, size_t size, size_t count, std::FILE* file) {
  if (count == 1 && size == sizeof(motolink::GnssEntry)) {
    if (gnss_write_entered) {
      gnss_write_entered->set_value();
      assert(gnss_write_continue->wait_for(std::chrono::seconds(5)) == std::future_status::ready);
    }
    if (fail_gnss_append) {
      fail_gnss_append = false;
      assert(__real_fwrite(data, 1, size / 2, file) == size / 2);
      errno = EIO;
      return 0;
    }
  }
  if (!fail_append) return __real_fwrite(data, size, count, file);
  fail_append = false;
  assert(count == 1 && size == sizeof(motolink::ImuEntry));
  assert(__real_fwrite(data, 1, size / 2, file) == size / 2);
  errno = EIO;
  return 0; // Part of the record was written, but no complete record.
}

static bool fail_flush;
static unsigned fail_flush_after;
extern "C" int __real_fflush(std::FILE*);
extern "C" int __wrap_fflush(std::FILE* file) {
  if (fail_flush || (fail_flush_after && --fail_flush_after == 0)) {
    fail_flush = false;
    errno = EIO;
    return EOF;
  }
  return __real_fflush(file);
}

static bool fail_media_sync;
static int media_sync_calls;
extern "C" int __real_fsync(int);
extern "C" int __wrap_fsync(int fd) {
  ++media_sync_calls;
  if (!fail_media_sync) return __real_fsync(fd);
  fail_media_sync = false;
  errno = EIO;
  return -1;
}

static bool fail_close, fail_rename;
static int rename_calls, close_calls;
extern "C" int __real_fclose(std::FILE*);
extern "C" int __wrap_fclose(std::FILE* file) {
  ++close_calls;
  const int result = __real_fclose(file);
  if (!fail_close) return result;
  fail_close = false;
  errno = EIO;
  return EOF;  // A failed fclose still consumes the stream.
}
extern "C" int __real_rename(const char*, const char*);
extern "C" int __wrap_rename(const char* from, const char* to) {
  ++rename_calls;
  if (!fail_rename) return __real_rename(from, to);
  fail_rename = false;
  errno = EIO;
  return -1;
}

static bool exists(const char* name) {
  const auto path = std::string(MOTOLINK_STORAGE_MOUNT_PATH) + "/logs/" + name;
  return ::access(path.c_str(), F_OK) == 0;
}

static void send(motolink::Nmea& nmea, const std::string& payload, uint32_t now) {
  unsigned checksum = 0;
  for (unsigned char c : payload) checksum ^= c;
  char suffix[8];
  std::snprintf(suffix, sizeof suffix, "*%02X\r\n", checksum);
  for (char c : "$" + payload + suffix) nmea.feed(c, now);
}

static void test_gnss_snapshot(motolink::Storage& storage) {
  motolink::GnssStorageProbe probe;
  motolink::Nmea receiver;
  uint32_t saved = 99;
  assert(std::strcmp(probe.capture(receiver, storage, 100, saved), "gnss_fix_incomplete") == 0);
  send(receiver, "GPRMC,101530,A,1200.000,S,17900.000,E,20,45.25,131226", 100);
  assert(std::strcmp(probe.capture(receiver, storage, 100, saved), "gnss_fix_incomplete") == 0);
  send(receiver, "GPGGA,101530,1300.000,S,17900.000,E,2,08,0.9,-12.5,M", 103);
  assert(std::strcmp(probe.capture(receiver, storage, 104, saved), "gnss_fix_incomplete") == 0);
  assert(saved == 99 && !exists("gnss_100.part") && !exists("gnss_100.bin"));
  send(receiver, "GPGGA,101530,1200.000,S,17900.000,E,2,08,0.9,-12.5,M", 105);
  assert(saved == 99 && !exists("gnss_100.part") && !exists("gnss_100.bin"));
  ms = 106;
  assert(probe.capture(receiver, storage, 106, saved) == nullptr && saved == 100);
  assert(exists("gnss_100.bin") && !exists("gnss_100.part"));
  send(receiver, "GNRMC,101530.000,A,1200.000,S,17900.000,E,20,45.25,131226", 150);
  assert(std::strcmp(probe.capture(receiver, storage, 150, saved), "gnss_already_attempted") == 0);
  assert(!exists("gnss_150.part") && !exists("gnss_150.bin"));
  assert(std::strcmp(probe.capture(receiver, storage, 3101, saved), "gnss_fix_incomplete") == 0);
  send(receiver, "GPRMC,101534,A,1200.000,S,17900.000,E,0,45.25,131226", 4100);
  send(receiver, "GPGGA,101534,1200.000,S,17900.000,E,1,09,1.1,100,M", 4105);
  ms = 4106;
  fail_rename = true;
  assert(std::strcmp(probe.capture(receiver, storage, 4106, saved), "storage_close_failed") == 0);
  assert(!fail_rename && saved == 100 && !exists("gnss_4100.bin") && exists("gnss_4100.part"));
  assert(std::strcmp(probe.capture(receiver, storage, 4107, saved), "gnss_already_attempted") == 0);
  send(receiver, "GPRMC,101535,A,1200.000,S,17900.000,E,0,45.25,131226", 5100);
  send(receiver, "GPGGA,101535,1200.000,S,17900.000,E,1,09,1.1,100,M", 5105);
  ms = 5106;
  assert(probe.capture(receiver, storage, 5106, saved) == nullptr && saved == 5100);
  assert(exists("gnss_5100.bin") && !exists("gnss_5100.part") && exists("gnss_4100.part"));
}

static void test_gnss_trip(motolink::Storage& storage) {
  using namespace motolink;
  using Session = GnssTripSession<2>;
  using State = Session::State;
  using Stop = Session::Stop;
  using Offer = Session::Offer;
  Session trip(storage);
  Nmea receiver;
  const auto observe = [&](const Nmea& input, uint32_t at) {
    return trip.offer(input, at) == Offer::queued && trip.write_next();
  };
  auto fix = [&](const char* utc, uint32_t at, const char* knots) {
    send(receiver, std::string("GPRMC,") + utc + ",A,1200.000,S,17900.000,E," +
        knots + ",45.25,141226", at);
    send(receiver, std::string("GPGGA,") + utc + ",1200.000,S,17900.000,E,1,09,1.1,100,M", at);
  };
  fix("101600", 7990, "0");
  assert(!observe(receiver, 7990) && trip.stop() == Stop::not_started);
  assert(trip.start(7995) && !trip.start(7996));
  assert(!observe(receiver, 7996) && trip.state() == State::waiting);
  assert(trip.stop() == Stop::empty && !exists("gnss_7995.part") && !exists("gnss_7995.bin"));
  assert(trip.start(8000));
  send(receiver, "GPRMC,101601,A,1200.000,S,17900.000,E,0,45.25,141226", 8010);
  assert(!observe(receiver, 8010) && !exists("gnss_8000.part"));
  send(receiver, "GPGGA,101601,1200.000,S,17900.000,E,1,09,1.1,100,M", 8015);
  assert(observe(receiver, 8015) && trip.state() == State::recording);
  assert(exists("gnss_8000.part") && !exists("gnss_8000.bin"));
  assert(!observe(receiver, 8016));
  send(receiver, "GPRMC,101602,V,,,,,,,141226", 8100);
  assert(!receiver.navigation(8100).valid && !observe(receiver, 8100));
  fix("101603", 9000, "10");
  assert(observe(receiver, 9000) && !observe(receiver, 9001));
  assert(!observe(receiver, 12000));  // Expiry, not a third record.
  ms = 12001;
  assert(trip.stop() == Stop::saved && trip.state() == State::idle);
  assert(exists("gnss_8000.bin") && !exists("gnss_8000.part"));
  assert(!observe(receiver, 12001) && trip.stop() == Stop::not_started);

  assert(trip.start(13000));
  fix("101607", 13010, "20");
  assert(observe(receiver, 13010));
  fail_media_sync = true;
  assert(!storage.sync() && !fail_media_sync);
  fix("101608", 13020, "21");
  assert(!observe(receiver, 13020) && trip.state() == State::failed);
  assert(!trip.start(13020) && trip.stop() == Stop::failed);
  assert(exists("gnss_13000.part") && !exists("gnss_13000.bin"));
  assert(trip.start(13025));
  fix("101609", 13030, "5");
  assert(observe(receiver, 13030));
  ms = 13035;
  fail_rename = true;
  assert(trip.stop() == Stop::failed && !fail_rename && trip.state() == State::idle);
  assert(exists("gnss_13025.part") && !exists("gnss_13025.bin"));
  assert(trip.start(14000));
  fix("101610", 14010, "1");
  assert(trip.offer(receiver, 14010) == Offer::queued);
  fix("101611", 14020, "2");
  assert(trip.offer(receiver, 14020) == Offer::queued);
  assert(trip.offer(receiver, 14021) == Offer::ignored);
  fix("101612", 14030, "3");
  assert(trip.offer(receiver, 14030) == Offer::full);
  assert(trip.state() == State::waiting && !exists("gnss_14000.part"));
  assert(trip.stop() == Stop::draining && !trip.start(14031));
  assert(trip.offer(receiver, 14031) == Offer::ignored);
  ms = 18000;  // Buffered copies survive expiry of the current GPS fix.
  assert(!receiver.navigation(18000).valid);
  assert(trip.write_next() && exists("gnss_14000.part") && !exists("gnss_14000.bin"));
  assert(trip.stop() == Stop::draining);
  assert(trip.write_next() && !trip.write_next());
  assert(trip.stop() == Stop::saved_with_overflow && exists("gnss_14000.bin"));
  assert(!exists("gnss_14000.part"));
  assert(trip.start(18001));
  assert(trip.stop() == Stop::empty && !exists("gnss_18001.part"));
}

static void test_coverage_tracks(motolink::Storage& storage) {
  using namespace motolink;
  using Writer = GnssTripWriter<8>;
  for (uint32_t start : {50000u, 60000u, 70000u, 80000u}) {
    Writer writer(storage);
    Nmea receiver;
    assert(writer.start(start));
    const char* minutes[] = {"000", "006", "", "018", "024"};
    for (int tick = 1; tick <= 5; ++tick) {
      ms = start + tick * 1000;
      // Same return to point one, first delayed, then genuine at midnight.
      const bool midnight = start == 80000;
      const int point = start >= 70000 && tick == 3 ? 1 : tick;
      const auto utc = midnight ? (tick < 3 ? "23595" + std::to_string(tick + 7) :
                                   "00000" + std::to_string(tick - 3)) :
                       tick == 3 && start == 70000 ? "120001.500" : "12000" + std::to_string(point);
      const char* date = midnight ? (tick < 3 ? "311299" : "010100") : "141226";
      if (point == 3) {
        if (start == 50000) continue;
        send(receiver, "GNRMC," + utc + ",V,,,,,,,141226,,,N", ms);
      } else {
        const auto pos = std::string("0000.000,N,00000.") + minutes[point - 1] + ",E";
        send(receiver, "GPRMC," + utc + ",A," + pos + ",1,0," + date, ms);
        send(receiver, "GPGGA," + utc + "," + pos + ",1,09,1.1,100,M", ms);
      }
      assert(writer.offer(receiver, ms) == (tick == 3 && !midnight ? Writer::Offer::ignored : Writer::Offer::queued));
      while (writer.service_one()) {}
    }
    ms = start + 6000;
    assert(writer.request_stop());
    while (writer.service_one()) {}
    Writer::Result result{};
    assert(writer.take_result(result) && result.outcome == Writer::Outcome::saved && !result.dropped);
  }
}

static void test_async_gnss_trip(motolink::Storage& storage) {
  using namespace motolink;
  using Writer = GnssTripWriter<2>;
  using Import = BenchRouteImport<2>;
  using Offer = Writer::Offer;
  using Outcome = Writer::Outcome;
  Writer writer(storage);
  uint16_t scratch[240 * 16];
  Import importer(writer, 240, scratch, 240 * 16);
  Writer::Result result{};
  Nmea receiver;
  const auto fix = [&](const char* utc, uint32_t at, const char* knots) {
    send(receiver, std::string("GPRMC,") + utc + ",A,1200.000,S,17900.000,E," +
        knots + ",45.25,141226", at);
    send(receiver, std::string("GPGGA,") + utc + ",1200.000,S,17900.000,E,1,09,1.1,100,M", at);
    return writer.offer(receiver, at);
  };

  // A clock correction after a void, an observed expiry, or an expiry
  // immediately followed by fresh UART data in that same poll.
  for (uint32_t start : {90000u, 100000u, 110000u}) {
    assert(writer.start(start));
    assert(fix("120000", start + 100, "1") == Offer::queued);
    assert(writer.service_one());
    auto at = start + 200;
    if (start == 90000) {
      send(receiver, "GNRMC,,V,,,,,,,,,,N", at);
    } else {
      at = start + 3100;
      receiver.expire_measurements(at);
      assert(receiver.navigation(at).valid);
      ++at;
      receiver.expire_measurements(at);
    }
    if (start != 110000) assert(writer.offer(receiver, at) == Offer::ignored);
    else assert(fix("110000", at, "2") == Offer::skipped_same_tick);
    while (writer.service_one()) {}
    assert(fix("110001", at + 100, "3") == Offer::queued && writer.service_one());
    ms = at + 200;
    assert(writer.request_stop() && writer.service_one() && writer.take_result(result));
    assert(result.dropped == (start == 110000 ? 1u : 0u));
    assert(result.outcome == (result.dropped ? Outcome::saved_with_drops : Outcome::saved));
  }

  assert(!writer.busy());
  assert(writer.start(20000) && writer.busy() && !writer.service_one());
  assert(!writer.request_read());
  assert(!importer.request(3, TurnCue::left));
  assert(fix("101701", 20001, "1") == Offer::queued);
  std::promise<void> blocked, release;
  auto entered = blocked.get_future();
  auto resume = release.get_future();
  gnss_write_entered = &blocked;
  gnss_write_continue = &resume;
  std::thread consumer([&] { assert(writer.service_one()); });
  assert(entered.wait_for(std::chrono::seconds(5)) == std::future_status::ready);

  assert(!writer.request_read());
  assert(!importer.request(3, TurnCue::left));
  // The actual Storage writer is blocked inside fwrite. Capture and STOP
  // must return before we let it continue; enough pressure fills the queue.
  assert(writer.busy());  // The writer is stalled in file I/O.
  assert(fix("101702", 20002, "2") == Offer::queued);
  assert(fix("101703", 20003, "3") == Offer::queued);
  assert(fix("101704", 20004, "4") == Offer::full);
  assert(writer.offer(receiver, 20004) == Offer::ignored);
  assert(writer.request_stop() && !writer.request_stop() && !writer.start(20005));
  assert(fix("101705", 20005, "5") == Offer::ignored);
  assert(writer.busy());  // STOP requested but writer still stalled.
  assert(!writer.take_result(result) && !exists("gnss_20000.bin"));
  release.set_value();
  consumer.join();
  gnss_write_entered = nullptr;
  gnss_write_continue = nullptr;

  assert(writer.service_one() && writer.service_one());
  assert(!writer.take_result(result) && exists("gnss_20000.part"));
  ms = 20006;
  assert(writer.service_one() && writer.busy());
  assert(writer.take_result(result) && !writer.take_result(result) && !writer.busy());
  assert(result.outcome == Outcome::saved_with_drops && result.dropped == 1 && result.start_ms == 20000);
  assert(exists("gnss_20000.bin") && !exists("gnss_20000.part"));
  // The card survives a restart and a later trip can start at the same uptime.
  storage.end();
  assert(storage.begin(0));
  const auto pending = std::string(MOTOLINK_STORAGE_MOUNT_PATH) + "/logs/gnss_20000_1.part";
  auto* leftover = std::fopen(pending.c_str(), "wb");
  assert(leftover && std::fputs("old", leftover) >= 0 && std::fclose(leftover) == 0);
  Nmea after_restart;
  Writer later(storage);
  assert(later.start(20000));
  send(after_restart, "GPRMC,101701,A,1200.000,S,17900.000,E,21,45.25,141226", 20001);
  send(after_restart, "GPGGA,101701,1200.000,S,17900.000,E,1,09,1.1,100,M", 20001);
  assert(later.offer(after_restart, 20001) == Offer::queued && later.service_one());
  Import while_recording(later, 240, scratch, 240 * 16);
  assert(!while_recording.request(3, TurnCue::left));
  assert(!while_recording.service(MOTOLINK_STORAGE_MOUNT_PATH "/config/demo.gpx"));
  assert(later.request_stop());
  assert(!while_recording.request(3, TurnCue::right));
  ms = 20002;
  assert(later.service_one() && later.take_result(result) && result.outcome == Outcome::saved);


  assert(result.dropped == 0 && std::strcmp(result.file.name, "gnss_20000_2.bin") == 0);
  assert(exists("gnss_20000.bin") && exists("gnss_20000_2.bin") && !exists("gnss_20000_2.part"));
  leftover = std::fopen(pending.c_str(), "rb");
  assert(leftover && std::fgetc(leftover) == 'o' && std::fgetc(leftover) == 'l' &&
         std::fgetc(leftover) == 'd' && std::fgetc(leftover) == EOF && std::fclose(leftover) == 0);

  // The maximum timestamp and two-digit suffix fit both names and paths.
  for (unsigned i = 0; i <= 15; ++i) {
    const auto suffix = i ? "_" + std::to_string(i) : std::string{};
    const auto occupied = std::string(MOTOLINK_STORAGE_MOUNT_PATH) + "/logs/gnss_4294967295" + suffix + ".part";
    if (i == 15) {
      Storage::PublishedLog name;
      assert(storage.create_numbered_log(LogType::gnss, UINT32_MAX) && storage.write_gnss(GnssEntry{}));
      assert(storage.close_log(LogType::gnss, &name));
      assert(std::strcmp(name.name, "gnss_4294967295_15.bin") == 0);
    } else {
      auto* old = std::fopen(occupied.c_str(), "wb");
      assert(old && std::fclose(old) == 0);
    }
  }
  assert(!storage.create_numbered_log(LogType::gnss, UINT32_MAX));
  assert(!exists("gnss_4294967295_16.part"));

  // An SD append error never publishes a partial trace or stalls intake.
  assert(writer.start(21000));
  assert(fix("101706", 21001, "6") == Offer::queued);
  assert(fix("101707", 21002, "7") == Offer::queued);
  fail_gnss_append = true;
  assert(writer.service_one() && !fail_gnss_append && !writer.service_one());
  assert(writer.take_result(result) && result.outcome == Outcome::failed && !result.file.name[0]);
  assert(exists("gnss_21000.part") && !exists("gnss_21000.bin"));

  assert(writer.start(22000) && writer.request_stop() && writer.service_one());
  assert(writer.take_result(result) && result.outcome == Outcome::empty && !result.dropped);
  assert(!exists("gnss_22000.part") && !exists("gnss_22000.bin"));
  assert(writer.start(23000));
  assert(fix("101708", 23001, "8") == Offer::queued && writer.service_one());
  assert(writer.request_stop());
  ms = 23002;
  assert(writer.service_one() && writer.take_result(result) && result.outcome == Outcome::saved);
  assert(exists("gnss_23000.bin") && !exists("gnss_23000.part"));
  assert(writer.start(24000));
  assert(fix("101709", 24001, "9") == Offer::queued && writer.service_one());
  fail_media_sync = true;
  assert(!writer.sync_open_log() && !fail_media_sync);
  assert(writer.take_result(result) && result.outcome == Outcome::failed && !result.file.name[0]);
  assert(exists("gnss_24000.part") && !exists("gnss_24000.bin"));
  // The break between points must survive a full queue without being placed
  // before older pending fixes or allowing recovered fixes to pass it.
  assert(writer.start(25000));
  const auto nofix = [&](const char* utc, uint32_t at) {
    send(receiver, std::string("GNRMC,") + utc + ",V,,,,,,,141226,,,N", at);
    return writer.offer(receiver, at);
  };
  assert(nofix("101710", 25001) == Offer::ignored && !writer.service_one());
  assert(fix("101711", 25002, "10") == Offer::queued);
  assert(fix("101712", 25003, "11") == Offer::queued);
  assert(nofix("101713", 25004) == Offer::ignored);
  assert(nofix("101714", 25005) == Offer::ignored);
  assert(fix("101715", 25006, "12") == Offer::full);
  assert(writer.service_one());
  assert(fix("101716", 25007, "13") == Offer::queued); // The marker no longer consumes this fix slot.
  assert(writer.service_one());
  assert(fix("101717", 25008, "14") == Offer::queued);
  assert(writer.request_stop());
  ms = 25009;
  assert(writer.service_one() && writer.service_one() && writer.service_one() && writer.service_one());
  assert(writer.take_result(result) && result.outcome == Outcome::saved_with_drops && result.dropped == 1);

  // V and complete recovery can carry the same local tick, even if GGA
  // was received in advance. V1 cannot store both in strict time order.
  assert(writer.start(26000));
  assert(fix("101718", 26001, "15") == Offer::queued && writer.service_one());
  send(receiver, "GPGGA,101720,1200.000,S,17900.000,E,1,09,1.1,100,M", 26002);
  send(receiver, "GNRMC,101719,V,,,,,,,141226,,,N", 26002);
  send(receiver, "GPRMC,101720,A,1200.000,S,17900.000,E,16,45.25,141226", 26002);
  assert(receiver.navigation(26002).valid);
  assert(writer.offer(receiver, 26002) == Offer::skipped_same_tick);
  assert(writer.offer(receiver, 26003) == Offer::ignored);
  assert(writer.service_one());
  assert(fix("101721", 26004, "17") == Offer::queued);
  assert(writer.request_stop());
  ms = 26005;
  assert(writer.service_one() && writer.service_one());
  assert(writer.take_result(result) && result.outcome == Outcome::saved_with_drops && result.dropped == 1);

  // RMC V and recovery share a tick, but the matching GGA arrives after
  // the worker has already written the break. Count the lost fix just once.
  assert(writer.start(27000));
  assert(fix("101722", 27001, "18") == Offer::queued && writer.service_one());
  send(receiver, "GNRMC,101723,V,,,,,,,141226,,,N", 27002);
  send(receiver, "GPRMC,101724,A,1200.000,S,17900.000,E,19,45.25,141226", 27002);
  assert(writer.offer(receiver, 27002) == Offer::ignored && writer.service_one());
  send(receiver, "GPGGA,101724,1200.000,S,17900.000,E,1,09,1.1,100,M", 27003);
  GnssEntry eligible{};
  assert(make_gnss_log_entry(receiver, 27003, eligible) && eligible.timestamp_ms == 27002);
  const auto delayed = writer.offer(receiver, 27003);
  assert(writer.offer(receiver, 27004) == Offer::ignored);
  assert(fix("101725", 27005, "20") == Offer::queued && writer.service_one());
  assert(writer.request_stop());
  ms = 27006;
  assert(writer.service_one() && writer.take_result(result));
  assert(delayed == Offer::skipped_same_tick);
  assert(result.outcome == Outcome::saved_with_drops && result.dropped == 1);


}

static void test_route_import(motolink::Storage& storage) {
  using namespace motolink;
  using Import = BenchRouteImport<8>;
  using Result = Import::Result;
  GnssTripWriter<8> writer(storage);
  uint16_t scratch[240 * 16];
  Import importer(writer, 240, scratch, 240 * 16);
  importer.toggle_layout();
  Nmea receiver;
  const char* path = MOTOLINK_STORAGE_MOUNT_PATH "/config/demo.gpx";
  const auto ticket = importer.request(3, TurnCue::left);
  assert(ticket && !importer.request(3, TurnCue::right));
  assert(!writer.start(1));
  std::promise<void> partial, resume;
  auto go = resume.get_future();
  std::thread worker([&] {
    assert(importer.service(path));
    partial.set_value();
    go.wait();
    while (importer.service(path)) {}
  });
  partial.get_future().wait();
  assert(importer.publish(ticket, 10) == Result::reading);
  send(receiver, "GNRMC,120000,A,0000.030,N,00000.000,E,1,0,230324", 20);
  assert(importer.snapshot(receiver, 20).cue.turn == TurnCue::right);
  auto held = importer.acquire();
  while (held.row < 176) {
    assert(importer.complete(held.ticket, true));
    held = importer.acquire();
  }
  const std::vector<uint16_t> frozen(held.pixels, held.pixels + held.words);
  resume.set_value();
  // Observe completion via the writer, without using join as the handoff.
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (importer.poll(ticket) == Result::reading) {
    assert(std::chrono::steady_clock::now() < deadline);
    std::this_thread::yield();
  }
  assert(importer.poll(ticket) == Result::ready);
  assert(importer.publish(ticket, 30) == Result::display_pending);
  assert(!importer.request(3, TurnCue::right));
  assert(!importer.complete(held.ticket + 1, true));
  assert(std::equal(frozen.begin(), frozen.end(), held.pixels));
  assert(importer.complete(held.ticket, true));
  assert(importer.snapshot(receiver, 31).cue.turn == TurnCue::right);
  send(receiver, "GNRMC,120001,A,4500.015,N,01000.000,E,1,0,230324", 40);
  assert(importer.publish(ticket, 40) == Result::published);
  worker.join();
  assert(importer.publish(ticket, 41) == Result::stale);
  assert(importer.snapshot(receiver, 41).cue.turn == TurnCue::none);
  send(receiver, "GNRMC,120002,A,4500.015,N,01000.000,E,1,0,230324", 50);
  auto frame = importer.snapshot(receiver, 50);
  assert(frame.cue.turn == TurnCue::left && frame.cue.meters == 84);
  auto redraw = [&]() {
    std::vector<uint16_t> pixels;
    for (unsigned row = 0; row < 240; row += 16) {
      auto band = importer.acquire();
      assert(band.ticket && band.row == row);
      pixels.insert(pixels.end(), band.pixels, band.pixels + band.words);
      assert(importer.complete(band.ticket, true));
    }
    return pixels;
  };
  const auto reference = redraw();
  assert(std::count(reference.begin(), reference.end(), 0xF79F));
  for (auto name : {"/config/bad.gpx", "/config/missing.gpx"}) {
    auto bad = importer.request(3, TurnCue::right);
    assert(bad && bad != ticket && importer.poll(ticket) == Result::stale);
    std::thread failed([&] {
      std::string file = std::string(MOTOLINK_STORAGE_MOUNT_PATH) + name;
      while (importer.service(file.c_str())) {}
    });
    failed.join();
    assert(importer.publish(bad, 60) == Result::failed && !writer.busy());
    assert(importer.snapshot(receiver, 61).cue.turn == TurnCue::left);
    assert(redraw() == reference);
  }
  // A newer explicit itinerary selection wins even if the old read succeeds.
  const auto late = importer.request(3, TurnCue::right);
  assert(late && importer.service(path));
  assert(importer.publish(late, 62) == Result::reading);
  assert(importer.snapshot(receiver, 62).cue.turn == TurnCue::left);
  importer.handle_button(ButtonEvent::double_click, 63);
  const auto selected = importer.snapshot(receiver, 63).route;
  assert(!importer.request(3, TurnCue::left));
  while (importer.service(path)) {}
  assert(importer.publish(late, 64) == Result::stale);
  assert(importer.snapshot(receiver, 64).route == selected);
  const auto next = importer.request(3, TurnCue::left);
  assert(next && next != late);
  while (importer.service(path)) {}
  assert(importer.publish(next, 65) == Result::published);
  assert(importer.publish(late, 66) == Result::stale);
  std::puts("PASS: SD handoff, blocked display, fresh fix and rejected replacement");
}

static void test_exclusive_read(motolink::Storage& storage) {
  using Writer = motolink::GnssTripWriter<8>;
  Writer writer(storage);
  motolink::Nmea receiver;
  bool complete = false;
  assert(writer.request_read() && writer.busy());
  assert(!writer.start(1) && !writer.request_read());
  std::promise<void> entered, release;
  auto resume = release.get_future();
  std::thread worker([&] {
    assert(writer.service_read_step([&] {
      entered.set_value();
      resume.wait();
      return Writer::ReadStep::more;
    }));
  });
  entered.get_future().wait();
  motolink::GnssDemoRoute demo;
  send(receiver, "GNRMC,120000,A,0000.030,N,00000.000,E,1,0,230324", 50);
  assert(demo.update(receiver, 50).cue.turn == motolink::TurnCue::right);
  send(receiver, "GNRMC,120001,A,4500.015,N,01000.000,E,1,0,230324", 100);
  assert(receiver.navigation(100).valid);
  assert(writer.offer(receiver, 100) == Writer::Offer::ignored);
  assert(!writer.start(100) && !writer.request_stop() && !writer.take_read_result(complete));
  release.set_value();
  worker.join();
  assert(!writer.start(101) && !writer.service_one());
  assert(writer.service_read_step([] { return Writer::ReadStep::complete; }));
  Writer::Result unused{};
  assert(!writer.take_result(unused) && !writer.start(102));
  assert(writer.take_read_result(complete) && complete && !writer.busy());
  assert(writer.start(103) && writer.request_stop());
  assert(!writer.request_read() && writer.service_one());
  assert(!writer.request_read() && writer.take_result(unused));
  assert(writer.request_read());
  assert(writer.service_read_step([] { return Writer::ReadStep::failed; }));
  assert(writer.take_read_result(complete) && !complete && writer.start(104));
  assert(writer.request_stop() && writer.service_one() && writer.take_result(unused));
}

// Test transport only. The device never accepts a filename or reads a GPX.
// Stage at most 1 KiB plus one overflow byte for the small synthetic fixture.
static int read_fixture(motolink::Storage& storage, const char* path) {
  using Writer = motolink::GnssTripWriter<8>;
  using Step = Writer::ReadStep;
  Writer writer(storage);
  std::array<unsigned char, 1025> bytes{};
  size_t used = 0;
  assert(writer.request_read());
  std::thread owner([&] {
    std::FILE* source = nullptr;
    auto read_step = [&] {
      if (!source) source = std::fopen(path, "rb");
      if (!source) return Step::failed;
      const size_t remaining = bytes.size() - used;
      const size_t chunk = remaining < 64 ? remaining : 64;
      const size_t received = std::fread(bytes.data() + used, 1, chunk, source);
      used += received;
      if (received == chunk && used < bytes.size()) return Step::more;
      const bool intact = used < bytes.size() && std::feof(source) && !std::ferror(source);
      return std::fclose(source) == 0 && intact ? Step::complete : Step::failed;
    };
    while (writer.service_read_step(read_step)) {
      assert(!writer.start(100) && !writer.request_read());
    }
  });
  owner.join();
  bool complete = false;
  assert(writer.take_read_result(complete) && !writer.busy());
  if (!complete) return 2;
  return std::fwrite(bytes.data(), 1, used, stdout) == used ? 0 : 3;
}

int main(int argc, char** argv) {
  using namespace motolink;
  Storage storage;
  if (argc == 2) return read_fixture(storage, argv[1]);
  assert(!storage.create_log(LogType::events, 10));
  assert(std::strcmp(write_storage_probe(storage, 25), "storage_not_mounted") == 0);
  mount_error = 1;
  assert(!storage.begin(0) && storage.state() == StorageState::error);
  mount_error = 0;
  assert(storage.begin(0) && storage.begin(1) && mount_calls == 2);
  motolink::Storage::Capacity capacity;
  const auto queries = capacity_queries;
  assert(storage.read_capacity(capacity) && capacity_queries == queries + 1);
  assert(capacity.free == 2048 && capacity.total == (uint64_t{1} << 34));
  bad_capacity = true;
  assert(!storage.read_capacity(capacity) && !capacity.free && !capacity.total);
  bad_capacity = false;
  assert(storage.free_bytes() == 2048 && storage.total_bytes() == UINT32_MAX);
  constexpr char log_path[] = MOTOLINK_STORAGE_MOUNT_PATH "/logs";
  assert(::rmdir(log_path) == 0);
  // A file named logs must not be overwritten. Card inspection stays available.
  auto* obstacle = std::fopen(log_path, "wb");
  assert(obstacle && std::fputs("keep", obstacle) >= 0 && std::fclose(obstacle) == 0);
  assert(std::strcmp(write_storage_probe(storage, 9), "storage_create_failed") == 0);
  assert(storage.is_card_present() && storage.free_bytes() == 2048);
  obstacle = std::fopen(log_path, "rb");
  char content[5]{};
  assert(obstacle && std::fread(content, 1, 4, obstacle) == 4 &&
         std::strcmp(content, "keep") == 0 && std::fclose(obstacle) == 0);
  assert(::unlink(log_path) == 0);
  // Normal creation recreates a missing directory without remounting.
  assert(!storage.create_log(LogType::can, 10));
  assert(storage.create_log(LogType::events, 10));
  assert(exists("evt_10.part") && !exists("evt_10.bin"));
  assert(storage.create_log(LogType::gnss, 10));
  assert(storage.create_log(LogType::imu, 10));
  assert(!storage.create_log(LogType::events, 11));
  ms = 12;
  assert(storage.write_event(EVT_BOOT, 3, 5));
  GnssEntry simulated{};
  simulated.timestamp_ms = 12;
  simulated.latitude_e7 = -123456789;
  simulated.longitude_e7 = 1790000000;
  simulated.speed_kmh_x10 = 125;
  simulated.fix_quality = 1;
  simulated.satellites = 8;
  assert(storage.write_gnss(simulated) && storage.write_imu(ImuEntry{}));
  assert(storage.sync());
  ms = 15;
  assert(storage.close_log(LogType::events));
  assert(!exists("evt_10.part") && exists("evt_10.bin"));
  assert(!storage.write_event(EVT_SHUTDOWN, 0));
  assert(!storage.create_log(LogType::events, 10));
  storage.end();
  assert(storage.state() == StorageState::unmounted && !storage.is_card_present());
  assert(storage.begin(20));
  ms = 26;
  assert(write_storage_probe(storage, 25) == nullptr);
  assert(std::strcmp(write_storage_probe(storage, 25), "storage_create_failed") == 0);
  assert(storage.create_log(LogType::events, 30) && storage.write_event(EVT_BOOT, 3));
  fail_flush = true;
  assert(!storage.sync());
  assert(!storage.write_event(EVT_SHUTDOWN, 0));
  assert(!storage.close_log(LogType::events));
  assert(exists("evt_30.part") && !exists("evt_30.bin"));
  assert(!storage.create_log(LogType::events, 30));
  // If a completed name appears before publication, preserve both files.
  assert(storage.create_log(LogType::events, 35) && storage.write_event(EVT_BOOT, 3));
  const auto collision = std::string(MOTOLINK_STORAGE_MOUNT_PATH) + "/logs/evt_35.bin";
  auto* prior = std::fopen(collision.c_str(), "wb");
  assert(prior && std::fputs("old", prior) >= 0 && std::fclose(prior) == 0);
  assert(!storage.close_log(LogType::events) && exists("evt_35.part"));
  prior = std::fopen(collision.c_str(), "rb");
  assert(prior && std::fgetc(prior) == 'o' && std::fgetc(prior) == 'l' &&
         std::fgetc(prior) == 'd' && std::fgetc(prior) == EOF && std::fclose(prior) == 0);
  // The actual publication path is exercised, not just the preflight collision check.
  ms = 41;
  const auto renames_before_error = rename_calls;
  fail_close = true;
  assert(std::strcmp(write_storage_probe(storage, 40), "storage_close_failed") == 0);
  assert(!fail_close && rename_calls == renames_before_error);
  assert(exists("evt_40.part") && !exists("evt_40.bin"));
  ms = 43;
  fail_rename = true;
  assert(std::strcmp(write_storage_probe(storage, 42), "storage_close_failed") == 0);
  assert(!fail_rename && rename_calls == renames_before_error + 1);
  assert(exists("evt_42.part") && !exists("evt_42.bin"));
  ms = 45;
  assert(write_storage_probe(storage, 44) == nullptr);
  assert(!exists("evt_44.part") && exists("evt_44.bin"));
  assert(exists("evt_40.part") && exists("evt_42.part"));
  // A periodic flush error must release only the failed slot, without a
  // separate close, an unmount, or loss of the next recording type.
  const int mounts_before_sync = mount_calls;
  const int unmounts_before_sync = unmount_calls;
  ms = 50;
  assert(storage.create_log(LogType::gnss, 50) && storage.write_gnss(GnssEntry{}));
  assert(storage.create_log(LogType::events, 50) && storage.write_event(EVT_BOOT, 3));
  fail_flush = true;  // GNSS is flushed first.
  assert(!storage.sync() && !fail_flush);
  assert(exists("gnss_50.part") && !exists("gnss_50.bin"));
  assert(!storage.write_gnss(GnssEntry{}));
  assert(storage.sync());  // The following tick does not retry the failed writer.
  assert(storage.create_log(LogType::gnss, 51) && storage.write_gnss(GnssEntry{}));
  ms = 52;
  assert(storage.write_event(EVT_SHUTDOWN, 0));
  assert(storage.close_log(LogType::gnss) && storage.close_log(LogType::events));
  assert(exists("gnss_51.bin") && exists("evt_50.bin"));
  assert(exists("gnss_50.part") && !exists("gnss_50.bin"));
  assert(storage.is_card_present() && mount_calls == mounts_before_sync &&
         unmount_calls == unmounts_before_sync);
  ms = 60;
  assert(storage.create_log(LogType::imu, 60));
  assert(storage.create_log(LogType::events, 60) && storage.write_event(EVT_BOOT, 3));
  fail_append = true;
  const auto rename_before_write = rename_calls;
  const auto close_before_write = close_calls;
  assert(!storage.write_imu(ImuEntry{}) && !fail_append);
  assert(rename_before_write == rename_calls && close_calls == close_before_write + 1);
  assert(exists("imu_60.part") && !exists("imu_60.bin"));
  assert(!storage.close_log(LogType::imu));  // Failed stream already released.
  assert(storage.create_log(LogType::imu, 61) && storage.write_imu(ImuEntry{})); // No sync first.
  assert(storage.write_event(EVT_SHUTDOWN, 0));
  ms = 62;
  assert(storage.close_log(LogType::imu) && storage.close_log(LogType::events));
  assert(exists("imu_61.bin") && exists("evt_60.bin") && exists("imu_60.part"));
  assert(storage.is_card_present() && mount_calls == mounts_before_sync &&
         unmount_calls == unmounts_before_sync);
  // Data flush succeeds. A failure flushing the rewritten final header must
  // still leave only a pending file, even if fclose subsequently succeeds.
  assert(storage.create_log(LogType::events, 70) && storage.write_event(EVT_BOOT, 3));
  ms = 71;
  const auto renames_before_final_flush = rename_calls;
  const auto closes_before_final_flush = close_calls;
  fail_flush_after = 2;
  assert(!storage.close_log(LogType::events));
  assert(fail_flush_after == 0 && rename_calls == renames_before_final_flush &&
         close_calls == closes_before_final_flush + 1);
  assert(exists("evt_70.part") && !exists("evt_70.bin"));
  ms = 73;
  assert(write_storage_probe(storage, 72) == nullptr);
  assert(exists("evt_72.bin") && exists("evt_70.part"));
  // fflush sends data to the filesystem, but does not check FAT media sync.
  ms = 80;
  assert(storage.create_log(LogType::imu, 80) && storage.write_imu(ImuEntry{}));
  assert(storage.create_log(LogType::events, 80) && storage.write_event(EVT_BOOT, 3));
  fail_media_sync = true; // IMU is first among the two open slots.
  const int sync_before = media_sync_calls;
  const int rename_before_media_sync = rename_calls;
  assert(!storage.sync());
  assert(!fail_media_sync && media_sync_calls == sync_before + 2);
  assert(rename_before_media_sync == rename_calls);
  assert(exists("imu_80.part") && !exists("imu_80.bin"));
  assert(!storage.close_log(LogType::imu));
  ms = 81;
  assert(storage.create_log(LogType::imu, 81) && storage.write_imu(ImuEntry{}));
  assert(storage.write_event(EVT_SHUTDOWN, 0));
  assert(storage.sync() && media_sync_calls == sync_before + 4);
  ms = 82;
  assert(storage.close_log(LogType::imu) && storage.close_log(LogType::events));
  assert(exists("imu_81.bin") && exists("evt_80.bin") && exists("imu_80.part"));
  test_gnss_snapshot(storage);
  test_gnss_trip(storage);
  test_route_import(storage);
  test_exclusive_read(storage);
  test_async_gnss_trip(storage);
  test_coverage_tracks(storage);
  unmount_error = 1;
  const int before_failed_unmount = unmount_calls;
  storage.end();
  assert(storage.state() == StorageState::error && !storage.is_card_present() && unmount_calls == before_failed_unmount + 1);
  assert(!storage.begin(20));
  unmount_error = 0;
  storage.end();
  assert(storage.state() == StorageState::error && unmount_calls == before_failed_unmount + 1);
}
