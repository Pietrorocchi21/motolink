#include "motolink/ble.hpp"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_ble_api.h"
#include "esp_gatts_api.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include <atomic>
#include <cstring>

namespace motolink {

static constexpr char tag[] = "ble";
// The GAP callbacks run on a Bluetooth task, not the board loop.
enum class GapPhase : uint8_t { off, boot, configuring_advertisement, starting_advertisement,
                                boot_retry_pending, boot_retrying,
                                restart_pending, retry_pending, restarting, retrying, advertising, connected, failed };
static std::atomic<GapPhase> gap_state{GapPhase::off};
static constexpr uint32_t advertising_timeout_ms = 5000;

static bool is_starting(GapPhase phase) {
  return phase == GapPhase::boot || phase == GapPhase::configuring_advertisement ||
         phase == GapPhase::starting_advertisement || phase == GapPhase::restarting ||
         phase == GapPhase::boot_retrying || phase == GapPhase::retrying;
}

static BleState public_state(GapPhase phase) {
  switch (phase) {
    case GapPhase::off: return BleState::off;
    case GapPhase::boot:
    case GapPhase::configuring_advertisement:
    case GapPhase::starting_advertisement:
    case GapPhase::boot_retry_pending:
    case GapPhase::boot_retrying:
    case GapPhase::restart_pending:
    case GapPhase::retry_pending:
    case GapPhase::retrying:
    case GapPhase::restarting: return BleState::starting;
    case GapPhase::advertising: return BleState::advertising;
    case GapPhase::connected: return BleState::connected;
    case GapPhase::failed: return BleState::failed;
  }
  return BleState::failed;
}
static esp_ble_adv_data_t adv_data{};
static esp_ble_adv_params_t adv_params{};

// Read/notify state is shared between the Bluetooth and board tasks.
static constexpr uint16_t app_id = 0;
static constexpr uint32_t no_peer = 0xffff;
static constexpr uint32_t subscribed = 0x10000;
static constexpr uint32_t congested = 0x20000;
static std::atomic<uint32_t> peer{no_peer};
static std::atomic<esp_gatt_if_t> server_if{ESP_GATT_IF_NONE};
static std::atomic<uint16_t> imu_value_handle{0};
static uint16_t service_handle = 0;
static uint16_t cccd_handle = 0;

enum : unsigned { primary, imu_decl, imu_value, imu_cccd, attr_count };
static const uint16_t primary_uuid = ESP_GATT_UUID_PRI_SERVICE;
static const uint16_t decl_uuid = ESP_GATT_UUID_CHAR_DECLARE;
static const uint16_t cccd_uuid = ESP_GATT_UUID_CHAR_CLIENT_CONFIG;
static const uint8_t notify_property = ESP_GATT_CHAR_PROP_BIT_NOTIFY;
static const uint8_t cccd_initial[] = {0, 0};

static const esp_gatts_attr_db_t attrs[attr_count] = {
  {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, reinterpret_cast<uint8_t*>(const_cast<uint16_t*>(&primary_uuid)),
      ESP_GATT_PERM_READ, sizeof(SERVICE_UUID), sizeof(SERVICE_UUID), const_cast<uint8_t*>(SERVICE_UUID)}},
  {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, reinterpret_cast<uint8_t*>(const_cast<uint16_t*>(&decl_uuid)),
      ESP_GATT_PERM_READ, 1, 1, const_cast<uint8_t*>(&notify_property)}},
  {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_128, const_cast<uint8_t*>(CHAR_IMU_UUID),
      0, sizeof(ImuPayload), 0, nullptr}},
  {{ESP_GATT_RSP_BY_APP}, {ESP_UUID_LEN_16, reinterpret_cast<uint8_t*>(const_cast<uint16_t*>(&cccd_uuid)),
      ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE, 2, 2, const_cast<uint8_t*>(cccd_initial)}},
};

