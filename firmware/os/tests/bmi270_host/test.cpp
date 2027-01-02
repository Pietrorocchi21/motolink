#include "fake_esp.hpp"
#include "bmi270.h"
#include "motolink/imu_spi.hpp"
#include "motolink/imu_payload.hpp"

#include <array>
#include <cstring>
#include <cassert>
#include <cstdio>

namespace {
SpiDevice spi;
std::array<uint8_t, 128> registers;
std::array<uint8_t, 8192> config;
size_t uploaded;
bool reject_config, fail_read, fail_temperature, miso_high;
unsigned transactions;
#ifdef OMNIRIQ_IMU_GATT_INTEGRATION
motolink::ImuSpi owner;
bool bus_open, attached;
unsigned fail_once, removals, releases;
#endif
int ignore_write_reg = -1;
int fail_readback_reg = -1;
bool motion_enable_attempted;
bool stop_on_enable;

void reset_chip(uint8_t chip_id = BMI270_CHIP_ID) {
  registers.fill(0);
  config.fill(0);
  registers[BMI2_CHIP_ID_ADDR] = chip_id;
  uploaded = 0;
  motion_enable_attempted = false;
}

void word(uint8_t reg, int16_t value) {
  registers[reg] = static_cast<uint8_t>(value);
  registers[reg + 1] = static_cast<uint16_t>(value) >> 8;
}
}

void esp_rom_delay_us(uint32_t) {}
void vTaskDelay(uint32_t) {}

int spi_device_polling_transmit(spi_device_handle_t handle, spi_transaction_t* t) {
  ++transactions;
#ifdef OMNIRIQ_IMU_GATT_INTEGRATION
  assert(bus_open && attached && handle == &spi);
  if (transactions == fail_once) return ESP_FAIL;
#endif
  assert(handle == &spi && t->length % 8 == 0);
  const size_t n = t->length / 8;
  const auto* tx = static_cast<const uint8_t*>(t->tx_buffer);
  assert(tx && n >= 2 && n <= 34);
  assert(reinterpret_cast<uintptr_t>(tx) % 4 == 0);
  const uint8_t reg = tx[0] & 0x7f;
  if (tx[0] & 0x80) {
    auto* rx = static_cast<uint8_t*>(t->rx_buffer);
    assert(rx && n >= 3 && t->rxlength == t->length);
    assert(reinterpret_cast<uintptr_t>(rx) % 4 == 0);
    if (miso_high) {
      std::memset(rx, 0xff, n);
      return ESP_OK;  // A floating/high MISO can still complete SPI transactions.
    }
    if ((fail_read && reg == BMI2_STATUS_ADDR) ||
        (fail_temperature && reg == BMI2_TEMPERATURE_0_ADDR)) return -1;
    if (motion_enable_attempted && reg == fail_readback_reg) {
      fail_readback_reg = -1;
      return -1;
    }
    rx[0] = 0x77;
    rx[1] = 0xb9; // Deliberately different from any expected chip ID or status.
    assert(reg + n - 2 <= registers.size());
    for (size_t i = 2; i < n; ++i) {
      assert(tx[i] == 0);
      rx[i] = registers[reg + i - 2];
    }
  } else {
    assert(!t->rx_buffer && reg + n - 1 <= registers.size());
    if (reg == BMI2_INIT_DATA_ADDR) {
      const auto addr = (registers[0x5b] | (registers[0x5c] << 4)) * 2u;
      assert(n == 33 && addr == uploaded && addr + n - 1 <= config.size());
      for (size_t i = 1; i < n; ++i) config[addr + i - 1] = tx[i];
      uploaded += n - 1;
    } else {
      for (size_t i = 1; i < n; ++i) {
        const auto address = reg + static_cast<int>(i) - 1;
        if (address == BMI2_PWR_CTRL_ADDR && (tx[i] & BMI2_GYR_EN_MASK)) {
          motion_enable_attempted = true;
          if (stop_on_enable) registers[BMI2_INTERNAL_STATUS_ADDR] = BMI2_SNS_STOP;
        }
        if (address != ignore_write_reg) registers[address] = tx[i];
      }
      if (reg == BMI2_INIT_CTRL_ADDR && (tx[1] & 1u)) {
        registers[BMI2_INTERNAL_STATUS_ADDR] = !reject_config && uploaded == config.size();
      }
    }
  }
  return ESP_OK;
}

