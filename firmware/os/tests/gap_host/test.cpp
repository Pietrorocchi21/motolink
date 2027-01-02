#include "fake_idf.hpp"
#include "motolink/imu_telemetry.hpp"
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#ifndef TEST_NAV_LINK
static int64_t clock_us;
int64_t esp_timer_get_time() { return clock_us; }

#endif
static int nvs_result, adv_config_result, adv_start_result, app_result, notify_result;
static int controller_calls, deinit_calls, config_calls, start_calls, stop_calls, notify_calls;
static bool trace_sensor;
static uint16_t last_peer;
static esp_gatt_status_t last_status;
static esp_gatt_rsp_t last_response;
static bool reject_write_response;
static GapCallback gap;
static GattCallback gatt;
static motolink::ImuPayload last_frame{};
constexpr esp_gatt_if_t profile = 5;
constexpr uint16_t service = 20, imu_value = 22, cccd = 23;

static unsigned nvs_calls;
int nvs_flash_erase() { std::abort(); }
int nvs_flash_init() {
  ++nvs_calls;
#ifdef TEST_SD_BLE
  if (std::getenv("BOOT_NVS_FAIL")) return ESP_ERR_NVS_NO_FREE_PAGES;
#endif
  return nvs_result;
}
#ifndef TEST_SD_BLE
const char* esp_err_to_name(esp_err_t) { return "test error"; }
#endif
int esp_bt_controller_init(esp_bt_controller_config_t*) { ++controller_calls; return ESP_OK; }
static int boot_result(const char* stage) {
  const auto failure = std::getenv("BOOT_BLE_FAIL");
  return failure && !std::strcmp(failure, stage) ? -1 : ESP_OK;
}
int esp_bt_controller_enable(int) { return boot_result("controller enable"); }
int esp_bt_controller_disable() { return ESP_OK; }
int esp_bt_controller_deinit() { ++deinit_calls; return ESP_OK; }
int esp_bluedroid_init() { return boot_result("Bluedroid init"); }
int esp_bluedroid_enable() { return boot_result("Bluedroid enable"); }
int esp_bluedroid_disable() { return ESP_OK; }
int esp_bluedroid_deinit() { return ESP_OK; }
int esp_ble_gap_register_callback(GapCallback cb) { gap = cb; return ESP_OK; }
int esp_ble_gap_set_device_name(const char* name) { assert(std::strcmp(name, "MotoLink") == 0); return ESP_OK; }
int esp_ble_gap_config_adv_data(esp_ble_adv_data_t* data) {
  ++config_calls; assert(data->include_name); return adv_config_result;
}
int esp_ble_gap_start_advertising(esp_ble_adv_params_t* p) {
  ++start_calls; assert(p->adv_type == ADV_TYPE_IND);
  if (start_calls == 1 && std::getenv("BOOT_REFUSED")) return ESP_FAIL;
  if (start_calls == 2 && std::getenv("RESTART_REFUSED")) return ESP_FAIL;
  assert(p->adv_int_min == 800 && p->adv_int_max == 800); return adv_start_result;
}
int esp_ble_gap_stop_advertising() { ++stop_calls; return ESP_OK; }
int esp_ble_gatts_register_callback(GattCallback cb) { gatt = cb; return ESP_OK; }
int esp_ble_gatts_app_register(uint16_t id) { assert(id == 0); return app_result; }
int esp_ble_gatts_create_attr_tab(const esp_gatts_attr_db_t* db, esp_gatt_if_t iface, uint16_t n, uint8_t) {
  assert(iface == profile && n == 4);
  // Independent discovery expectations in ESP-IDF byte order (docs/protocol.md).
  constexpr uint8_t service_id[16] = {0x4D,0x4F,0x54,0x4F,0x4C,0x49,0x4E,0x4B};
  constexpr uint8_t imu_id[16] = {0x49,0x4D,0x55,0,0,0,0,0,0,0,0,0,0,0,0,2};
  auto expect_type = [&](unsigned i, uint16_t type) {
    assert(db[i].desc.uuid_length == sizeof(type) && db[i].desc.uuid_p);
    assert(std::memcmp(db[i].desc.uuid_p, &type, sizeof(type)) == 0);
  };
  expect_type(0, 0x2800);
  expect_type(1, 0x2803);
  expect_type(3, 0x2902);
  assert(db[0].desc.length == sizeof(service_id) && db[0].desc.value);
  assert(std::memcmp(db[0].desc.value, service_id, sizeof(service_id)) == 0);
  assert(db[1].desc.length == 1 && db[1].desc.value);
  assert(*db[1].desc.value == ESP_GATT_CHAR_PROP_BIT_NOTIFY);
  const auto& imu = db[2].desc;
  assert(imu.uuid_length == sizeof(imu_id) && imu.uuid_p);
  assert(std::memcmp(imu.uuid_p, imu_id, sizeof(imu_id)) == 0);
  assert(imu.perm == 0 && imu.max_len == 18 && imu.length == 0);
  const auto& subscription = db[3].desc;
  assert(db[3].control.auto_rsp == ESP_GATT_RSP_BY_APP);
  assert(subscription.perm == (ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE));
  assert(subscription.length == 2 && subscription.max_len == 2 && subscription.value);
  assert(subscription.value[0] == 0 && subscription.value[1] == 0);
  return ESP_OK;
}
int esp_ble_gatts_start_service(uint16_t handle) { assert(handle == service); return ESP_OK; }
int esp_ble_gatts_send_response(esp_gatt_if_t iface, uint16_t id, uint32_t, esp_gatt_status_t status, esp_gatt_rsp_t* data) {
  assert(iface == profile && (id == 7 || id == 8));
  last_status = status;
  if (data) last_response = *data;
  else if (reject_write_response) return -1;
  return ESP_OK;
}
int esp_ble_gatts_send_indicate(esp_gatt_if_t iface, uint16_t id, uint16_t handle, uint16_t len, uint8_t* data, bool ack) {
  ++notify_calls; last_peer = id;
  assert(iface == profile && handle == imu_value && len == sizeof(last_frame) && !ack);
  std::memcpy(&last_frame, data, len);
  if (trace_sensor && notify_result == ESP_OK) {
    std::printf("IMU_HEX %u ", unsigned(id));
    for (unsigned i = 0; i < len; ++i) std::printf("%02x", unsigned(data[i]));
    std::putchar('\n');
  }
#ifdef TEST_SD_BLE
  if (std::getenv("SOAK")) {
    const auto tick = (last_frame.timestamp_ms + (std::getenv("WRAP_MS") ? 85000u : 0u)) / 1000;
    assert(id == 7 + (tick < 112 ? ((tick + 23) / 28) % 2 : 0));
    assert(last_frame.ax == 125 * int(tick % 32));
  } else {
    const bool resumed = std::getenv("RECONNECT_GATT") && notify_calls > 2;
    const int skipped = resumed && std::getenv("ADV_DELAY") ? 4 :
                        std::getenv("IMU_PAUSE") && notify_calls >= 7 ? 1 :
                        std::getenv("FIX_EXPIRES_DURING_READ") && notify_calls >= 7 ? 1 :
                        std::getenv("MIXED_IMU") ? (notify_calls >= 2) + (notify_calls >= 4) :
                        std::getenv("IMU_GAP") && notify_calls > 1 ? 8 : 0;
    const int tick = notify_calls + (resumed ? ((std::getenv("RESTART_REFUSED") || std::getenv("ADV_BUSY")) ? 3 : 2) : 0) + skipped;
    const auto elapsed = tick == 4 && std::getenv("CURVED_END") ? 3900u :
                         tick == 10 && std::getenv("FIX_EXPIRES_DURING_READ") ? 10011u :
                         tick == 7 && std::getenv("IMU_DUE") ? 6100u :
                         tick == 7 && std::getenv("BEFORE_IMU") ? 7250u : 1000u * tick;
    assert(id == (resumed ? 8 : 7) && last_frame.timestamp_ms == elapsed);
    assert(last_frame.ax == 125 * tick);
  }
  notify_result = std::getenv("REJECT_GATT") ? 1 : 0;
  if (std::getenv("MIXED_IMU") && (last_frame.timestamp_ms == 3000 || last_frame.timestamp_ms == 7000))
    notify_result = -1;
  if (std::getenv("FAIL_ONCE") && last_frame.timestamp_ms == 45000) {
    notify_result = -1;  // ESP_FAIL, without a congestion callback.
  }
  std::fprintf(stderr, "GATT %s %u\n", notify_result ? "rejected" : "accepted",
               unsigned(last_frame.timestamp_ms));
#elif defined(TEST_NAV_LINK)
  assert(id == 7 && last_frame.timestamp_ms == 100u * notify_calls +
         (std::getenv("NAV_SILENCE") && notify_calls >= 3 ? 2911u : 0u));
  assert(last_frame.az == 1000 && last_frame.ax == 125 * notify_calls);
  std::fprintf(stderr, "GATT accepted %u\n", unsigned(last_frame.timestamp_ms));
#endif
  return notify_result;
}

