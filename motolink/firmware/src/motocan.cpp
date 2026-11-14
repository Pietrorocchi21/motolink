#include "motolink/motocan.hpp"
#include <esp_log.h>
#include <esp_gap_ble_api.h>
#include <esp_gattc_api.h>
#include <string.h>

static const char* TAG = "MotoCanClient";

MotoCanClient::MotoCanClient() : _state(STATE_IDLE) {}

void MotoCanClient::begin() {
    ESP_LOGI(TAG, "Initializing MotoCAN Client...");
}

void MotoCanClient::process(uint32_t now) {
    if (_state == STATE_IDLE) {
        start_scan();
    }
}

void MotoCanClient::start_scan() {
    ESP_LOGI(TAG, "Starting scan for MotoCAN adapters...");
    esp_ble_gap_start_scanning(30);
    _state = STATE_SCANNING;
}

void MotoCanClient::handle_notify(uint8_t* data, uint16_t len) {
    if (len == sizeof(MotoData)) {
        memcpy(&_last_data, data, len);
        ESP_LOGD(TAG, "Received new MotoData: RPM %d", _last_data.rpm);
    }
}

bool MotoCanClient::request_faults() {
    return true;
}