// The SDK completion can only make an operational service if each entry
// has its own nonzero handle. Validate before committing any of them.
static bool valid_server_handles(const uint16_t* handles) {
  for (unsigned i = 0; i < attr_count; ++i) {
    if (!handles[i]) return false;
    for (unsigned j = 0; j < i; ++j) {
      if (handles[i] == handles[j]) return false;
    }
  }
  return true;
}

static bool current_peer(uint32_t state, uint16_t id) {
  return static_cast<uint16_t>(state) != no_peer && static_cast<uint16_t>(state) == id;
}

static void gap_failed(const char* operation, int code) {
  ESP_LOGE(tag, "%s failed (0x%x)", operation, static_cast<unsigned>(code));
  auto phase = gap_state.load();
  while (phase != GapPhase::off && phase != GapPhase::failed &&
         !gap_state.compare_exchange_weak(phase, GapPhase::failed)) {}
}

static void start_advertising(GapPhase attempt) {
  const auto ret = esp_ble_gap_start_advertising(&adv_params);
  // IDF 5.4.1 returns ESP_FAIL when BTC did not queue this request.
  if (ret == ESP_FAIL && (attempt == GapPhase::starting_advertisement || attempt == GapPhase::restarting)) {
    const auto pending = attempt == GapPhase::restarting ? GapPhase::retry_pending : GapPhase::boot_retry_pending;
    gap_state.compare_exchange_strong(attempt, pending);
    return;
  }
  if (ret != ESP_OK) gap_failed("start advertising request", ret);
}

static void gap_event(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t* param) {
  auto phase = gap_state.load();
  if (event == ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT &&
      phase == GapPhase::configuring_advertisement) {
    if (param->adv_data_cmpl.status != ESP_BT_STATUS_SUCCESS) {
      gap_failed("configure advertising", param->adv_data_cmpl.status);
      return;
    }
    if (gap_state.compare_exchange_strong(phase, GapPhase::starting_advertisement))
      start_advertising(GapPhase::starting_advertisement);
  } else if (event == ESP_GAP_BLE_ADV_START_COMPLETE_EVT &&
             (phase == GapPhase::starting_advertisement || phase == GapPhase::restarting ||
              phase == GapPhase::boot_retrying || phase == GapPhase::retrying)) {
    // The controller rejected the first restart. Share the single retry
    // with synchronous queue failures and leave submission to process().
    if (phase == GapPhase::restarting &&
        param->adv_start_cmpl.status == ESP_BT_STATUS_HCI_CONTROLLER_BUSY) {
      gap_state.compare_exchange_strong(phase, GapPhase::retry_pending);
      return;
    }
    if (param->adv_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
      gap_failed("start advertising", param->adv_start_cmpl.status);
      return;
    }
    gap_state.compare_exchange_strong(phase, GapPhase::advertising);
  }
}

