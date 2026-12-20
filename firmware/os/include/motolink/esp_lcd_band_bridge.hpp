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

  enum class State { idle, in_flight, prolonged, completed, late, rejected, unavailable };
  struct Snapshot {
    State state;
    uint32_t unanswered_polls;
    uint64_t last_late_ticket;
  };

  // Display task only. Reading never consumes a callback or changes ownership.
  Snapshot status() const {
    State state = State::idle;
    if (!panel_) state = State::unavailable;
    else if (rejected_) state = State::rejected;
    else if (lease_.pending()) {
      if (finished_.load()) state = prolonged() ? State::late : State::completed;
      else state = prolonged() ? State::prolonged : State::in_flight;
    }
    return {state, unanswered_, last_late_};
  }

  explicit EspLcdBandBridge(uint16_t (&pixels)[words], uint32_t poll_budget = 0)
      : pixels_(pixels), lease_(width, pixels, words), budget_(poll_budget) {}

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
    return dispatch(generation, frame, map, [this](const NavigationBandLease::Band& band) {
      return send(band);
    });
  }

  // A deferred owner must wait for send() to return before polling again,
  // even if the completion interrupt ran inside the driver call.
  bool send(const NavigationBandLease::Band& band) const {
    return esp_lcd_panel_draw_bitmap(panel_, 0, band.row, width, band.row + band.rows,
                                     band.pixels) == ESP_OK;
  }
  void reject() { rejected_ = true; }
  void invalidate() { lease_.invalidate(); }

  template<class Submit>
  Result dispatch(uint32_t generation, const NavigationFrame& frame,
                  const MapObservation* map, Submit submit) {
    if (!panel_) return Result::unavailable;
    if (rejected_) return Result::rejected;
    if (lease_.pending()) {
      lease_.acquire(generation, frame, map);
      if (!finished_.exchange(false)) {
        if (unanswered_ != UINT32_MAX) ++unanswered_;
        return Result::pending;
      }
      if (prolonged()) last_late_ = ticket_;
      unanswered_ = 0;
      lease_.complete(ticket_, true);
    }
    const auto band = lease_.acquire(generation, frame, map);
    if (!band.ticket) return Result::idle;
    ticket_ = band.ticket;
    if (!submit(band)) {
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
  friend class BenchLcd;
  // Exclusive deferred owner only, after atomically withdrawing unsent work.
  void withdrawUnsubmitted(uint64_t ticket) { lease_.complete(ticket, false); }
  static_assert(ATOMIC_BOOL_LOCK_FREE == 2, "ISR flag must be lock-free");
  static bool done(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void* ctx) {
    static_cast<EspLcdBandBridge*>(ctx)->finished_.store(true);
    return false;
  }

  uint16_t* const pixels_;
  NavigationBandLease lease_;
  esp_lcd_panel_handle_t panel_ = nullptr;
  std::atomic<bool> finished_{false};
  bool prolonged() const { return budget_ && unanswered_ >= budget_; }
  const uint32_t budget_;
  uint32_t unanswered_ = 0;
  uint64_t ticket_ = 0, last_late_ = 0;
  bool rejected_ = false;
};

}  // namespace motolink