static void service_started() {
  esp_ble_gatts_cb_param_t e{};
  uint16_t handles[] = {service, 21, imu_value, cccd};
  gatt(ESP_GATTS_REG_EVT, profile, &e);
  e.add_attr_tab.num_handle = 4;
  e.add_attr_tab.handles = handles;
  gatt(ESP_GATTS_CREAT_ATTR_TAB_EVT, profile, &e);
  e.start.service_handle = service;
  gatt(ESP_GATTS_START_EVT, profile, &e);
}

#ifdef TEST_NAV_LINK
static void complete_subscription();
#ifdef TEST_SD_BLE
void reconnect_during_append(uint32_t now) {
  if (now == 1000 && std::getenv("BOOT_REFUSED")) {
    assert(start_calls == 2 && deinit_calls == 0);
    complete_subscription();
  }
  if (!std::getenv("RECONNECT_GATT")) return;
  if ((std::getenv("RESTART_REFUSED") || std::getenv("ADV_BUSY")) && now >= 4000) {
    if (now == 4000) {
      if (std::getenv("ADV_BUSY")) {
        esp_ble_gap_cb_param_t adv{};
        adv.adv_start_cmpl.status = ESP_BT_STATUS_HCI_CONTROLLER_BUSY;
        gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
        assert(start_calls == 2);  // No restart inside the callback.
      }
      return;
    }
    if (now == 5000) assert(start_calls == 3);
    now -= 1000;
  }
  esp_ble_gatts_cb_param_t e{};
  uint16_t old_peer = 7, new_peer = 8;
  const char* busy = std::getenv("GATT_BUSY");
  const bool switch_peer = busy && !std::strcmp(busy, "disconnect");
  const bool delay_subscription = switch_peer && now >= 28000 && now < 56000;
  if (busy && !std::strcmp(busy, "revoke")) {
    // The call at 48 s already returned. Change CCCD before the next poll.
    if (now == 49000 || now == 55000) {
      uint8_t value[] = {uint8_t(now == 55000), 0};
      e.write = {cccd, 0, 7, 1, false, true, 2, value};
      gatt(ESP_GATTS_WRITE_EVT, profile, &e);
      assert(last_status == ESP_GATT_OK);
    }
  } else if (switch_peer) {
    // Peer 8 disconnects at 31 s while congested. A late event from it
    // must not suppress peer 7 after the new subscription at 36 s.
    if (now == 29000 || now == 37000) {
      e.congest = {8, true};
      gatt(ESP_GATTS_CONGEST_EVT, profile, &e);
    }
  } else if (busy && !std::strcmp(busy, "resume")) {
    if (now == 6000 || now == 13000 || now == 49000 || now == 55000) {
      e.congest = {uint16_t(now < 28000 ? 8 : 7), now == 6000 || now == 49000};
      gatt(ESP_GATTS_CONGEST_EVT, profile, &e);
    }
  }
  if (std::getenv("SOAK")) {
    if (now >= 112000) return;
    if ((now / 28000) % 2) { old_peer = 8; new_peer = 7; }
    now %= 28000;
  }
  if (now == 3000) {
    e.disconnect.conn_id = old_peer;
    gatt(ESP_GATTS_DISCONNECT_EVT, profile, &e);
  } else if (now == 4000) {
    esp_ble_gap_cb_param_t adv{};
    gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
    e.connect.conn_id = new_peer;
    gatt(ESP_GATTS_CONNECT_EVT, profile, &e);
  } else if (now == (delay_subscription ? 8000u : 5000u)) {
    uint8_t enable[] = {1, 0};
    e.write = {cccd, 0, new_peer, 1, false, true, 2, enable};
    gatt(ESP_GATTS_WRITE_EVT, profile, &e);
    assert(last_status == ESP_GATT_OK);
  }
}
#endif
void subscribe_demo_peer() {
  service_started();
  esp_ble_gap_cb_param_t adv{};
  gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv);
  if (std::getenv("BOOT_REFUSED")) {
    assert(start_calls == 1);  // No recursive attempt in the callback.
    return;
  }
  complete_subscription();
}
static void complete_subscription() {
  esp_ble_gap_cb_param_t adv{};
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
  esp_ble_gatts_cb_param_t e{};
  e.connect.conn_id = 7;
  gatt(ESP_GATTS_CONNECT_EVT, profile, &e);
  uint8_t enable[] = {1, 0};
  e.write = {cccd, 0, 7, 1, false, true, 2, enable};
  gatt(ESP_GATTS_WRITE_EVT, profile, &e);
  assert(last_status == ESP_GATT_OK);
}
#else
void prepare_link_fixture(motolink::Imu&);
void close_link_fixture();
void set_link_miso_high(bool high);
void set_link_stopped(bool stopped);
void set_link_sample(bool ready, bool fail, int16_t acceleration, int16_t gyro);