static void gatt_event(esp_gatts_cb_event_t event, esp_gatt_if_t iface, esp_ble_gatts_cb_param_t* p) {
  const auto state = gap_state.load();
  if (state == GapPhase::off || state == GapPhase::failed) return;
  if (event == ESP_GATTS_REG_EVT) {
    if (state != GapPhase::boot || p->reg.app_id != app_id) return;
    if (p->reg.status != ESP_GATT_OK) {
      gap_failed("register server", p->reg.status);
      return;
    }
    server_if.store(iface);
    const auto ret = esp_ble_gatts_create_attr_tab(attrs, iface, attr_count, 0);
    if (ret != ESP_OK) gap_failed("create attributes request", ret);
    return;
  }
  if (iface != server_if.load() || iface == ESP_GATT_IF_NONE) return;
  switch (event) {
    case ESP_GATTS_CREAT_ATTR_TAB_EVT: {
      if (state != GapPhase::boot) break;
      if (p->add_attr_tab.status != ESP_GATT_OK || p->add_attr_tab.num_handle != attr_count ||
          !p->add_attr_tab.handles) {
        gap_failed("create attributes", p->add_attr_tab.status);
        break;
      }
      if (!valid_server_handles(p->add_attr_tab.handles)) {
        gap_failed("create attributes: invalid handle table", ESP_GATT_INVALID_HANDLE);
        break;
      }
      service_handle = p->add_attr_tab.handles[primary];
      imu_value_handle.store(p->add_attr_tab.handles[imu_value]);
      cccd_handle = p->add_attr_tab.handles[imu_cccd];
      const auto ret = esp_ble_gatts_start_service(service_handle);
      if (ret != ESP_OK) gap_failed("start service request", ret);
      break;
    }
    case ESP_GATTS_START_EVT: {
      if (state != GapPhase::boot || !service_handle || p->start.service_handle != service_handle) break;
      if (p->start.status != ESP_GATT_OK) {
        gap_failed("start service", p->start.status);
        break;
      }
      // Arm the completion phase only for an outstanding configure request.
      auto phase = GapPhase::boot;
      if (!gap_state.compare_exchange_strong(phase, GapPhase::configuring_advertisement)) break;
      const auto ret = esp_ble_gap_config_adv_data(&adv_data);
      if (ret != ESP_OK) gap_failed("configure advertising request", ret);
      break;
    }
    case ESP_GATTS_CONNECT_EVT: {
      auto phase = state;
      if (peer.load() == no_peer &&
          (phase == GapPhase::starting_advertisement || phase == GapPhase::restarting ||
           phase == GapPhase::boot_retrying || phase == GapPhase::retrying || phase == GapPhase::advertising) &&
          gap_state.compare_exchange_strong(phase, GapPhase::connected)) {
        peer.store(p->connect.conn_id);
      }
      break;
    }
    case ESP_GATTS_DISCONNECT_EVT:
      if (current_peer(peer.load(), p->disconnect.conn_id)) {
        peer.store(no_peer);
        auto phase = GapPhase::connected;
        gap_state.compare_exchange_strong(phase, GapPhase::restart_pending);
      }
      break;
    case ESP_GATTS_CONGEST_EVT: {
      const auto active = peer.load();
      if (current_peer(active, p->congest.conn_id)) {
        peer.store(p->congest.congested ? active | congested : active & ~congested);
      }
      break;
    }
    case ESP_GATTS_READ_EVT: {
      const auto active = peer.load();
      if (p->read.handle != cccd_handle || !current_peer(active, p->read.conn_id)) break;
      esp_gatt_rsp_t response{};
      response.attr_value.handle = cccd_handle;
      const auto offset = p->read.offset;
      if (offset <= 2) {
        response.attr_value.offset = offset;
        response.attr_value.len = 2 - offset;
        if (offset == 0) response.attr_value.value[0] = (active & subscribed) ? 1 : 0;
      }
      esp_ble_gatts_send_response(iface, p->read.conn_id, p->read.trans_id,
                                  offset <= 2 ? ESP_GATT_OK : ESP_GATT_INVALID_OFFSET, &response);
      break;
    }
    case ESP_GATTS_WRITE_EVT: {
      const auto active = peer.load();
      if (p->write.handle != cccd_handle || !current_peer(active, p->write.conn_id)) break;
      auto status = ESP_GATT_OK;
      if (p->write.is_prep) status = ESP_GATT_REQ_NOT_SUPPORTED;
      else if (p->write.offset != 0) status = ESP_GATT_INVALID_OFFSET;
      else if (!p->write.value || p->write.len != 2) status = ESP_GATT_INVALID_ATTR_LEN;
      else if (p->write.value[1] != 0 || p->write.value[0] > 1) status = ESP_GATT_REQ_NOT_SUPPORTED;
      // Stop immediately on revocation. For a new subscription, wait until
      // Bluedroid accepts the requested response before allowing IMU traffic.
      if (status == ESP_GATT_OK && !p->write.value[0]) peer.store(active & ~subscribed);
      if (p->write.need_rsp &&
          esp_ble_gatts_send_response(iface, p->write.conn_id, p->write.trans_id, status, nullptr) != ESP_OK)
        break;
      if (status == ESP_GATT_OK && p->write.value[0]) peer.store(active | subscribed);
      break;
    }
    default:
      break;
  }
}

