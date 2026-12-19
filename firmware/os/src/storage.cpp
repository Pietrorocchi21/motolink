#include "motolink/storage.hpp"
#include "motolink/board_bus_pins.hpp"
#include "esp_vfs_fat.h"
#include "driver/sdmmc_host.h"
#include "sdmmc_cmd.h"
#include "esp_log.h"
#include "esp_timer.h"
#include <fcntl.h>
#include <cerrno>
#include <unistd.h>
#include <initializer_list>
#include <cstdio>
#include <sys/stat.h>

namespace motolink {

static constexpr char tag[] = "storage";
static sdmmc_card_t* card = nullptr;
#ifndef MOTOLINK_STORAGE_MOUNT_PATH
#define MOTOLINK_STORAGE_MOUNT_PATH "/sdcard"
#endif
static constexpr char mount_path[] = MOTOLINK_STORAGE_MOUNT_PATH;

static uint32_t uptime_ms() {
  return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

bool Storage::begin(uint32_t now_ms) {
  (void)now_ms;
  if (requires_reboot_) return false;
  if (initialized_) return state_ == StorageState::mounted;
  state_ = StorageState::mounting;
  card_present_ = false;

  sdmmc_host_t host = SDMMC_HOST_DEFAULT();
  host.slot = 0;

  sdmmc_slot_config_t slot_config = SDMMC_SLOT_CONFIG_DEFAULT();
  slot_config.width = 1;
  slot_config.clk = static_cast<gpio_num_t>(board_bus_pins::sd_clk);
  slot_config.cmd = static_cast<gpio_num_t>(board_bus_pins::sd_cmd);
  slot_config.d0 = static_cast<gpio_num_t>(board_bus_pins::sd_d0);
  slot_config.d1 = GPIO_NUM_NC;
  slot_config.d2 = GPIO_NUM_NC;
  slot_config.d3 = GPIO_NUM_NC;
  slot_config.cd = GPIO_NUM_NC;
  slot_config.wp = GPIO_NUM_NC;

  esp_vfs_fat_mount_config_t mount_config = {};
  mount_config.format_if_mount_failed = false;
  mount_config.max_files = 5;
  mount_config.allocation_unit_size = 16 * 1024;

  esp_err_t err = esp_vfs_fat_sdmmc_mount(mount_path, &host, &slot_config, &mount_config, &card);
  if (err != ESP_OK) {
    ESP_LOGE(tag, "Failed to mount SD card: %s", esp_err_to_name(err));
    state_ = StorageState::error;
    return false;
  }

  card_present_ = true;
  state_ = StorageState::mounted;
  initialized_ = true;

  mkdir(MOTOLINK_STORAGE_MOUNT_PATH "/logs", 0755);
  mkdir(MOTOLINK_STORAGE_MOUNT_PATH "/config", 0755);
  mkdir(MOTOLINK_STORAGE_MOUNT_PATH "/firmware", 0755);

  ESP_LOGI(tag, "SD card mounted, size: %llu MB", (unsigned long long)card->csd.capacity * 512 / (1024 * 1024));
  return true;
}

void Storage::end() {
  if (!initialized_) return;
  for (auto type : {LogType::gnss, LogType::imu, LogType::events}) {
    if (slot(type)->file && !close_log(type)) ESP_LOGE(tag, "Failed to finalize log");
  }
  const auto error = esp_vfs_fat_sdcard_unmount(mount_path, card);
  // ESP-IDF may already have released the card even if path unregister fails.
  // Never reuse the handle or remount after an ambiguous failure.
  card = nullptr;
  initialized_ = false;
  card_present_ = false;
  requires_reboot_ = error != ESP_OK;
  state_ = requires_reboot_ ? StorageState::error : StorageState::unmounted;
  if (requires_reboot_) ESP_LOGE(tag, "Failed to unmount SD card; reboot required");
}

Storage::Slot* Storage::slot(LogType type) {
  switch (type) {
    case LogType::gnss: return &gnss_log_;
    case LogType::imu: return &imu_log_;
    case LogType::events: return &event_log_;
    default: return nullptr;
  }
}

using LogPath = char[sizeof(mount_path) + 32];

static bool make_log_name(Storage::PublishedLog& name, LogType type, uint32_t start_ms,
                          unsigned suffix, const char* extension) {
  const char* prefix = type == LogType::gnss ? "gnss" : type == LogType::imu ? "imu" : "evt";
  const auto stamp = static_cast<unsigned long>(start_ms);
  const int len = suffix ?
      std::snprintf(name.name, sizeof(name.name), "%s_%lu_%u.%s", prefix, stamp, suffix, extension) :
      std::snprintf(name.name, sizeof(name.name), "%s_%lu.%s", prefix, stamp, extension);
  return len >= 0 && static_cast<size_t>(len) < sizeof(name.name);
}

static bool make_path(LogPath& path, const Storage::PublishedLog& name) {
  const int len = std::snprintf(path, sizeof(path), "%s/logs/%s", mount_path, name.name);
  return len >= 0 && static_cast<size_t>(len) < sizeof(path);
}

// A readable mount does not imply the recordings directory is usable.
static bool ensure_log_directory() {
  constexpr char path[] = MOTOLINK_STORAGE_MOUNT_PATH "/logs";
  if (::mkdir(path, 0755) == 0) return true;
  if (errno != EEXIST) return false;
  struct stat entry {};
  return ::stat(path, &entry) == 0 && S_ISDIR(entry.st_mode);
}

bool Storage::create_log(LogType type, uint32_t now_ms) {
  return create_log_impl(type, now_ms, 0);
}

bool Storage::create_numbered_log(LogType type, uint32_t now_ms) {
  return create_log_impl(type, now_ms, 15);
}

bool Storage::create_log_impl(LogType type, uint32_t now_ms, unsigned max_suffix) {
  auto* log = slot(type);
  if (state_ != StorageState::mounted || !log || log->file) return false;
  if (!ensure_log_directory()) {
    ESP_LOGE(tag, "SD log directory unavailable");
    return false;
  }
  for (unsigned suffix = 0; suffix <= max_suffix; ++suffix) {
    LogPath path, published;
    PublishedLog pending_name, published_name;
    if (!make_log_name(pending_name, type, now_ms, suffix, "part") ||
        !make_log_name(published_name, type, now_ms, suffix, "bin") ||
        !make_path(path, pending_name) || !make_path(published, published_name)) return false;
    struct stat existing {};
    if (::stat(published, &existing) == 0) continue;
    if (errno != ENOENT) return false;
    // Create exclusively: never truncate a previously interrupted trip.
    const int fd = ::open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0) {
      if (errno == EEXIST) continue;
      return false;
    }
    auto* file = ::fdopen(fd, "wb");
    if (!file) {
      ::close(fd);
      return false;
    }
    if (!log->writer.begin(file, type, now_ms)) {
      std::fclose(file);
      return false;
    }
    log->file = file;
    log->start_ms = now_ms;
    log->suffix = suffix;
    return true;
  }
  return false;
}

bool Storage::close_log(LogType type, PublishedLog* result) {
  if (result) *result = PublishedLog{};
  auto* log = slot(type);
  if (!log || !log->file) return false;
  auto* file = log->file;
  log->file = nullptr;
  const bool finished = log->writer.finish(uptime_ms());
  const bool closed = std::fclose(file) == 0;
  if (!finished || !closed) return false;
  LogPath pending, published;
  PublishedLog pending_name, published_name;
  if (!make_log_name(pending_name, type, log->start_ms, log->suffix, "part") ||
      !make_log_name(published_name, type, log->start_ms, log->suffix, "bin") ||
      !make_path(pending, pending_name) || !make_path(published, published_name)) return false;
  struct stat existing {};
  if (::stat(published, &existing) == 0 || errno != ENOENT) return false;
  // ESP-IDF FatFS f_rename also rejects an existing destination.
  if (std::rename(pending, published) != 0) return false;
  if (result) *result = published_name;
  return true;
}

template <typename Entry>
bool Storage::write_record(LogType type, const Entry& entry) {
  auto* log = slot(type);
  if (state_ != StorageState::mounted || !log || !log->file) return false;
  if (log->writer.append(entry)) return true;
  if (log->writer.io_failed()) {
    // Drop the failed stream immediately; finish will refuse publication.
    close_log(type);
  }
  return false;
}

bool Storage::write_gnss(const GnssEntry& entry) {
  return write_record(LogType::gnss, entry);
}
bool Storage::write_imu(const ImuEntry& entry) {
  return write_record(LogType::imu, entry);
}
bool Storage::write_event(uint16_t code, uint16_t data, uint32_t extra) {
  const EventEntry entry{uptime_ms(), code, data, extra};
  return write_record(LogType::events, entry);
}

bool Storage::sync() {
  if (state_ != StorageState::mounted) return false;
  bool ok = true;
  for (auto type : {LogType::gnss, LogType::imu, LogType::events}) {
    auto* log = slot(type);
    if (!log->file || log->writer.sync_to_media()) continue;
    // The writer latches I/O failure. Release the slot now instead of
    // retrying a failed stream every tick; close_log preserves its .part.
    close_log(type);
    ok = false;
  }
  return ok;
}

static uint32_t saturate_bytes(uint64_t bytes) {
  return bytes > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(bytes);
}

bool Storage::read_capacity(Capacity& result) const {
  Capacity sample;
  if (state_ != StorageState::mounted ||
      esp_vfs_fat_info(mount_path, &sample.total, &sample.free) != ESP_OK ||
      !sample.total || sample.free > sample.total) {
    result = Capacity{};
    return false;
  }
  result = sample;
  return true;
}

uint32_t Storage::free_bytes() const {
  Capacity sample;
  return read_capacity(sample) ? saturate_bytes(sample.free) : 0;
}

uint32_t Storage::total_bytes() const {
  Capacity sample;
  return read_capacity(sample) ? saturate_bytes(sample.total) : 0;
}

bool Storage::is_card_present() const { return card_present_; }

bool Storage::list_files() { return true; }

}  // namespace motolink