static void sensor_to_gatt() {
  trace_sensor = std::getenv("TRACE_SYNTHETIC_IMU") != nullptr;
  motolink::Imu imu;
  motolink::Ble ble;
  motolink::ImuTelemetry telemetry;
  motolink::ImuPollStats stats;
  clock_us = 100000;
  prepare_link_fixture(imu);
  assert(ble.begin(100));
  esp_ble_gap_cb_param_t adv{};
  esp_ble_gatts_cb_param_t e{};
  auto advertise = [&] {
    gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
  };
  auto subscribe = [&](uint16_t id, uint32_t transaction = 1) {
    uint8_t ccc[] = {1, 0};
    e.write = {cccd, 0, id, transaction, false, true, 2, ccc};
    gatt(ESP_GATTS_WRITE_EVT, profile, &e);
    assert(last_status == ESP_GATT_OK);
  };
  auto poll = [&](uint32_t t, bool ready, bool error, int16_t accel, int16_t gyro = 16) {
    set_link_sample(ready, error, accel, gyro);
    const auto sample = imu.read(t);
    stats.count(imu.last_read_state());
    telemetry.publish(sample, ble);
  };
  service_started();
  gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv);
  advertise();
  e.connect.conn_id = 7; gatt(ESP_GATTS_CONNECT_EVT, profile, &e);
  ble.process(150);
  const auto sent = notify_calls;
  poll(200, true, false, 8192);
  assert(notify_calls == sent);  // Connection alone is not subscription.
  subscribe(7);
  poll(300, true, false, 8192);
  const uint8_t first[] = {
    0x2c, 0x01, 0, 0, 0xe8, 0x03, 0, 0, 0, 0, 0xd1, 0x03, 0, 0, 0, 0, 0x60, 0x09,
  };
  static_assert(sizeof(first) == sizeof(last_frame));
  assert(notify_calls == sent + 1 && last_peer == 7 &&
         std::memcmp(&last_frame, first, sizeof(first)) == 0);

  poll(400, true, true, 777);
  poll(500, false, false, 777);
  assert(notify_calls == sent + 1 &&
         std::memcmp(&last_frame, first, sizeof(first)) == 0); // No old sample resent.
  // At ±2000 dps sensor scale, 536 raw fits the signed legacy
  // milli-dps field; the next positive raw count does not.
  poll(510, true, false, 8192, 537);
  assert(notify_calls == sent + 1 && telemetry.gyro_range_drops == 1);
  set_link_miso_high(true);
  poll(515, true, false, 8192);
  assert(notify_calls == sent + 1);
  set_link_miso_high(false);
  // Both DRDY bits and motion settings still look good during sensor stop.
  set_link_stopped(true);
  poll(517, true, false, 777);
  assert(notify_calls == sent + 1 && stats.read_failed == 3);
  set_link_stopped(false);
  poll(520, true, false, 8192, 536);
  assert(notify_calls == sent + 2 && last_peer == 7 &&
         last_frame.timestamp_ms == 520 && last_frame.gx == 32715);
  e.disconnect.conn_id = 7; gatt(ESP_GATTS_DISCONNECT_EVT, profile, &e);
  ble.process(550); advertise();
  e.connect.conn_id = 8; gatt(ESP_GATTS_CONNECT_EVT, profile, &e);
  ble.process(570);
  poll(600, true, false, -4096);
  assert(notify_calls == sent + 2);  // No subscription inherited.
  subscribe(8);
  poll(700, true, false, -4096);
  const uint8_t second[] = {
    0xbc, 0x02, 0, 0, 0x0c, 0xfe, 0, 0, 0, 0, 0xd1, 0x03, 0, 0, 0, 0, 0x60, 0x09,
  };
  assert(notify_calls == sent + 3 && last_peer == 8 &&
         std::memcmp(&last_frame, second, sizeof(second)) == 0);
  assert(stats.attempts == 10 && stats.valid == 6 && stats.read_failed == 3 && stats.not_ready == 1);
  assert(telemetry.valid_samples == 6 && telemetry.gyro_range_drops == 1 &&
         telemetry.notify_queued == 3);
  poll(800, true, false, 4096, -16);
  assert(telemetry.notify_queued == 4 && last_peer == 8);
  trace_sensor = false;
  // Bluedroid reuses the previous numeric connection ID. A failed response
  // to the new enable request must leave the CCCD off until a fresh request.
  e.disconnect.conn_id = 8; gatt(ESP_GATTS_DISCONNECT_EVT, profile, &e);
  ble.process(850); advertise();
  e.connect.conn_id = 8; gatt(ESP_GATTS_CONNECT_EVT, profile, &e);
  ble.process(870);
  poll(900, true, false, 8192);
  assert(notify_calls == sent + 4);
  reject_write_response = true;
  subscribe(8);
  reject_write_response = false;
  poll(1000, true, false, 4096);
  e.read = {cccd, 0, 8, 2}; gatt(ESP_GATTS_READ_EVT, profile, &e);
  assert(last_response.attr_value.value[0] == 0 && notify_calls == sent + 4);
  subscribe(8, 3);
  poll(1100, true, false, -4096);
  assert(notify_calls == sent + 5 && telemetry.notify_queued == 5 &&
         last_peer == 8 && last_frame.timestamp_ms == 1100 && last_frame.ax == -500);
  uint8_t disabled[] = {0, 0};
  e.write = {cccd, 0, 8, 4, false, true, 2, disabled};
  reject_write_response = true;
  gatt(ESP_GATTS_WRITE_EVT, profile, &e);
  reject_write_response = false;
  poll(1200, true, false, 8192);
  assert(notify_calls == sent + 5);
  uint8_t enabled[] = {1, 0};
  e.write = {cccd, 0, 8, 5, false, false, 2, enabled};
  gatt(ESP_GATTS_WRITE_EVT, profile, &e);
  poll(1300, true, false, 4096);
  assert(notify_calls == sent + 6 && last_frame.timestamp_ms == 1300);
  ble.end();
  close_link_fixture();
  std::puts("PASS: real firmware BMI270-to-GATT, simulated SPI and Bluetooth transport");
}

