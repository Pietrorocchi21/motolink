#pragma once
#include "motolink/esp_lcd_band_bridge.hpp"

// Optional strong definition in the future board component. Supply exclusive,
// initialized handles once at startup. The default weak hook supplies nothing.
extern "C" bool motolink_bench_panel(esp_lcd_panel_handle_t*, esp_lcd_panel_io_handle_t*);
// Task context only. Report a reset without claiming DMA has stopped.
extern "C" void motolink_bench_panel_reset();

namespace motolink {
class BenchLcd {
  using Bridge = EspLcdBandBridge;
  enum class Slot { empty, queued, failed };
  Bridge bridge_;
  NavigationBandLease::Band band_{};
  std::atomic<Slot> slot_{Slot::empty};
  std::atomic<bool> reset_{false};

 public:
  explicit BenchLcd(uint16_t (&pixels)[Bridge::words]) : bridge_(pixels) {}
  bool attach(esp_lcd_panel_handle_t panel, esp_lcd_panel_io_handle_t io) {
    return bridge_.attach(panel, io);
  }

  // IO worker alone may block in the SPI driver. Leave queued until it returns.
  void service() {
    if (slot_.load() == Slot::queued)
      slot_.store(bridge_.send(band_) ? Slot::empty : Slot::failed);
  }
  void reset() { reset_.store(true); }

  // Main task alone owns the renderer and retires tickets.
  bool consumeReset() {
    if (!reset_.exchange(false)) return false;
    bridge_.invalidate();
    return true;
  }

  template<class Decorate>
  Bridge::Result poll(uint32_t generation, const NavigationFrame& frame,
                      const MapObservation& map, Decorate decorate) {
    const auto slot = slot_.load();
    if (slot == Slot::queued) return Bridge::Result::pending;
    if (slot == Slot::failed) bridge_.reject();
    return bridge_.dispatch(generation, frame, &map, [&](const NavigationBandLease::Band& band) {
      decorate(band);
      band_ = band;
      slot_.store(Slot::queued);
      return true;
    });
  }
  bool confirmed() const { return !reset_.load() && bridge_.confirmed(); }
};
}  // namespace motolink
