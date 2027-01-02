#include "motolink/imu.hpp"
#include "bmi270.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
#include "motolink/bench_imu_timing.hpp"
#include "esp_timer.h"
#endif
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <cstring>

namespace motolink {
namespace {
constexpr char tag[] = "imu";
constexpr uint16_t chunk_bytes = 32;  // BMI270 config writes are even-sized.
constexpr uint32_t max_payload = chunk_bytes + 1;  // Allow the SPI read dummy.
constexpr uint32_t frame_bytes = (max_payload + 1 + 3) & ~3u;
constexpr uint8_t sensors[] = {BMI2_ACCEL, BMI2_GYRO, BMI2_TEMP};
constexpr uint8_t sensor_count = sizeof(sensors) / sizeof(sensors[0]);
constexpr uint8_t data_ready = BMI2_DRDY_ACC | BMI2_DRDY_GYR;
spi_device_handle_t imu_spi_handle = nullptr;
bmi2_dev device{};

BMI2_INTF_RETURN_TYPE read_spi(uint8_t reg, uint8_t* data, uint32_t len, void* context) {
  if (!context || !data || len == 0 || len > max_payload) return BMI2_E_COM_FAIL;
  alignas(4) uint8_t tx[frame_bytes] = {};
  alignas(4) uint8_t rx[frame_bytes] = {};
  tx[0] = reg; // The vendor API already set the read bit.
  spi_transaction_t trans{};
  trans.length = (len + 1) * 8;
  trans.rxlength = trans.length;
  trans.tx_buffer = tx;
  trans.rx_buffer = rx;
#if CONFIG_MOTOLINK_N16R8_LCD_BENCH
  if (bench_imu_timing().read(esp_timer_get_time, [&] {
        return spi_device_polling_transmit(static_cast<spi_device_handle_t>(context), &trans);
      }) != ESP_OK) {
#else
  if (spi_device_polling_transmit(static_cast<spi_device_handle_t>(context), &trans) != ESP_OK) {
#endif
    return BMI2_E_COM_FAIL;
  }
  // Drop only the response clocked with the address. Bosch handles its own dummy byte.
  std::memcpy(data, rx + 1, len);
  return BMI2_INTF_RET_SUCCESS;
}

BMI2_INTF_RETURN_TYPE write_spi(uint8_t reg, const uint8_t* data, uint32_t len, void* context) {
  if (!context || !data || len == 0 || len > chunk_bytes) return BMI2_E_COM_FAIL;
  alignas(4) uint8_t tx[frame_bytes] = {};
  tx[0] = reg; // The vendor API already cleared the write bit.
  std::memcpy(tx + 1, data, len);
  spi_transaction_t trans{};
  trans.length = (len + 1) * 8;
  trans.tx_buffer = tx;
  return spi_device_polling_transmit(static_cast<spi_device_handle_t>(context), &trans) == ESP_OK
      ? BMI2_INTF_RET_SUCCESS : BMI2_E_COM_FAIL;
}

void delay_us(uint32_t period, void*) {
  // FreeRTOS delays start at the next tick; add a tick to ensure the vendor's
  // minimum on longer waits. Use ROM delay directly for sub-tick requests.
  constexpr uint32_t tick_us = 1000000 / configTICK_RATE_HZ;
  if (period < tick_us) esp_rom_delay_us(period);
  else vTaskDelay((period + tick_us - 1) / tick_us + 1);
}

int8_t configure_motion() {
  bmi2_sens_config config[2]{};
  config[0].type = BMI2_ACCEL;
  config[1].type = BMI2_GYRO;
  auto result = bmi2_get_sensor_config(config, 2, &device);
  if (result != BMI2_OK) return result;
  config[0].cfg.acc.odr = BMI2_ACC_ODR_100HZ;
  config[0].cfg.acc.range = BMI2_ACC_RANGE_4G;
  config[1].cfg.gyr.odr = BMI2_GYR_ODR_100HZ;
  config[1].cfg.gyr.range = BMI2_GYR_RANGE_2000;
  result = bmi2_set_sensor_config(config, 2, &device);
  if (result != BMI2_OK) return result;
  return bmi2_sensor_enable(sensors, sensor_count, &device);
}

// A successful SPI write does not prove that the configured scale latched.
// Verify the settings used to interpret measurements before exposing the IMU.
bool verify_motion() {
  bmi2_sens_config config[2]{};
  config[0].type = BMI2_ACCEL;
  config[1].type = BMI2_GYRO;
  auto result = bmi2_get_sensor_config(config, 2, &device);
  uint8_t power = 0;
  if (result == BMI2_OK) result = bmi2_get_regs(BMI2_PWR_CTRL_ADDR, &power, 1, &device);
  // A successful upload precedes motion enable. Check the internal
  // status again even if the power and range registers look correct.
  uint8_t status = 0;
  if (result == BMI2_OK) result = bmi2_get_internal_status(&status, &device);
  if (result != BMI2_OK) {
    ESP_LOGE(tag, "BMI270 motion readback failed: %d", static_cast<int>(result));
    return false;
  }
  const auto message = status & BMI2_CONFIG_LOAD_STATUS_MASK;
  if (message != BMI2_INIT_OK) {
    ESP_LOGE(tag, "BMI270 motion status: %u", static_cast<unsigned>(message));
    return false;
  }
  constexpr uint8_t powered = BMI2_ACC_EN_MASK | BMI2_GYR_EN_MASK | BMI2_TEMP_EN_MASK;
  if ((power & powered) != powered ||
      config[0].cfg.acc.odr != BMI2_ACC_ODR_100HZ ||
      config[0].cfg.acc.range != BMI2_ACC_RANGE_4G ||
      config[1].cfg.gyr.odr != BMI2_GYR_ODR_100HZ ||
      config[1].cfg.gyr.range != BMI2_GYR_RANGE_2000) {
    ESP_LOGE(tag, "BMI270 motion configuration did not latch");
    return false;
  }
  return true;
}
}  // namespace

bool Imu::begin(uint32_t) {
  if (initialized_) return true;
  if (!imu_spi_handle) {
    ESP_LOGE(tag, "SPI device not initialized");
    return false;
  }
  device = {};
  device.intf = BMI2_SPI_INTF;
  device.intf_ptr = imu_spi_handle;
  device.read = read_spi;
  device.write = write_spi;
  device.delay_us = delay_us;
  device.read_write_len = chunk_bytes;

  // Includes reset, identification, and vendor configuration upload/check.
  auto result = bmi270_init(&device);
  if (result != BMI2_OK) {
    ESP_LOGE(tag, "BMI270 initialization failed: %d", static_cast<int>(result));
    return false;
  }
  result = configure_motion();
  if (result != BMI2_OK) {
    bmi2_sensor_disable(sensors, sensor_count, &device);
    ESP_LOGE(tag, "BMI270 motion configuration failed: %d", static_cast<int>(result));
    return false;
  }
  if (!verify_motion()) {
    bmi2_sensor_disable(sensors, sensor_count, &device);
    return false;
  }
  // This bench profile polls data-ready bits, with no automatic calibration.
  initialized_ = true;
  mode_ = Mode::active;
  return true;
}

void Imu::end() {
  if (initialized_) bmi2_sensor_disable(sensors, sensor_count, &device);
  initialized_ = false;
  mode_ = Mode::off;
  last_read_state_ = ReadState::inactive;
}

ImuSample Imu::read(uint32_t now_ms) {
  ImuSample sample{};
  sample.timestamp_ms = now_ms;
  last_read_state_ = ReadState::inactive;
  if (!initialized_) return sample;

  bmi2_sens_data data{};
  if (bmi2_get_sensor_data(&data, &device) != BMI2_OK) {
    last_read_state_ = ReadState::read_failed;
    return sample;
  }
  if ((data.status & data_ready) != data_ready) {
    last_read_state_ = ReadState::not_ready;
    return sample;
  }
  int16_t temp = 0;
  if (bmi2_get_temperature_data(&temp, &device) != BMI2_OK) {
    last_read_state_ = ReadState::read_failed;
    return sample;
  }
  if (temp == INT16_MIN) {
    last_read_state_ = ReadState::temperature_invalid;
    return sample;
  }
  // SPI completion is not an acknowledgement from the chip. For example,
  // a stuck-high MISO reports ready status and seemingly valid signed -1s.
  // Check identity before publishing, not the measurement byte pattern.
  // Verify both output rates and ranges in a single read-only burst.
  static_assert(BMI2_GYR_CONF_ADDR == BMI2_ACC_CONF_ADDR + 2, "BMI270 register layout");
  uint8_t motion[4]{};
  // Ready bits can coexist with a stopped sensor. Read the runtime
  // message directly: bmi2_get_internal_status waits 20 ms for ASIC init.
  uint8_t status = 0;
  if (!self_test() ||
      bmi2_get_regs(BMI2_INTERNAL_STATUS_ADDR, &status, 1, &device) != BMI2_OK ||
      (status & BMI2_CONFIG_LOAD_STATUS_MASK) != BMI2_INIT_OK ||
      bmi2_get_regs(BMI2_ACC_CONF_ADDR, motion, sizeof(motion), &device) != BMI2_OK ||
      (motion[0] & BMI2_ACC_ODR_MASK) != BMI2_ACC_ODR_100HZ ||
      (motion[1] & BMI2_ACC_RANGE_MASK) != BMI2_ACC_RANGE_4G ||
      (motion[2] & BMI2_GYR_ODR_MASK) != BMI2_GYR_ODR_100HZ ||
      (motion[3] & BMI2_GYR_RANGE_MASK) != BMI2_GYR_RANGE_2000) {
    last_read_state_ = ReadState::read_failed;
    return sample;
  }
  sample.ax = data.acc.x;
  sample.ay = data.acc.y;
  sample.az = data.acc.z;
  sample.gx = data.gyr.x;
  sample.gy = data.gyr.y;
  sample.gz = data.gyr.z;
  sample.temperature = temp;
  sample.valid = true;
  last_read_state_ = ReadState::valid;
  return sample;
}

bool Imu::self_test() const {
  uint8_t chip_id = 0;
  return initialized_ && bmi2_get_regs(BMI2_CHIP_ID_ADDR, &chip_id, 1, &device) == BMI2_OK &&
         chip_id == BMI270_CHIP_ID;
}

void imu_set_spi_handle(void* handle) {
  imu_spi_handle = static_cast<spi_device_handle_t>(handle);
}
}  // namespace motolink