uint8_t Ble::crc8(const uint8_t* data, size_t len) {
  uint8_t crc = 0;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int j = 0; j < 8; ++j) {
      crc = (crc & 0x80) ? (crc << 1) ^ 0x07 : (crc << 1);
    }
  }
  return crc;
}

bool Ble::begin(uint32_t /* board_start_ms */, const char* device_name) {
  if (initialized_) return true;
  mode_ = Mode::off;
  state_ = BleState::off;
  initialized_ = false;
  connected_ = false;
  nav_subscribed_ = false;
  imu_subscribed_ = false;
  conn_handle_ = 0xFFFF;

  gap_state.store(GapPhase::off);
  peer.store(no_peer);
  server_if.store(ESP_GATT_IF_NONE);
  imu_value_handle.store(0);
  service_handle = 0;
  cccd_handle = 0;
  // Do not erase existing NVS implicitly if its format or capacity changed.
  auto ret = nvs_flash_init();
  if (ret != ESP_OK) {
    ESP_LOGE(tag, "NVS init failed: %s (not erased)", esp_err_to_name(ret));
    state_ = BleState::failed;
    return false;
  }

  esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
  ret = esp_bt_controller_init(&bt_cfg);
  if (ret != ESP_OK) {
    ESP_LOGE(tag, "BLE controller init failed: %s", esp_err_to_name(ret));
    state_ = BleState::failed;
    return false;
  }
  ret = esp_bt_controller_enable(ESP_BT_MODE_BLE);
  if (ret != ESP_OK) {
    ESP_LOGE(tag, "BLE controller enable failed: %s", esp_err_to_name(ret));
    esp_bt_controller_deinit();
    state_ = BleState::failed;
    return false;
  }
  ret = esp_bluedroid_init();
  if (ret != ESP_OK) {
    ESP_LOGE(tag, "BLE Bluedroid init failed: %s", esp_err_to_name(ret));
    esp_bt_controller_disable();
    esp_bt_controller_deinit();
    state_ = BleState::failed;
    return false;
  }
  ret = esp_bluedroid_enable();
  if (ret != ESP_OK) {
    ESP_LOGE(tag, "BLE Bluedroid enable failed: %s", esp_err_to_name(ret));
    esp_bluedroid_deinit();
    esp_bt_controller_disable();
    esp_bt_controller_deinit();
    state_ = BleState::failed;
    return false;
  }

  config_.gnss_update_ms = 1000;
  config_.imu_update_ms = 100;
  config_.ble_adv_interval_ms = 500;
  config_.log_level = 2;
  std::memset(config_.reserved, 0, sizeof(config_.reserved));
  std::strncpy(info_.firmware_version, "0.1.0", sizeof(info_.firmware_version) - 1);
  std::strncpy(info_.hardware_version, "proto1", sizeof(info_.hardware_version) - 1);

  initialized_ = true;
  mode_ = Mode::peripheral;
  state_ = BleState::starting;
  gap_state.store(GapPhase::boot);

  adv_params = {};
  const auto interval = static_cast<uint16_t>(config_.ble_adv_interval_ms * 8 / 5);
  adv_params.adv_int_min = interval;
  adv_params.adv_int_max = interval;
  adv_params.adv_type = ADV_TYPE_IND;
  adv_params.own_addr_type = BLE_ADDR_TYPE_PUBLIC;
  adv_params.channel_map = ADV_CHNL_ALL;
  adv_params.adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY;
  adv_data = {};
  adv_data.include_name = true;
  adv_data.flag = ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT;

  ret = esp_ble_gap_register_callback(gap_event);
  if (ret == ESP_OK) ret = esp_ble_gap_set_device_name(device_name);
  if (ret == ESP_OK) ret = esp_ble_gatts_register_callback(gatt_event);
  if (ret == ESP_OK) {
    // Use the board loop's clock, but start the async timeout at registration.
    // Time spent initializing the sensor or Bluetooth controller is not part
    // of the GATT registration and advertising deadline.
    adv_start_ms_ = static_cast<uint32_t>(esp_timer_get_time() / 1000);
    ret = esp_ble_gatts_app_register(app_id);
  }
  if (ret != ESP_OK) {
    gap_failed("initialize GATT", ret);
    end();
    state_ = BleState::failed;
    return false;
  }

  return true;
}

