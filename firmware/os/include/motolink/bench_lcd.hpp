#pragma once
#include "motolink/esp_lcd_band_bridge.hpp"

// Optional strong definition in the future board component. Supply exclusive,
// initialized handles once at startup. The default weak hook supplies nothing.
// Side-effect-free declaration before any panel initialization. Negative if absent.
extern "C" int motolink_bench_panel_spi_host();
extern "C" bool motolink_bench_panel(esp_lcd_panel_handle_t*, esp_lcd_panel_io_handle_t*);
// Task context only. Report a reset without claiming DMA has stopped.
extern "C" void motolink_bench_panel_reset();

namespace motolink {
class BenchLcd {
  using Bridge = EspLcdBandBridge;
  enum class Slot { empty, queued, sending, failed };
  Bridge bridge_;
  NavigationBandLease::Band band_{};
  uint32_t queued_generation_ = 0;  // Main task only.
  std::atomic<Slot> slot_{Slot::empty};
  std::atomic<bool> reset_{false};

 public:
  explicit BenchLcd(uint16_t (&pixels)[Bridge::words], uint32_t budget = 0)
      : bridge_(pixels, budget) {}

  // Main task only. A queued band has not yet reached the driver.
  struct Diagnostic { const char* state; uint32_t polls; uint64_t last_late; };
  Diagnostic diagnostic() const {
    const auto slot = slot_.load();
    const auto s = bridge_.status();
    const char* state = "unavailable";
    using State = Bridge::State;
    if (slot == Slot::queued) state = "queued";
    else if (slot == Slot::sending) state = "sending";
    else if (slot == Slot::failed) state = "rejected";
    else switch (s.state) {
      case State::idle: state = "idle"; break;
      case State::in_flight: state = "in_flight"; break;
      case State::prolonged: state = "prolonged"; break;
      case State::completed: state = "completed"; break;
      case State::late: state = "late"; break;
      case State::rejected: state = "rejected"; break;
      case State::unavailable: break;
    }
    return {state, s.unanswered_polls, s.last_late_ticket};
  }
  bool attach(esp_lcd_panel_handle_t panel, esp_lcd_panel_io_handle_t io) {
    return bridge_.attach(panel, io);
  }

  // IO worker alone may block in the SPI driver. Claim the band before reading it.
  void service() {
    auto expected = Slot::queued;
    if (slot_.compare_exchange_strong(expected, Slot::sending))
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
    auto slot = slot_.load();
    if (slot == Slot::queued) {
      // Only a band never claimed by the worker can be withdrawn. Losing
      // the race means waiting for driver return AND hardware completion.
      if (generation == queued_generation_ ||
          !slot_.compare_exchange_strong(slot, Slot::empty))
        return Bridge::Result::pending;
      bridge_.withdrawUnsubmitted(band_.ticket);
    } else if (slot == Slot::sending) {
      return Bridge::Result::pending;
    }
    if (slot == Slot::failed) bridge_.reject();
    return bridge_.dispatch(generation, frame, &map, [&](const NavigationBandLease::Band& band) {
      decorate(band);
      queued_generation_ = generation;
      band_ = band;
      slot_.store(Slot::queued);
      return true;
    });
  }
  bool confirmed() const { return !reset_.load() && bridge_.confirmed(); }
};
}  // namespace motolink
