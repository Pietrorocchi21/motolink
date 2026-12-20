set(motocan_source)
if(CONFIG_MOTOLINK_BLE_CLIENT_ENABLED)
  set(motocan_source "../../src/motocan.cpp")
endif()

set(storage_probe_source)
if(CONFIG_MOTOLINK_STORAGE_PROBE)
  set(storage_probe_source "../../src/storage_probe.cpp")
endif()

idf_component_register(
  SRCS "app_main.cpp" "../../third_party/bmi270/bmi2.c" "../../third_party/bmi270/bmi270.c" "../../src/core.cpp" "../../src/nmea.cpp" "../../src/gnss_uart.cpp"
         "../../src/imu.cpp" "../../src/imu_spi.cpp" "../../src/imu_payload.cpp" "../../src/ble.cpp" "../../src/storage.cpp" "../../src/storage_log_writer.cpp"
         "../../src/can.cpp" "../../src/status.cpp" "../../src/board.cpp" ${motocan_source} ${storage_probe_source}
  INCLUDE_DIRS "../../include"
  PRIV_INCLUDE_DIRS "../../third_party/bmi270"
  REQUIRES driver esp_timer esp_system esp_wifi bt
           nvs_flash sdmmc fatfs esp_adc
  PRIV_REQUIRES esp_app_format
)
if(CONFIG_MOTOLINK_N16R8_LCD_BENCH)
  idf_component_optional_requires(PRIVATE esp_lcd esp_hw_support)
endif()
target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_11)
