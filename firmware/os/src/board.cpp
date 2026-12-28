#include "motolink/board.hpp"
#include "motolink/board_bus_pins.hpp"
#include "motolink/gnss_uart.hpp"
#include "motolink/imu_spi.hpp"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "motolink/imu.hpp"
#include "motolink/motocan.hpp"

namespace motolink {

#if CONFIG_MOTOLINK_N16R8_CANDIDATE
static_assert(CONFIG_MOTOLINK_IMU_SPI_HOST == 2 && CONFIG_MOTOLINK_IMU_CS == 5 &&
              CONFIG_MOTOLINK_IMU_INT == 6 && CONFIG_MOTOLINK_GNSS_RX == 4 &&
              CONFIG_MOTOLINK_LED_GPIO == 2 && CONFIG_MOTOLINK_BTN_GPIO == 0 &&
              CONFIG_MOTOLINK_STORAGE_SLOT == 0, "Unexpected N16R8 bench pin configuration");
#endif
static_assert(board_bus_pins::profile_supported(CONFIG_MOTOLINK_IMU_ENABLED,
                                              CONFIG_MOTOLINK_STORAGE_ENABLED),
              "BMI270 SPI and microSD SDMMC share GPIOs on this board profile; "
              "disable one before building.");

static_assert(board_bus_pins::imu_pins_supported(CONFIG_MOTOLINK_IMU_ENABLED,
                                                CONFIG_MOTOLINK_IMU_CS, CONFIG_MOTOLINK_IMU_INT),
              "BMI270 CS and INT must be distinct from each other and the fixed SPI signals.");

static_assert(board_bus_pins::gnss_sd_pins_supported(CONFIG_MOTOLINK_GNSS_ENABLED,
                                                   CONFIG_MOTOLINK_STORAGE_ENABLED,
                                                   CONFIG_MOTOLINK_GNSS_RX),
              "GNSS UART RX overlaps microSD SDMMC CLK/CMD/D0; "
              "check the board pin configuration before building.");

static_assert(board_bus_pins::gnss_imu_pins_supported(CONFIG_MOTOLINK_GNSS_ENABLED,
                                                    CONFIG_MOTOLINK_IMU_ENABLED,
                                                    CONFIG_MOTOLINK_GNSS_RX,
                                                    CONFIG_MOTOLINK_IMU_CS,
                                                    CONFIG_MOTOLINK_IMU_INT),
              "GNSS UART RX overlaps the BMI270 SPI, CS or INT pin.");

static constexpr char tag[] = "board";

#if CONFIG_MOTOLINK_GNSS_RX_GUARD || CONFIG_MOTOLINK_GNSS_TRIP_ASYNC_BENCH
static GnssUart gnss_uart{GnssUart::ResumePolicy::monitor_discontinuities};
#else
static GnssUart gnss_uart;
#endif
static ImuSpi imu_spi;
static adc_oneshot_unit_handle_t adc_handle = nullptr;
static adc_cali_handle_t adc_cali_handle = nullptr;

uint32_t board_init(const BoardConfig& cfg, uint32_t now_ms,
                    Nmea* gnss, Imu* imu, Ble* ble, Storage* storage, Can* can,
                    MotoCanClient* motocan, PowerMonitor* power,
                    StatusLed* led, ServiceButton* btn) {
  uint32_t initialized = 0;

  if (led) {
    led->begin(cfg.led_gpio, cfg.led_active_high);
    if (led->initialized()) {
      led->set_pattern(LedPattern::slow_blink);
      initialized |= MOD_LED;
    } else {
      ESP_LOGE(tag, "Status LED init failed on GPIO %d", cfg.led_gpio);
    }
  }

  if (btn) {
    btn->begin(cfg.btn_gpio, cfg.btn_active_low);
    if (btn->initialized()) initialized |= MOD_BTN;
    else ESP_LOGE(tag, "Service button init failed on GPIO %d", cfg.btn_gpio);
  }

  if (gnss && CONFIG_MOTOLINK_GNSS_ENABLED) {
    const auto err = gnss_uart.begin(cfg.gnss_rx, cfg.gnss_baud);
    if (err == ESP_OK) {
      initialized |= MOD_GNSS;
      ESP_LOGI(tag, "GNSS UART initialized on GPIO %d @ %lu baud", cfg.gnss_rx, cfg.gnss_baud);
    } else {
      ESP_LOGE(tag, "GNSS UART init failed: %s", esp_err_to_name(err));
    }
  }

  if (imu && CONFIG_MOTOLINK_IMU_ENABLED) {
    ImuSpi::BeginReport report;
    const auto err = (board_bus_pins::imu_pins_supported(true, cfg.imu_cs, cfg.imu_int) &&
                      board_bus_pins::gnss_imu_pins_supported(CONFIG_MOTOLINK_GNSS_ENABLED,
                          true, cfg.gnss_rx, cfg.imu_cs, cfg.imu_int))
        ? imu_spi.begin(*imu, now_ms, cfg.imu_spi_host, cfg.imu_cs, &report) : ESP_ERR_INVALID_ARG;
    if (err == ESP_OK) {
      initialized |= MOD_IMU;
      ESP_LOGI(tag, "IMU initialized on SPI host %d CS %d", cfg.imu_spi_host, cfg.imu_cs);
      gpio_config_t io_conf = {};
      io_conf.intr_type = GPIO_INTR_POSEDGE;
      io_conf.mode = GPIO_MODE_INPUT;
      io_conf.pin_bit_mask = (1ULL << cfg.imu_int);
      io_conf.pull_down_en = GPIO_PULLDOWN_ENABLE;
      gpio_config(&io_conf);
    } else {
      ESP_LOGE(tag, "IMU init failed at %s: %s", report.stage, esp_err_to_name(err));
      if (report.cleanup != ESP_OK) {
        ESP_LOGE(tag, "IMU SPI cleanup also failed: %s", esp_err_to_name(report.cleanup));
      }
    }
  }

  if (ble && CONFIG_MOTOLINK_BLE_ENABLED) {
    if (ble->begin(now_ms, cfg.ble_name)) {
      initialized |= MOD_BLE;
      ESP_LOGI(tag, "BLE initialized");
    }
  }

  if (storage && CONFIG_MOTOLINK_STORAGE_ENABLED) {
    if (storage->begin(now_ms)) {
      initialized |= MOD_STORAGE;
      ESP_LOGI(tag, "Storage initialized");
    }
  }

  // CAN is DISABLED on Core (handled by MotoCAN Adapter via BLE)
  if (can && CONFIG_MOTOLINK_CAN_ENABLED) {
    if (can->begin(now_ms, Can::Mode::listen_only, cfg.can_bitrate)) {
      initialized |= MOD_CAN;
      ESP_LOGI(tag, "CAN initialized");
    }
  }

  // Power monitoring (ADC)
  if (power && CONFIG_MOTOLINK_POWER_MONITOR) {
    adc_oneshot_unit_init_cfg_t init_config = {
      .unit_id = ADC_UNIT_1,
      .clk_src = {},  // Zero keeps the ESP-IDF default clock.
      .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    adc_oneshot_unit_handle_t unit = nullptr;
    esp_err_t err = adc_oneshot_new_unit(&init_config, &unit);
    if (err == ESP_OK) {
      adc_oneshot_chan_cfg_t chan_config = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
      };
      err = adc_oneshot_config_channel(unit, static_cast<adc_channel_t>(cfg.power_adc_channel), &chan_config);
    }
    if (err == ESP_OK) {
      adc_cali_curve_fitting_config_t cali_config = {
        .unit_id = ADC_UNIT_1,
        .chan = static_cast<adc_channel_t>(cfg.power_adc_channel),
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
      };
      err = adc_cali_create_scheme_curve_fitting(&cali_config, &adc_cali_handle);
    }
    if (err == ESP_OK) {
      adc_handle = unit;
      power->initialized = true;
      power->adc_channel = cfg.power_adc_channel;
      power->vref_mv = 3300;
      power->divider_ratio = 11;  // 10:1 divider for 12V system
      initialized |= MOD_POWER;
      ESP_LOGI(tag, "Power monitor initialized on ADC channel %d", cfg.power_adc_channel);
    } else {
      if (unit) adc_oneshot_del_unit(unit);
      ESP_LOGE(tag, "Power monitor init failed: %s", esp_err_to_name(err));
    }
  }

  // MotoCAN Adapter BLE Client
#if CONFIG_MOTOLINK_BLE_CLIENT_ENABLED
  if (motocan && CONFIG_MOTOLINK_BLE_CLIENT_ENABLED) {
    if (motocan->begin(now_ms, cfg.motocan_name_prefix)) {
      initialized |= MOD_MOTOCAN;
      ESP_LOGI(tag, "MotoCAN client initialized");
    }
  }

#endif
  return initialized;
}

void board_deinit(Nmea* gnss, Imu* imu, Ble* ble, Storage* storage, Can* can,
                  MotoCanClient* motocan, PowerMonitor* power,
                  StatusLed* led, ServiceButton* btn) {
  if (gnss) {
    const auto err = gnss_uart.end();
    if (err != ESP_OK) ESP_LOGE(tag, "GNSS UART shutdown failed: %s", esp_err_to_name(err));
  }
  if (imu) {
    const auto err = imu_spi.end();
    if (err != ESP_OK) ESP_LOGE(tag, "IMU SPI shutdown failed: %s", esp_err_to_name(err));
  }
  if (ble) ble->end();
  if (storage) storage->end();
  if (can) can->end();
#if CONFIG_MOTOLINK_BLE_CLIENT_ENABLED
  if (motocan) motocan->end();
#endif
  if (power && power->initialized) {
    if (adc_cali_handle) adc_cali_delete_scheme_curve_fitting(adc_cali_handle);
    if (adc_handle) adc_oneshot_del_unit(adc_handle);
    power->initialized = false;
  }
  if (led) led->end();
  if (btn) btn->end();
}

void board_update(uint32_t now_ms, Nmea* gnss, Imu* imu, Ble* ble,
                  Storage* storage, Can* can, MotoCanClient* motocan,
                  PowerMonitor* power, StatusLed* led, ServiceButton* btn) {
  if (gnss && CONFIG_MOTOLINK_GNSS_ENABLED) gnss_uart.poll(*gnss, now_ms);
  if (led) led->update(now_ms);
  // The app owns polling so button events are not consumed twice.
  if (ble) ble->process(now_ms);
  if (can) can->process(now_ms);
#if CONFIG_MOTOLINK_BLE_CLIENT_ENABLED
  if (motocan) motocan->process(now_ms);
#endif
  if (power && power->initialized) {
    // Power monitor reading handled by app_main
  }
  static uint32_t last_storage_sync_ms = 0;
  if (storage && storage->state() == StorageState::mounted &&
      now_ms - last_storage_sync_ms >= 1000) {
    last_storage_sync_ms = now_ms;
    if (!storage->sync()) ESP_LOGE(tag, "Storage flush failed");
  }
}

}  // namespace motolink
