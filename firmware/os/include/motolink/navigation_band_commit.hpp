#pragma once

#include "motolink/display_commit_result.hpp"
#include "motolink/navigation_band_raster.hpp"

namespace motolink {

// Synchronous single-owner redraw using one caller-owned scratch band.
// No use from an ISR, another task or an async callback. The optional route
// arrays remain immutable and alive until present returns. 'Confirmed' means
// all transfers completed, not an atomic switch or a visual readback.
class NavigationBandCommit {
 public:
  NavigationBandCommit(unsigned size, uint16_t* scratch, std::size_t capacity)
      : size_(size), scratch_(scratch), capacity_(capacity) {}
  NavigationBandCommit(const NavigationBandCommit&) = delete;
  NavigationBandCommit& operator=(const NavigationBandCommit&) = delete;

  bool confirmed() const { return confirmed_; }

  // A synchronous sink can report a reset even while returning success.
  void invalidate() {
    confirmed_ = false;
    invalidated_ = true;
    next_row_ = 0;
  }

  // Each call starts at row 0 with the latest supplied frame; no stale retry
  // is retained across calls. On any failure stop, leaving display uncertain.
  // Sink takes native RGB565 words (no bus encoding) and must fully consume
  // the band before returning true. Do not retain the pointer.
  template <typename Sink>
  DisplayCommitResult present(NavigationFrame frame, const MapObservation* map, Sink&& write) {
    if (active_) return DisplayCommitResult::busy;
    next_row_ = 0;
    return transfer(frame, map, write, size_, false);
  }

  // Nonblocking, single owner. A generation identifies immutable pixels and
  // geometry. The sink either consumes a band immediately or returns false
  // without retaining anything. No outstanding DMA or borrowed data.
  template <typename Sink>
  DisplayCommitResult try_present(uint32_t generation, NavigationFrame frame,
                                  const MapObservation* map, unsigned budget, Sink&& write) {
    if (active_) return DisplayCommitResult::busy;
    if (!budget) return DisplayCommitResult::invalid;
    if (generation != generation_) {
      generation_ = generation;
      next_row_ = 0;
    }
    return transfer(frame, map, write, budget, true);
  }

 private:
  template <typename Sink>
  DisplayCommitResult transfer(NavigationFrame frame, const MapObservation* map,
                               Sink& write, unsigned budget, bool resume) {
    constexpr unsigned height = NavigationBandRaster::max_rows;
    if (!scratch_ || size_ < 128 || size_ > 256 || capacity_ < size_ * height)
      return DisplayCommitResult::invalid;

    const MapObservation snapshot = map ? *map : MapObservation{};
    active_ = true;
    struct End { bool& active; ~End() { active = false; } } end{active_};
    confirmed_ = invalidated_ = false;
    const NavigationBandRaster raster;
    for (unsigned row = next_row_; row < size_; row += height) {
      if (!budget--) return DisplayCommitResult::busy;
      const auto remaining = size_ - row;
      const auto count = remaining < height ? remaining : height;
      if (!raster.render(frame, size_, row, count, scratch_, capacity_, map ? &snapshot : nullptr))
        return DisplayCommitResult::interrupted;
      const bool accepted = write(row, count, static_cast<const uint16_t*>(scratch_), size_ * count);
      if (invalidated_ || (!resume && !accepted))
        return DisplayCommitResult::interrupted;
      if (!accepted) return DisplayCommitResult::busy;
      if (resume) next_row_ = row + count;
    }
    next_row_ = 0;
    confirmed_ = true;
    return DisplayCommitResult::committed;
  }

  unsigned next_row_ = 0;
  uint32_t generation_ = 0;
  const unsigned size_;
  uint16_t* const scratch_;
  const std::size_t capacity_;
  bool confirmed_ = false, active_ = false, invalidated_ = false;
};

}  // namespace motolink