void Ble::end() {
  if (!initialized_) return;
  const auto previous = gap_state.exchange(GapPhase::off);
  peer.store(no_peer);
  if (previous == GapPhase::advertising) esp_ble_gap_stop_advertising();
  esp_bluedroid_disable();
  esp_bluedroid_deinit();
  esp_bt_controller_disable();
  esp_bt_controller_deinit();
  initialized_ = false;
  mode_ = Mode::off;
  state_ = BleState::off;
  connected_ = false;
}

bool Ble::notify_nav(const NavPayload& payload) { return connected_ && nav_subscribed_; }
ImuNotifyResult Ble::try_notify_imu(const ImuPayload& payload) {
  using Result = ImuNotifyResult;
  if (!initialized_) return Result::unavailable;
  if (gap_state.load() != GapPhase::connected) return Result::not_connected;
  const auto active = peer.load();
  if (active == no_peer) return Result::not_connected;
  if (!(active & subscribed)) return Result::not_subscribed;
  if (active & congested) return Result::congested;
  const auto iface = server_if.load();
  const auto handle = imu_value_handle.load();
  if (iface == ESP_GATT_IF_NONE || !handle) return Result::unavailable;
  ImuPayload frame = payload;
  return esp_ble_gatts_send_indicate(iface, static_cast<uint16_t>(active), handle, sizeof(frame),
      reinterpret_cast<uint8_t*>(&frame), false) == ESP_OK ? Result::queued : Result::stack_rejected;
}
bool Ble::set_config(const ConfigFrame& cfg) { config_ = cfg; return true; }
bool Ble::get_config(ConfigFrame& cfg) const { cfg = config_; return true; }
void Ble::set_info(const InfoFrame& info) { info_ = info; }
void Ble::process(uint32_t now_ms) {
  if (!initialized_) return;
  auto phase = gap_state.load();
  // Start advertising again from the board task, so each request owns a
  // fresh deadline on the same clock as that task.
  if (phase == GapPhase::restart_pending &&
      gap_state.compare_exchange_strong(phase, GapPhase::restarting)) {
    // Board polling may have consumed part of this loop before GAP submission.
    now_ms = static_cast<uint32_t>(esp_timer_get_time() / 1000);
    adv_start_ms_ = now_ms;
    start_advertising(GapPhase::restarting);
    phase = gap_state.load();
  } else if (phase == GapPhase::retry_pending || phase == GapPhase::boot_retry_pending) {
    // One deferred attempt within the original registration or restart deadline.
    const auto retry = phase == GapPhase::retry_pending ? GapPhase::retrying : GapPhase::boot_retrying;
    if (gap_state.compare_exchange_strong(phase, retry)) {
      if (now_ms - adv_start_ms_ < advertising_timeout_ms) start_advertising(retry);
    }
    phase = gap_state.load();
  }
  if (is_starting(phase) && now_ms - adv_start_ms_ >= advertising_timeout_ms) {
    const bool first_start = phase != GapPhase::restarting && phase != GapPhase::retrying;
    if (gap_state.compare_exchange_strong(phase, GapPhase::failed)) {
      ESP_LOGE(tag, "BLE advertising timed out during %s", first_start ? "startup" : "restart");
      // The controller may have started advertising without delivering its callback.
      esp_ble_gap_stop_advertising();
      end();
      state_ = BleState::failed;
      return;
    }
  }
  if (phase == GapPhase::failed) {
    // GAP/GATT reports failure on the Bluetooth task. Release the stack
    // here, just as on timeout; do not tear it down in its own callback.
    end();
    state_ = BleState::failed;
    return;
  }
  state_ = public_state(phase);
}
bool Ble::is_bonded() const { return false; }
void Ble::clear_bonds() { }

}  // namespace motolink