// Do this after ordinary startup counters have been checked. A broken
// table must not advertise a service that cannot actually notify.
static void invalid_handles() {
  using namespace motolink;
  const uint16_t bad[][4] = {{service, 21, 0, cccd}, {service, 21, imu_value, imu_value},
                             {service, 0, imu_value, cccd}, {0, 21, imu_value, cccd}};
  for (const auto& handles : bad) {
    Ble ble;
    clock_us = 0;
    assert(ble.begin(0));
    const auto configs = config_calls, starts = start_calls, deinits = deinit_calls;
    esp_ble_gatts_cb_param_t e{};
    gatt(ESP_GATTS_REG_EVT, profile, &e);
    uint16_t copy[4];
    std::memcpy(copy, handles, sizeof(copy));
    e.add_attr_tab.num_handle = 4;
    e.add_attr_tab.handles = copy;
    gatt(ESP_GATTS_CREAT_ATTR_TAB_EVT, profile, &e);
    e.start.service_handle = service;
    gatt(ESP_GATTS_START_EVT, profile, &e);
    esp_ble_gap_cb_param_t adv{};
    gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv);
    gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
    assert(deinit_calls == deinits);
    ble.process(1);
    assert(ble.state() == BleState::failed && ble.mode() == Ble::Mode::off);
    assert(deinit_calls == deinits + 1 && start_calls == starts && config_calls == configs);
  }
}

