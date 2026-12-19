#pragma once

#include "motolink/navigation_band_raster.hpp"

namespace motolink {

// Optional pull interface for a transport borrowing one caller-owned band.
// Serialize calls on the rendering task. Forward completions there from the
// driver. Keep this object and its exclusive scratch alive until release.
// A generation identifies immutable pixels. Resubmit the latest frame on
// each poll; no frame or geometry pointers survive acquire().
class NavigationBandLease {
 public:
  struct Band {
    uint64_t ticket;
    unsigned row, rows;
    const uint16_t* pixels;
    std::size_t words;
  };

  NavigationBandLease(unsigned size, uint16_t* scratch, std::size_t words)
      : size_(size), scratch_(scratch), words_(words) {}
  NavigationBandLease(const NavigationBandLease&) = delete;
  NavigationBandLease& operator=(const NavigationBandLease&) = delete;

  bool pending() const { return pending_; }
  bool confirmed() const { return confirmed_; }

  // A zero ticket means no transfer. Generation advances modulo 2^32
  // with fewer than 2^31 increments between observations.
  Band acquire(uint32_t generation, const NavigationFrame& frame, const MapObservation* map) {
    if (started_ && generation - generation_ >= 0x80000000u) return {};
    if (!started_ || generation != generation_) {
      started_ = true;
      generation_ = generation;
      invalidate();
    }
    if (pending_ || confirmed_ || size_ < 128 || size_ > 256 ||
        words_ < size_ * NavigationBandRaster::max_rows) return {};
    const auto remaining = size_ - row_;
    const auto rows = remaining < NavigationBandRaster::max_rows ?
                      remaining : NavigationBandRaster::max_rows;
    if (!NavigationBandRaster{}.render(frame, size_, row_, rows, scratch_, words_, map))
      return {};
    pending_ = true;
    next_ = row_ + rows;
    if (++ticket_ == 0) ++ticket_;
    return {ticket_, row_, rows, scratch_, size_ * rows};
  }

  // A superseded transfer can still land. Require a full redraw after it.
  // Invalidation never revokes the transport's ownership.
  void invalidate() {
    row_ = next_ = 0;
    confirmed_ = false;
  }

  // Call only once the transport has stopped reading, including on failure
  // or rejected submission. Return value acknowledges the ticket only.
  bool complete(uint64_t ticket, bool delivered) {
    if (!pending_ || ticket != ticket_) return false;
    pending_ = false;
    row_ = delivered ? next_ : 0;
    confirmed_ = row_ == size_;
    return true;
  }

 private:
  const unsigned size_;
  uint16_t* const scratch_;
  const std::size_t words_;
  uint64_t ticket_ = 0;
  uint32_t generation_ = 0;
  unsigned row_ = 0, next_ = 0;
  bool started_ = false, pending_ = false, confirmed_ = false;
};

}  // namespace motolink