#ifdef OMNIRIQ_IMU_GATT_INTEGRATION
int spi_bus_initialize(spi_host_device_t host, const spi_bus_config_t*, int) {
  assert(host == SPI3_HOST && !bus_open);
  bus_open = true;
  return ESP_OK;
}
int spi_bus_add_device(spi_host_device_t host, const spi_device_interface_config_t*,
                       spi_device_handle_t* result) {
  assert(host == SPI3_HOST && bus_open && !attached);
  attached = true;
  *result = &spi;
  return ESP_OK;
}
int spi_bus_remove_device(spi_device_handle_t handle) {
  assert(handle == &spi && bus_open && attached);
  attached = false;
  ++removals;
  return ESP_OK;
}
int spi_bus_free(spi_host_device_t host) {
  assert(host == SPI3_HOST && bus_open && !attached);
  bus_open = false;
  ++releases;
  return ESP_OK;
}

void prepare_link_fixture(motolink::Imu& imu) {
  // A completed transfer with a different chip ID and a failed transaction
  // both reach the real Bosch init path, with distinct logged results.
  auto failed = [](motolink::Imu& sensor, unsigned attempt) {
    motolink::ImuSpi::BeginReport report;
    assert(owner.begin(sensor, 10 * attempt, SPI3_HOST, 5, &report) == ESP_FAIL);
    assert(!std::strcmp(report.stage, "sensor_initialize") && report.cleanup == ESP_OK);
    assert(!bus_open && !attached && removals == attempt && releases == attempt);
    assert(uploaded == 0 && sensor.mode() == motolink::Imu::Mode::off);
    const auto before = transactions;
    assert(!sensor.read(30).valid && !sensor.self_test());
    assert(!sensor.begin(31) && transactions == before);  // Binding cleared.
  };
  motolink::Imu incompatible;
  reset_chip(0x42);
  failed(incompatible, 1);

  reset_chip();
  // Upload succeeds and the configured power and ranges latch, but the
  // sensor reports a stop when motion is enabled.
  stop_on_enable = true;
  motolink::ImuSpi::BeginReport report;
  assert(owner.begin(imu, 20, SPI3_HOST, 5, &report) == ESP_FAIL);
  assert(uploaded == config.size() && motion_enable_attempted);
  assert(!std::strcmp(report.stage, "sensor_initialize") && report.cleanup == ESP_OK);
  assert(!bus_open && !attached && removals == 2 && releases == 2);
  assert(registers[BMI2_PWR_CTRL_ADDR] == 0 && !imu.read(21).valid);
  stop_on_enable = false;
  reset_chip();
  fail_once = transactions + 2;  // Chip ID read after the SPI dummy read.
  failed(imu, 3);
  assert(transactions == fail_once);
  // Explicit owner call on the host only, without resetting the model.
  assert(owner.begin(imu, 100, SPI3_HOST, 5) == ESP_OK);
  assert(uploaded == config.size() && imu.self_test() && !imu.read(101).valid);
}
void close_link_fixture() {
  assert(owner.end() == ESP_OK && !bus_open && !attached);
  assert(removals == 4 && releases == 4);
}
void set_link_stopped(bool stopped) {
  registers[BMI2_INTERNAL_STATUS_ADDR] = stopped ? BMI2_SNS_STOP : BMI2_INIT_OK;
}
void set_link_miso_high(bool high) { miso_high = high; }
void set_link_sample(bool ready, bool fail, int16_t acceleration, int16_t gyro) {
  fail_read = fail;
  registers[BMI2_STATUS_ADDR] = ready ? BMI2_DRDY_ACC | BMI2_DRDY_GYR : 0;
  word(BMI2_ACC_X_LSB_ADDR, acceleration);
  word(BMI2_GYR_X_LSB_ADDR, gyro);
  word(BMI2_TEMPERATURE_0_ADDR, 512);
}
#else
int main() {
  using motolink::Imu;
  using Outcome = Imu::ReadState;
  Imu imu;
  assert(!imu.begin(0) && !imu.read(1).valid && transactions == 0);

  motolink::imu_set_spi_handle(&spi);
  reset_chip(0xff);
  assert(!imu.begin(0) && uploaded == 0 && !imu.self_test());

  reset_chip();
  reject_config = true;
  assert(!imu.begin(0) && uploaded == config.size() && !imu.read(1).valid);

  reset_chip();
  reject_config = false;
  // SPI reported success, but the sensor did not retain the requested accel range.
  ignore_write_reg = BMI2_ACC_CONF_ADDR + 1;
  assert(!imu.begin(0) && imu.mode() == Imu::Mode::off && !imu.read(1).valid);
  assert(registers[BMI2_PWR_CTRL_ADDR] == 0);

  reset_chip();
  ignore_write_reg = BMI2_PWR_CTRL_ADDR;
  assert(!imu.begin(0) && !imu.read(1).valid);

  reset_chip();
  ignore_write_reg = -1;
  fail_readback_reg = BMI2_INTERNAL_STATUS_ADDR;
  assert(!imu.begin(0) && !imu.read(1).valid);
  assert(registers[BMI2_PWR_CTRL_ADDR] == 0);

  reset_chip();
  fail_readback_reg = BMI2_PWR_CTRL_ADDR;
  assert(!imu.begin(0) && !imu.read(1).valid);
  assert(registers[BMI2_PWR_CTRL_ADDR] == 0);

  reset_chip();
  assert(imu.begin(0) && imu.mode() == Imu::Mode::active && imu.self_test());
  assert(uploaded == config.size());
  assert(config[0] || config[1]); // Passed real vendor bytes, not a synthetic empty blob.
  assert((registers[0x40] & 0xf) == BMI2_ACC_ODR_100HZ);
  assert((registers[0x41] & 0x3) == BMI2_ACC_RANGE_4G);
  assert((registers[0x42] & 0xf) == BMI2_GYR_ODR_100HZ);
  assert((registers[0x43] & 0x7) == BMI2_GYR_RANGE_2000);

  assert(!imu.read(12).valid && imu.last_read_state() == Outcome::not_ready);
  registers[BMI2_STATUS_ADDR] = BMI2_DRDY_ACC | BMI2_DRDY_GYR;
  word(0x0c, -111); word(0x0e, 222); word(0x10, -333);
  word(0x12, 444); word(0x14, -555); word(0x16, 666);
  word(BMI2_TEMPERATURE_0_ADDR, 512);
  const auto s = imu.read(23);
  assert(s.valid && s.timestamp_ms == 23 && s.ax == -111 && s.ay == 222 && s.az == -333);
  assert(imu.last_read_state() == Outcome::valid);
  assert(s.gx == 444 && s.gy == -555 && s.gz == 666 && s.temperature == 512);
  using motolink::ImuPayloadStatus;
  motolink::ImuPayload frame{};
  assert(motolink::make_imu_payload(s, frame) == ImuPayloadStatus::gyro_out_of_range);
  word(0x12, 16); word(0x14, -32); word(0x16, 0);
  const auto wrapped = imu.read(UINT32_MAX - 49);
  assert(motolink::imu_sample_is_fresh(wrapped, UINT32_MAX - 49));
  assert(motolink::imu_sample_is_fresh(wrapped, 149));
  assert(!motolink::imu_sample_is_fresh(wrapped, 150));
  assert(motolink::make_imu_payload(wrapped, frame) == ImuPayloadStatus::ok);
  assert(frame.timestamp_ms == UINT32_MAX - 49);
  assert(frame.ax == -14 && frame.ay == 27 && frame.az == -41);
  assert(frame.gx == 977 && frame.gy == -1953 && frame.gz == 0 && frame.temperature == 2400);
  registers[BMI2_STATUS_ADDR] = BMI2_DRDY_ACC;  // A partial measurement is not a full sample.
  const auto not_ready = imu.read(22);
  assert(imu.last_read_state() == Outcome::not_ready);
  assert(!motolink::imu_sample_is_fresh(not_ready, 22));
  assert(motolink::make_imu_payload(not_ready, frame) == ImuPayloadStatus::invalid_sample);
  assert(frame.timestamp_ms == UINT32_MAX - 49);
  registers[BMI2_STATUS_ADDR] = BMI2_DRDY_ACC | BMI2_DRDY_GYR;
  word(BMI2_TEMPERATURE_0_ADDR, INT16_MIN);
  assert(!imu.read(24).valid && imu.last_read_state() == Outcome::temperature_invalid);
  fail_temperature = true;
  assert(!imu.read(25).valid && imu.last_read_state() == Outcome::read_failed);
  fail_temperature = false;
  fail_read = true;
  assert(!imu.read(26).valid && imu.last_read_state() == Outcome::read_failed);
  fail_read = false;
  miso_high = true;
  assert(!imu.read(27).valid && imu.last_read_state() == Outcome::read_failed);
  miso_high = false;
  for (uint8_t reg = BMI2_ACC_X_LSB_ADDR; reg <= BMI2_GYR_X_LSB_ADDR + 4; reg += 2)
    word(reg, -1);
  word(BMI2_TEMPERATURE_0_ADDR, -1);
  const auto recovered = imu.read(28);
  assert(recovered.valid && recovered.timestamp_ms == 28 &&
         recovered.ax == -1 && recovered.gz == -1 && recovered.temperature == -1);
  word(0x12, 16); word(0x14, -32); word(0x16, 0);
  // The chip ID and ready flags can still be correct with the wrong scale.
  const auto acc = registers[BMI2_ACC_CONF_ADDR + 1];
  const auto gyr = registers[BMI2_GYR_CONF_ADDR + 1];
  word(BMI2_ACC_X_LSB_ADDR, 8192);
  registers[BMI2_ACC_CONF_ADDR + 1] = BMI2_ACC_RANGE_2G;
  const auto wrong_acc = imu.read(30);
  const auto converted = motolink::make_imu_payload(wrong_acc, frame);
  assert(!wrong_acc.valid && imu.last_read_state() == Outcome::read_failed);
  assert(converted == ImuPayloadStatus::invalid_sample);
  registers[BMI2_ACC_CONF_ADDR + 1] = acc;
  registers[BMI2_GYR_CONF_ADDR + 1] = BMI2_GYR_RANGE_1000;
  assert(!imu.read(40).valid && imu.last_read_state() == Outcome::read_failed);
  registers[BMI2_GYR_CONF_ADDR + 1] = gyr;
  // Both data-ready bits can be set even when only one ODR has changed.
  const auto check_rate = [&](uint8_t reg, uint8_t mask, uint8_t rate, uint32_t now) {
    const auto original = registers[reg];
    registers[reg] = (original & ~mask) | rate;
    const auto mismatched = imu.read(now);
    assert(!mismatched.valid && imu.last_read_state() == Outcome::read_failed);
    assert(motolink::make_imu_payload(mismatched, frame) == ImuPayloadStatus::invalid_sample);
    registers[reg] = original;
  };
  check_rate(BMI2_ACC_CONF_ADDR, BMI2_ACC_ODR_MASK, BMI2_ACC_ODR_50HZ, 41);
  check_rate(BMI2_GYR_CONF_ADDR, BMI2_GYR_ODR_MASK, BMI2_GYR_ODR_50HZ, 42);
  fail_readback_reg = BMI2_ACC_CONF_ADDR;
  assert(!imu.read(50).valid && imu.last_read_state() == Outcome::read_failed);
  word(BMI2_ACC_X_LSB_ADDR, -4096);
  const auto restored = imu.read(60);
  assert(motolink::make_imu_payload(restored, frame) == ImuPayloadStatus::ok);
  assert(frame.timestamp_ms == 60 && frame.ax == -500 && frame.gx == 977);
  imu.end();
  assert(imu.mode() == Imu::Mode::off && !imu.read(61).valid && imu.last_read_state() == Outcome::inactive);
  std::puts("PASS: real Bosch API over fake SPI, config upload, signed data, invalid samples and shutdown");
}
#endif
