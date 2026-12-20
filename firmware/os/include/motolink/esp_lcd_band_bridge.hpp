#pragma once

#include <atomic>
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_memory_utils.h"
#include "motolink/navigation_band_lease.hpp"

namespace motolink {

// Opt-in, exclusive SPI panel IO. See ESP_LCD_BRIDGE.md for lifetime,
// native pixel order and the one-callback-per-draw preconditions.
class EspLcdBandBridge {
 public:
  static constexpr unsigned width = 240;
  static constexpr unsigned words = width * NavigationBandRaster::max_rows;
  enum class Result { idle, pending, rejected, unavailable };

  explicit EspLcdBandBridge(uint16_t (&pixels)[words])
      : pixels_(pixels), lease_(width, pixels, words) {}

  bool attach(esp_lcd_panel_handle_t panel, esp_lcd_panel_io_handle_t io) {
    if (panel_ || !panel || !io || (reinterpret_cast<uintptr_t>(pixels_) & 3u) ||
        !esp_ptr_internal(this) || !esp_ptr_dma_capable(pixels_) ||
        !esp_ptr_dma_capable(pixels_ + words - 1)) return false;
    esp_lcd_panel_io_callbacks_t callbacks{};
    callbacks.on_color_trans_done = done;
    if (esp_lcd_panel_io_register_event_callbacks(io, &callbacks, this) != ESP_OK)
      return false;
    panel_ = panel;
    return true;
  }

  // Display task only. Observe supersession before retiring an old ticket.
  Result poll(uint32_t generation, const NavigationFrame& frame, const MapObservation* map) {
    if (!panel_) return Result::unavailable;
    if (rejected_) return Result::rejected;
    if (lease_.pending()) {
      lease_.acquire(generation, frame, map);
      if (!finished_.exchange(false)) return Result::pending;
      lease_.complete(ticket_, true);
    }
    const auto band = lease_.acquire(generation, frame, map);
    if (!band.ticket) return Result::idle;
    ticket_ = band.ticket;
    if (esp_lcd_panel_draw_bitmap(panel_, 0, band.row, width, band.row + band.rows,
                                  band.pixels) != ESP_OK) {
      rejected_ = true;  // Earlier chunks might still own the memory.
      return Result::rejected;
    }
    return Result::pending;
  }

  // Call only after external proof that no DMA or callback can remain.
  bool releaseRejectedAfterDrain() {
    if (!rejected_) return false;
    finished_.store(false);
    rejected_ = false;
    return lease_.complete(ticket_, false);
  }

  bool confirmed() const { return lease_.confirmed(); }

 private:
  static_assert(ATOMIC_BOOL_LOCK_FREE == 2, "ISR flag must be lock-free");
  static bool done(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void* ctx) {
    static_cast<EspLcdBandBridge*>(ctx)->finished_.store(true);
    return false;
  }

  uint16_t* const pixels_;
  NavigationBandLease lease_;
  esp_lcd_panel_handle_t panel_ = nullptr;
  std::atomic<bool> finished_{false};
  uint64_t ticket_ = 0;
  bool rejected_ = false;
};

}  // namespace motolink