int main() {
  using motolink::BleState;
  motolink::Ble ble;
  const auto begin_at = [&](uint32_t time) {
    clock_us = static_cast<int64_t>(time) * 1000;
    return ble.begin(time);
  };
  esp_ble_gap_cb_param_t adv{};
  esp_ble_gatts_cb_param_t e{};
  const int failures[] = {ESP_ERR_NVS_NEW_VERSION_FOUND, ESP_ERR_NVS_NO_FREE_PAGES, 7};
  for (int error : failures) {
    nvs_result = error;
    const auto before = nvs_calls;
    assert(!begin_at(0) && ble.state() == BleState::failed);
    assert(controller_calls == 0 && nvs_calls == before + 1);
  }
  nvs_result = ESP_OK;
  app_result = 7;
  assert(!begin_at(0) && ble.state() == BleState::failed); app_result = 0;
  assert(begin_at(0) && ble.state() == BleState::starting);
  assert(config_calls == 0 && start_calls == 0);
  adv_config_result = 11;
  const auto deinit_before_config_error = deinit_calls;
  service_started();
  assert(deinit_calls == deinit_before_config_error); // Not in the callback task.
  ble.process(1);
  assert(ble.state() == BleState::failed && start_calls == 0 && ble.mode() == motolink::Ble::Mode::off);
  service_started(); ble.process(2); ble.end();
  assert(ble.state() == BleState::failed && deinit_calls == deinit_before_config_error + 1);
  adv_config_result = 0;

  assert(begin_at(0)); service_started();
  adv.adv_data_cmpl.status = 7;
  gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv); ble.process(1);
  assert(ble.state() == BleState::failed && start_calls == 0);
  ble.end(); adv.adv_data_cmpl.status = 0;
  assert(begin_at(0)); service_started(); adv_start_result = 12;
  gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv); ble.process(1);
  assert(ble.state() == BleState::failed); ble.end(); adv_start_result = 0;
  assert(begin_at(0)); service_started();
  gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv);
  adv.adv_start_cmpl.status = 9;
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv); ble.process(2);
  assert(ble.state() == BleState::failed); ble.end(); adv.adv_start_cmpl.status = 0;

  assert(begin_at(0));
  const auto config_before_boot = config_calls;
  const auto start_before_boot = start_calls;
  gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv);
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
  ble.process(0);
  assert(ble.state() == BleState::starting && start_calls == start_before_boot);
  service_started();
  assert(config_calls == config_before_boot + 1);
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);  // No start request yet.
  e.connect.conn_id = 7; gatt(ESP_GATTS_CONNECT_EVT, profile, &e);
  ble.process(1);
  assert(ble.state() == BleState::starting && start_calls == start_before_boot);
  gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv);
  gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv);  // No duplicate start request.
  assert(start_calls == start_before_boot + 1);
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv); ble.process(2);
  assert(ble.state() == BleState::advertising &&
         ble.try_notify_imu({}) == motolink::ImuNotifyResult::not_connected);
  e.connect.conn_id = 7; gatt(ESP_GATTS_CONNECT_EVT, profile, &e); ble.process(3);
  assert(ble.state() == BleState::connected &&
         ble.try_notify_imu({}) == motolink::ImuNotifyResult::not_subscribed);
  uint8_t ccc[] = {2, 0}; // Indication is not supported.
  e.write = {cccd, 0, 7, 1, false, true, 2, ccc};
  gatt(ESP_GATTS_WRITE_EVT, profile, &e);
  assert(last_status == ESP_GATT_REQ_NOT_SUPPORTED && !ble.notify_imu({}));
  ccc[0] = 1;
  e.write.len = 1; gatt(ESP_GATTS_WRITE_EVT, profile, &e);
  assert(last_status == ESP_GATT_INVALID_ATTR_LEN && !ble.notify_imu({}));
  e.write.len = 2; gatt(ESP_GATTS_WRITE_EVT, profile, &e);
  assert(last_status == ESP_GATT_OK);
  e.read = {cccd, 0, 7, 2}; gatt(ESP_GATTS_READ_EVT, profile, &e);
  assert(last_response.attr_value.len == 2 && last_response.attr_value.value[0] == 1);
  // Subscribing to IMU must not enable the unregistered NAV path.
  assert(!ble.notify_nav({}) && notify_calls == 0);
  motolink::ImuPayload sample{}; sample.gx = -123; sample.timestamp_ms = 25;
  motolink::ImuTelemetry telemetry{};
  motolink::ImuSample raw{};
  telemetry.publish(raw, ble);
  assert(telemetry.valid_samples == 0 && notify_calls == 0);
  raw.valid = true; raw.gx = 537;
  telemetry.publish(raw, ble);
  assert(telemetry.valid_samples == 1 && telemetry.gyro_range_drops == 1 && notify_calls == 0);
  raw.gx = -2; raw.timestamp_ms = 25;
  telemetry.publish(raw, ble);
  assert(telemetry.valid_samples == 2 && telemetry.notify_queued == 1 && notify_calls == 1 && last_peer == 7);
  assert(last_frame.gx == -122 && last_frame.timestamp_ms == 25);
  e.congest = {7, true}; gatt(ESP_GATTS_CONGEST_EVT, profile, &e);
  assert(telemetry.publish(raw, ble) == motolink::ImuNotifyResult::congested);
  assert(telemetry.valid_samples == 3 && telemetry.notify_queued == 1 && notify_calls == 1);
  e.congest.congested = false; gatt(ESP_GATTS_CONGEST_EVT, profile, &e);
  notify_result = 1;
  assert(telemetry.publish(raw, ble) == motolink::ImuNotifyResult::stack_rejected);
  notify_result = 0;
  assert(telemetry.valid_samples == 4 && telemetry.notify_queued == 1 && notify_calls == 2);

  e.disconnect.conn_id = 7; gatt(ESP_GATTS_DISCONNECT_EVT, profile, &e); ble.process(4);
  telemetry.publish(raw, ble);
  assert(telemetry.valid_samples == 5 && telemetry.notify_queued == 1 && notify_calls == 2 && ble.state() == BleState::starting);
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
  e.connect.conn_id = 8; gatt(ESP_GATTS_CONNECT_EVT, profile, &e);
  gatt(ESP_GATTS_WRITE_EVT, profile, &e);  // Old connection cannot subscribe a new one.
  assert(!ble.notify_imu(sample) && notify_calls == 2);
  e.read.conn_id = 8; gatt(ESP_GATTS_READ_EVT, profile, &e);
  assert(last_response.attr_value.value[0] == 0);
  e.write.conn_id = 8; gatt(ESP_GATTS_WRITE_EVT, profile, &e);
  telemetry.publish(raw, ble);
  assert(telemetry.valid_samples == 6 && telemetry.notify_queued == 2 && telemetry.gyro_range_drops == 1);
  assert(last_peer == 8 && notify_calls == 3);
  ccc[0] = 0; gatt(ESP_GATTS_WRITE_EVT, profile, &e);
  assert(!ble.notify_imu(sample) && notify_calls == 3);
  e.disconnect.conn_id = 8; gatt(ESP_GATTS_DISCONNECT_EVT, profile, &e);
  ble.process(5);
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
  ble.end(); assert(ble.state() == BleState::off && stop_calls == 1);
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv); ble.process(5);
  assert(ble.state() == BleState::off);
  // Initial registration never completes. Use wrapping millis to exercise the deadline.
  constexpr uint32_t boot = UINT32_MAX - 100;
  const auto deinit_before_timeout = deinit_calls;
  const auto config_before_timeout = config_calls;
  assert(begin_at(boot));
  ble.process(boot + 4999u);
  assert(ble.state() == BleState::starting);
  ble.process(boot + 5000u);
  assert(ble.state() == BleState::failed && ble.mode() == motolink::Ble::Mode::off);
  service_started();  // Late registration/service callbacks must not restart advertising.
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
  ble.process(boot + 5001u);
  assert(ble.state() == BleState::failed && config_calls == config_before_timeout);
  assert(deinit_calls == deinit_before_timeout + 1 && stop_calls == 2);

  // The controller accepted the start request but never returned its completion.
  assert(begin_at(10)); service_started();
  gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv);
  ble.process(5010);
  assert(ble.state() == BleState::failed && stop_calls == 3);
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
  assert(!ble.notify_imu({}));

  // A clean begin works after teardown, and the boot deadline does not apply on reconnect.
  assert(begin_at(100)); service_started();
  gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv);
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
  e.connect.conn_id = 7; gatt(ESP_GATTS_CONNECT_EVT, profile, &e);
  e.disconnect.conn_id = 7; gatt(ESP_GATTS_DISCONNECT_EVT, profile, &e);
  ble.process(6000);
  assert(ble.state() == BleState::starting);
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
  ble.process(6001);
  assert(ble.state() == BleState::advertising);
  ble.process(11000);
  assert(ble.state() == BleState::advertising);
  ble.end();
  // Connection drops but the second advertising-complete callback never arrives.
  // Timeout is relative to the second request, independent of the initial boot,
  // and a late callback cannot resurrect a stopped controller.
  constexpr uint32_t disconnected = UINT32_MAX - 25u;
  assert(begin_at(disconnected - 7000u)); service_started();
  gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv);
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
  e.connect.conn_id = 7; gatt(ESP_GATTS_CONNECT_EVT, profile, &e);
  ble.process(disconnected - 10u);
  const auto requests_before = start_calls;
  e.disconnect.conn_id = 7; gatt(ESP_GATTS_DISCONNECT_EVT, profile, &e);
  clock_us = static_cast<int64_t>(disconnected) * 1000;
  ble.process(disconnected);
  assert(ble.state() == BleState::starting && start_calls == requests_before + 1);
  ble.process(disconnected + 4999u);
  assert(ble.state() == BleState::starting && start_calls == requests_before + 1);
  const auto deinit_before_restart_timeout = deinit_calls;
  const auto stop_before_restart_timeout = stop_calls;
  ble.process(disconnected + 5000u);
  assert(ble.state() == BleState::failed && ble.mode() == motolink::Ble::Mode::off);
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
  e.connect.conn_id = 8; gatt(ESP_GATTS_CONNECT_EVT, profile, &e);
  ble.process(disconnected + 5001u);
  assert(ble.state() == BleState::failed && !ble.notify_imu(sample));
  assert(deinit_calls == deinit_before_restart_timeout + 1);
  assert(stop_calls == stop_before_restart_timeout + 1);
  assert(begin_at(6000u) && ble.state() == BleState::starting);
  ble.end();
  // The first advertising request can fail to enter BTC too. A second
  // rejection is terminal, and registration time consumes the same budget.
  for (uint32_t elapsed : {4999u, 5000u}) {
    assert(begin_at(100)); service_started();
    const auto starts = start_calls;
    adv_start_result = ESP_FAIL;
    gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv);
    assert(start_calls == starts + 1);
    ble.process(100 + elapsed);
    ble.process(6000);
    assert(ble.state() == BleState::failed);
    assert(start_calls == starts + (elapsed < 5000 ? 2 : 1));
    adv_start_result = ESP_OK;
    ble.end();
  }
  struct RestartCase { uint32_t delay; bool controller_busy; };
  for (auto scenario : {RestartCase{1, false}, RestartCase{5000, false}, RestartCase{1, true}}) {
    const auto delay = scenario.delay;
    assert(begin_at(0)); service_started();
    gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv);
    gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
    e.connect.conn_id = 7; gatt(ESP_GATTS_CONNECT_EVT, profile, &e);
    ble.process(2);
    e.disconnect.conn_id = 7; gatt(ESP_GATTS_DISCONNECT_EVT, profile, &e);
    const int before = start_calls;
    const bool busy = scenario.controller_busy;
    adv_start_result = busy ? ESP_OK : ESP_FAIL;
    clock_us = 3000;
    ble.process(3);
    if (busy) {
      adv.adv_start_cmpl.status = ESP_BT_STATUS_HCI_CONTROLLER_BUSY;
      gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
    }
    assert(ble.state() == BleState::starting && start_calls == before + 1);
    ble.process(3 + delay);
    if (busy) {
      gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
      adv.adv_start_cmpl.status = ESP_BT_STATUS_SUCCESS;
    }
    ble.process(4 + delay);
    assert(ble.state() == BleState::failed && start_calls == before + (delay < 5000 ? 2 : 1));
    adv_start_result = ESP_OK;
    ble.end();
  }
  // The retry request itself can fail instead of timing out.
  assert(begin_at(0)); service_started();
  gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv);
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
  e.connect.conn_id = 7; gatt(ESP_GATTS_CONNECT_EVT, profile, &e);
  ble.process(2);
  assert(ble.state() == BleState::connected);
  e.disconnect.conn_id = 7; gatt(ESP_GATTS_DISCONNECT_EVT, profile, &e);
  const auto before_retry_error = deinit_calls;
  adv_start_result = 12;
  ble.process(3);
  assert(ble.state() == BleState::failed && ble.mode() == motolink::Ble::Mode::off);
  assert(deinit_calls == before_retry_error + 1 && !ble.notify_imu(sample));
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
  ble.process(4);
  assert(ble.state() == BleState::failed && deinit_calls == before_retry_error + 1);
  adv_start_result = 0;
  assert(begin_at(5) && ble.state() == BleState::starting);
  service_started();
  gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv);
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv); ble.process(6);
  assert(ble.state() == BleState::advertising);
  ble.end();
  // The board timestamp can predate sensor and console initialization.
  // Bluetooth still gets the full interval once GATT registration starts.
  clock_us = 2600000;
  assert(ble.begin(0));
  ble.process(7599);
  assert(ble.state() == BleState::starting);
  service_started();
  gap(ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, &adv);
  gap(ESP_GAP_BLE_ADV_START_COMPLETE_EVT, &adv);
  ble.process(7600);
  assert(ble.state() == BleState::advertising);
  ble.end();

  clock_us = 2600000;
  assert(ble.begin(0));
  ble.process(7600);
  assert(ble.state() == BleState::failed);

  sensor_to_gatt();
  invalid_handles();
  std::puts("PASS: GAP and IMU GATT startup/restart errors and timeouts, subscription and congestion (fake ESP-IDF)");
}

#endif
