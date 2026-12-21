#pragma once

#include <cstdint>
#include "esp_err.h"

namespace motolink {
class Nmea;

#if CONFIG_MOTOLINK_N16R8_BLE_BENCH && CONFIG_MOTOLINK_GNSS_DEMO_ROUTE
// One UART1 receiver and console on the board loop. Totals since boot.
struct BenchGnssRx {
  std::uint64_t bytes = 0, discarded = 0, errors = 0;
};
const BenchGnssRx& bench_gnss_rx();
#endif

// Owns only the UART1 driver installed by this object. Board task only.
class GnssUart {
 public:
  enum class ResumePolicy { preserve, drain_after_gap, monitor_discontinuities };
  explicit GnssUart(ResumePolicy policy = ResumePolicy::preserve) : resume_policy_(policy) {}
  GnssUart(const GnssUart&) = delete;
  GnssUart& operator=(const GnssUart&) = delete;

  esp_err_t begin(int rx, std::uint32_t baud);
  esp_err_t end();
  // Read one bounded, non-blocking chunk. Zero means no bytes forwarded,
  // including when discarding a backlog; negative means a read error.
  int poll(Nmea& parser, std::uint32_t now_ms);

 private:
  const ResumePolicy resume_policy_;
  std::uint32_t last_observed_rx_ms_ = 0;
  bool started_polling_ = false;
  bool discard_backlog_ = false;
  void* event_queue_ = nullptr;  // Borrowed from installed driver.
  bool owned_ = false;
  bool active_ = false;
  int rx_ = -1;
  std::uint32_t baud_ = 0;
};

}  // namespace motolink
