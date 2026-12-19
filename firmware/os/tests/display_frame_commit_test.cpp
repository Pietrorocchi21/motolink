#include "motolink/display_frame_commit.hpp"
#include <algorithm>
#include <array>
#include <cassert>

using namespace motolink;

int main() {
  constexpr uint16_t width = 8, height = 49;
  constexpr std::size_t stride = width * 2u, size = stride * height, full = 4;
  using Frame = std::array<uint8_t, size>;
  using Result = DisplayCommitResult;
  Frame shown{}, baseline{}, cue{}, fade{}, paused{};
  cue.fill(1);
  fade = cue;
  fade[4 * stride] = 2;
  fade[21 * stride] = 3;
  fade[47 * stride] = 4;
  paused.fill(5);
  DisplayFrameCommit commit(baseline.data(), baseline.size(), width, height);

  unsigned writes = 0;
  auto apply = [&](DisplayRows rows, const uint8_t* src, std::size_t bytes) {
    assert(rows.count <= 16 && rows.first + rows.count <= height);
    assert(bytes == rows.count * stride);
    assert(!commit.confirmed());
    ++writes;
    std::copy(src, src + bytes, shown.begin() + rows.first * stride);
    return true;
  };
  auto present = [&](const Frame& frame) {
    writes = 0;
    return commit.present(frame.data(), frame.size(), apply);
  };

  assert(!commit.confirmed());
  assert(present(cue) == Result::committed && shown == cue && baseline == cue && writes == full);
  assert(present(cue) == Result::unchanged && writes == 0 && commit.confirmed());
  assert(commit.present(fade.data(), fade.size() - 1, apply) == Result::invalid &&
         writes == 0 && shown == cue && commit.confirmed());

  // A failure is allowed to have written some bytes, not just none.
  auto partial_fail = [&](DisplayRows rows, const uint8_t* src, std::size_t bytes) {
    if (writes == 0) return apply(rows, src, bytes);
    assert(writes == 1 && rows.first == 21 && bytes == stride);
    ++writes;
    shown[rows.first * stride] = src[0];
    return false;
  };
  assert(commit.present(fade.data(), fade.size(), partial_fail) == Result::interrupted);
  assert(writes == 2 && !commit.confirmed() && baseline == cue && shown != cue && shown != fade);
  // Latest requested frame is the same as the old baseline. A zero-byte
  // update would now be wrong because the sink contains part of the fade.
  assert(present(cue) == Result::committed && writes == full && shown == cue && commit.confirmed());
  assert(present(fade) == Result::committed && writes == 3 && shown == fade && baseline == fade);

  unsigned observed = 0;
  auto reset = [&](DisplayRows rows, const uint8_t* src, std::size_t bytes) {
    assert(++observed == 1);
    assert(commit.present(cue.data(), cue.size(), apply) == Result::busy);
    apply(rows, src, bytes);
    shown.fill(0);
    commit.invalidate();
    return true; // Return code alone cannot override the reset.
  };
  assert(commit.present(cue.data(), cue.size(), reset) == Result::interrupted);
  assert(observed == 1 && !commit.confirmed() && baseline == fade);
  assert(present(paused) == Result::committed && writes == full && shown == paused && baseline == paused);
  commit.invalidate(); // Also recover a reset between two identical submissions.
  shown.fill(0);
  assert(present(paused) == Result::committed && writes == full && shown == paused);
  assert(present(paused) == Result::unchanged && writes == 0 && commit.confirmed());
}
