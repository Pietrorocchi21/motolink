#pragma once
#include <cstdint>

namespace motolink {

struct ImuSample {
  bool valid = false;
  // Native BMI270 counts, not the BLE payload units.
  int16_t ax = 0, ay = 0, az = 0;
  int16_t gx = 0, gy = 0, gz = 0;
  int16_t temperature = 0;
  uint32_t timestamp_ms = 0;
};

constexpr uint32_t imu_bench_poll_ms = 100;

// The UART diagnostic must not report a cached measurement as live after
// two missed polls. Unsigned subtraction also handles millisecond rollover.
inline bool imu_sample_is_fresh(const ImuSample& sample, uint32_t now_ms) {
  return sample.valid && now_ms - sample.timestamp_ms < 2 * imu_bench_poll_ms;
}

class Imu {
 public:
  enum class Mode { off, active };
  enum class ReadState { inactive, not_ready, read_failed, temperature_invalid, valid };
  ReadState last_read_state() const { return last_read_state_; }

  bool begin(uint32_t now_ms);
  void end();
  Mode mode() const { return mode_; }
  ImuSample read(uint32_t now_ms);
  // Non-invasive chip-ID health check; not the Bosch hardware self-test.
  bool self_test() const;

 private:
  Mode mode_ = Mode::off;
  ReadState last_read_state_ = ReadState::inactive;
  bool initialized_ = false;

};

// Called from board_init to provide the SPI device handle
void imu_set_spi_handle(void* handle);

}  // namespace motolink
