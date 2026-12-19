#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace motolink {

// PC prototype. Raw RGB565 rows, contiguous, no panel/window protocol.
enum class DisplayRefresh { invalid, unchanged, partial, full };
struct DisplayRows { uint16_t first, count; };
struct DisplayRowPlan {
  static constexpr uint16_t side_limit = 256;
  static constexpr uint16_t rows_per_transfer = 16;
  static constexpr std::size_t transfer_limit = side_limit / rows_per_transfer;
  DisplayRefresh mode = DisplayRefresh::invalid;
  DisplayRows transfers[transfer_limit]{};
  std::size_t count = 0;
};

inline DisplayRowPlan display_full_rows(uint16_t height) {
  DisplayRowPlan plan{};
  if (!height || height > DisplayRowPlan::side_limit) return plan;
  plan.mode = DisplayRefresh::full;
  for (uint16_t y = 0; y < height;) {
    const auto left = height - y;
    const auto n = static_cast<uint16_t>(left < DisplayRowPlan::rows_per_transfer
        ? left : DisplayRowPlan::rows_per_transfer);
    plan.transfers[plan.count++] = {y, n};
    y += n;
  }
  return plan;
}

// `previous` must be the last confirmed complete image on the panel.
// Pass nullptr if unknown; never base a diff on a partially applied frame.
inline DisplayRowPlan plan_display_rows(const uint8_t* previous, std::size_t previous_bytes,
    const uint8_t* next, std::size_t next_bytes, uint16_t width, uint16_t height) {
  if (!width || !height || width > DisplayRowPlan::side_limit ||
      height > DisplayRowPlan::side_limit || !next) return {};
  const std::size_t row_bytes = 2u * width;
  const std::size_t frame_bytes = row_bytes * height;
  if (next_bytes != frame_bytes || (previous && previous_bytes != frame_bytes)) return {};
  if (!previous) return display_full_rows(height);
  DisplayRowPlan plan{};
  uint16_t changed = 0;
  for (uint16_t y = 0; y < height; ++y) {
    if (std::memcmp(previous + y * row_bytes, next + y * row_bytes, row_bytes) == 0) continue;
    ++changed;
    if (plan.count) {
      auto& last = plan.transfers[plan.count - 1];
      if (last.first + last.count == y && last.count < DisplayRowPlan::rows_per_transfer) {
        ++last.count;
        continue;
      }
    }
    if (plan.count == DisplayRowPlan::transfer_limit) return display_full_rows(height);
    plan.transfers[plan.count++] = {y, 1};
  }
  if (changed == height) return display_full_rows(height);
  plan.mode = changed ? DisplayRefresh::partial : DisplayRefresh::unchanged;
  return plan;
}
}  // namespace motolink
