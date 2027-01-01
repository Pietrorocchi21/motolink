#pragma once
#include <cstdint>
#include <cstdio>
using esp_err_t = int;
constexpr int ESP_BT_STATUS_HCI_CONTROLLER_BUSY = 0x13a;
constexpr int ESP_FAIL = -1, ESP_OK = 0, ESP_BT_MODE_BLE = 1, ESP_BT_STATUS_SUCCESS = 0;
constexpr int ADV_TYPE_IND = 0, BLE_ADDR_TYPE_PUBLIC = 0, ADV_CHNL_ALL = 7;
constexpr int ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY = 0;
constexpr int ESP_BLE_ADV_FLAG_GEN_DISC = 2, ESP_BLE_ADV_FLAG_BREDR_NOT_SPT = 4;
struct esp_bt_controller_config_t { int stub; };
#define BT_CONTROLLER_INIT_CONFIG_DEFAULT() {0}
#define ESP_LOGE(tag, ...) do { (void)(tag); std::fprintf(stderr, __VA_ARGS__); std::fputc('\n', stderr); } while (0)
enum esp_gap_ble_cb_event_t { ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT, ESP_GAP_BLE_ADV_START_COMPLETE_EVT };
struct esp_ble_gap_cb_param_t { struct { int status; } adv_data_cmpl, adv_start_cmpl; };
struct esp_ble_adv_data_t { bool include_name = false; int flag = 0; };
struct esp_ble_adv_params_t { uint16_t adv_int_min, adv_int_max; int adv_type, own_addr_type, channel_map, adv_filter_policy; };
using GapCallback = void(*)(esp_gap_ble_cb_event_t, esp_ble_gap_cb_param_t*);
int nvs_flash_init();
constexpr int ESP_ERR_NVS_NO_FREE_PAGES = 0x110d, ESP_ERR_NVS_NEW_VERSION_FOUND = 0x1110;
int nvs_flash_erase();
const char* esp_err_to_name(esp_err_t);
int esp_bt_controller_init(esp_bt_controller_config_t*);
int esp_bt_controller_enable(int);
int esp_bt_controller_disable();
int esp_bt_controller_deinit();
int esp_bluedroid_init();
int esp_bluedroid_enable();
int esp_bluedroid_disable();
int esp_bluedroid_deinit();
int esp_ble_gap_register_callback(GapCallback);
int esp_ble_gap_set_device_name(const char*);
int esp_ble_gap_config_adv_data(esp_ble_adv_data_t*);
int esp_ble_gap_start_advertising(esp_ble_adv_params_t*);
int esp_ble_gap_stop_advertising();
using esp_gatt_if_t = uint8_t;
constexpr esp_gatt_if_t ESP_GATT_IF_NONE = 0xff;
enum esp_gatt_status_t { ESP_GATT_OK, ESP_GATT_INVALID_OFFSET, ESP_GATT_REQ_NOT_SUPPORTED, ESP_GATT_INVALID_ATTR_LEN, ESP_GATT_INVALID_HANDLE };
constexpr int ESP_GATT_UUID_PRI_SERVICE = 0x2800, ESP_GATT_UUID_CHAR_DECLARE = 0x2803,
  ESP_GATT_UUID_CHAR_CLIENT_CONFIG = 0x2902, ESP_GATT_AUTO_RSP = 1, ESP_GATT_RSP_BY_APP = 0,
  ESP_UUID_LEN_16 = 2, ESP_UUID_LEN_128 = 16, ESP_GATT_PERM_READ = 1, ESP_GATT_PERM_WRITE = 16,
  ESP_GATT_CHAR_PROP_BIT_NOTIFY = 16;
struct esp_gatts_attr_db_t {
  struct { uint8_t auto_rsp; } control;
  struct { uint16_t uuid_length; uint8_t* uuid_p; uint16_t perm, max_len, length; uint8_t* value; } desc;
};
struct esp_gatt_rsp_t { struct { uint16_t handle, offset, len; uint8_t value[32]; } attr_value; };
enum esp_gatts_cb_event_t { ESP_GATTS_REG_EVT, ESP_GATTS_CREAT_ATTR_TAB_EVT, ESP_GATTS_START_EVT,
  ESP_GATTS_CONNECT_EVT, ESP_GATTS_DISCONNECT_EVT, ESP_GATTS_READ_EVT, ESP_GATTS_WRITE_EVT, ESP_GATTS_CONGEST_EVT };
struct esp_ble_gatts_cb_param_t {
  struct { esp_gatt_status_t status; uint16_t app_id; } reg;
  struct { esp_gatt_status_t status; uint16_t num_handle; uint16_t* handles; } add_attr_tab;
  struct { esp_gatt_status_t status; uint16_t service_handle; } start;
  struct { uint16_t conn_id; } connect, disconnect;
  struct { uint16_t conn_id; bool congested; } congest;
  struct { uint16_t handle, offset, conn_id; uint32_t trans_id; } read;
  struct { uint16_t handle, offset, conn_id; uint32_t trans_id; bool is_prep, need_rsp; uint16_t len; uint8_t* value; } write;
};
using GattCallback = void(*)(esp_gatts_cb_event_t, esp_gatt_if_t, esp_ble_gatts_cb_param_t*);
int esp_ble_gatts_register_callback(GattCallback);
int esp_ble_gatts_app_register(uint16_t);
int esp_ble_gatts_create_attr_tab(const esp_gatts_attr_db_t*, esp_gatt_if_t, uint16_t, uint8_t);
int esp_ble_gatts_start_service(uint16_t);
int esp_ble_gatts_send_response(esp_gatt_if_t, uint16_t, uint32_t, esp_gatt_status_t, esp_gatt_rsp_t*);
int esp_ble_gatts_send_indicate(esp_gatt_if_t, uint16_t, uint16_t, uint16_t, uint8_t*, bool);
int64_t esp_timer_get_time();
