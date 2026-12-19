#pragma once

#include "motolink/display_row_updates.hpp"
#include "motolink/display_commit_result.hpp"

namespace motolink {

// Single-owner, synchronous prototype, not a panel driver. The caller
// provides dedicated baseline storage, separate from the immutable next
// frame and from the panel sink. No buffers are allocated or retained here
// other than the caller-owned recorded baseline.
class DisplayFrameCommit {
 public:
  DisplayFrameCommit(uint8_t* baseline, std::size_t capacity, uint16_t width, uint16_t height)
      : baseline_(baseline), capacity_(capacity), width_(width), height_(height) {}
  DisplayFrameCommit(const DisplayFrameCommit&) = delete;
  DisplayFrameCommit& operator=(const DisplayFrameCommit&) = delete;

  bool confirmed() const { return confirmed_; }

  // Also usable by a synchronous sink that encounters a panel reset.
  // Never call from an ISR, another thread or an asynchronous callback.
  void invalidate() {
    confirmed_ = false;
    invalidated_ = true;
  }

  // Sink returns true only after a complete block is confirmed. Being
  // queued or DMA started is not completion. On false no later block runs.
  template <typename Sink>
  DisplayCommitResult present(const uint8_t* next, std::size_t bytes, Sink&& write) {
    if (active_) return DisplayCommitResult::busy;
    if (!baseline_ || !next || next == baseline_ || !width_ || !height_ ||
        width_ > DisplayRowPlan::side_limit || height_ > DisplayRowPlan::side_limit)
      return DisplayCommitResult::invalid;
    const std::size_t stride = 2u * width_;
    const std::size_t size = stride * height_;
    if (bytes != size || capacity_ < size) return DisplayCommitResult::invalid;
    const auto plan = plan_display_rows(confirmed_ ? baseline_ : nullptr, size,
                                       next, size, width_, height_);
    if (plan.mode == DisplayRefresh::invalid) return DisplayCommitResult::invalid;
    if (plan.mode == DisplayRefresh::unchanged) return DisplayCommitResult::unchanged;

    active_ = true;
    struct End { bool& active; ~End() { active = false; } } end{active_};
    confirmed_ = invalidated_ = false;
    for (std::size_t i = 0; i < plan.count; ++i) {
      auto rows = plan.transfers[i];
      if (!write(rows, next + rows.first * stride, rows.count * stride) || invalidated_)
        return DisplayCommitResult::interrupted;
    }
    std::memcpy(baseline_, next, size);
    confirmed_ = true;
    return DisplayCommitResult::committed;
  }

 private:
  uint8_t* const baseline_;
  const std::size_t capacity_;
  const uint16_t width_, height_;
  bool confirmed_ = false, active_ = false, invalidated_ = false;
};

}  // namespace motolink
