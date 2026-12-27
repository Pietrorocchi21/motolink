#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#include "motolink/gnss_uart.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "driver/uart.h"
#include "motolink/nmea.hpp"

namespace motolink {
#if CONFIG_MOTOLINK_N16R8_BLE_BENCH && CONFIG_MOTOLINK_GNSS_DEMO_ROUTE
static BenchGnssRx rx_stats;
const BenchGnssRx& bench_gnss_rx() { return rx_stats; }
#endif
namespace {
constexpr auto port = UART_NUM_1;
// Local transport policy: longer than the current accepted-fix freshness
// window is unobservable. Receipt times for buffered bytes are not known.
constexpr std::uint32_t max_poll_gap_ms = 3000;
constexpr int event_depth = 8;

bool rx_discontinuous(QueueHandle_t queue) {
  if (!queue) return false;
  bool loss = false;
  uart_event_t event{};
  for (int i = 0; i < event_depth; ++i) {
    if (xQueueReceive(queue, &event, 0) != pdTRUE) return loss;
    // Ring-buffer pressure alone is not evidence that bytes were lost.
    // A line break also splits the stream even when the FIFO did not overflow.
    loss |= event.type == UART_FIFO_OVF || event.type == UART_BREAK;
  }
  // With a full batch, the driver might have dropped an event. Do not rely
  // on the batch proving continuity, even if it had only data events.
  return true;
}
}

esp_err_t GnssUart::begin(int rx, std::uint32_t baud) {
  if (owned_) {
    return active_ && rx_ == rx && baud_ == baud ? ESP_OK : ESP_ERR_INVALID_STATE;
  }
  if (uart_is_driver_installed(port)) return ESP_ERR_INVALID_STATE;

  uart_config_t config{};
  config.baud_rate = baud;
  config.data_bits = UART_DATA_8_BITS;
  config.parity = UART_PARITY_DISABLE;
  config.stop_bits = UART_STOP_BITS_1;
  config.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  config.source_clk = UART_SCLK_DEFAULT;

  auto error = uart_param_config(port, &config);
  if (error != ESP_OK) return error;
  const bool monitor = resume_policy_ == ResumePolicy::monitor_discontinuities;
  QueueHandle_t queue = nullptr;
  error = uart_driver_install(port, 2048, 0, monitor ? event_depth : 0,
                              monitor ? &queue : nullptr, 0);
  if (error != ESP_OK) return error;
  owned_ = true;
  event_queue_ = queue;
  if (monitor && !event_queue_) {
    end();
    return ESP_ERR_INVALID_STATE;
  }
  error = uart_set_pin(port, UART_PIN_NO_CHANGE, rx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
  if (error != ESP_OK) {
    // Preserve ownership on cleanup failure so end() can retry.
    end();
    return error;
  }
  rx_ = rx;
  baud_ = baud;
  started_polling_ = false;
  discard_backlog_ = false;
  active_ = true;
  return ESP_OK;
}

int GnssUart::poll(Nmea& parser, std::uint32_t now_ms) {
  // Age the cached fix even when UART has no bytes or reports an error.
  parser.expire_measurements(now_ms);
  if (!active_) return 0;
  if (resume_policy_ != ResumePolicy::preserve && started_polling_ &&
      now_ms - last_observed_rx_ms_ > max_poll_gap_ms) {
    parser.discard_partial();
    discard_backlog_ = true;
  }
  // If the driver fails from the first poll, bound the gap from that
  // attempt. Subsequent failed reads cannot re-anchor the receive clock.
  if (!started_polling_) {
    started_polling_ = true;
    last_observed_rx_ms_ = now_ms;
  }
  auto check_events = [&] {
    if (!rx_discontinuous(static_cast<QueueHandle_t>(event_queue_))) return false;
    parser.transport_discontinuity();
    discard_backlog_ = true;
    return true;
  };
  const bool loss_before = check_events();
  std::uint8_t bytes[128];
  const int count = uart_read_bytes(port, bytes, sizeof(bytes), 0);
  const bool loss_after = check_events();
  if (count < 0 || count > static_cast<int>(sizeof(bytes))) {
#if CONFIG_MOTOLINK_N16R8_BLE_BENCH && CONFIG_MOTOLINK_GNSS_DEMO_ROUTE
    ++rx_stats.errors;
#endif
    // Drop an incomplete frame after a transport error, not the last full fix.
    parser.discard_partial();
    return -1;
  }
  last_observed_rx_ms_ = now_ms;
#if CONFIG_MOTOLINK_N16R8_BLE_BENCH && CONFIG_MOTOLINK_GNSS_DEMO_ROUTE
  rx_stats.bytes += count;
  if (discard_backlog_) rx_stats.discarded += count;
#endif
  // Stay quarantined across read errors. Only a zero-byte poll ends the
  // drain; a short positive read does not prove that the queue is empty.
  if (discard_backlog_) {
    // A zero return in the same poll as a loss signal is not a clean
    // boundary. Wait for a later zero-byte poll with no observed loss.
    if (count == 0 && !loss_before && !loss_after) discard_backlog_ = false;
    return 0;
  }
  for (int i = 0; i < count; ++i) parser.feed(static_cast<char>(bytes[i]), now_ms);
  return count;
}

esp_err_t GnssUart::end() {
  if (!owned_) return ESP_OK;
  active_ = false;
  if (uart_is_driver_installed(port)) {
    const auto error = uart_driver_delete(port);
    if (error != ESP_OK) return error;
  }
  event_queue_ = nullptr;
  owned_ = false;
  return ESP_OK;
}

}  // namespace motolink
