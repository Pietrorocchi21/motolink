#pragma once

#include <cstdint>
#include <limits>

#include "motolink/obd_fault_report.hpp"

namespace motolink {

enum class ObdFaultSnapshotState { unavailable, waiting, expired, received };

// One serialized adapter consumer. The caller must pass monotonic milliseconds,
// invalidate at disconnect/source change, and supply independently attributed
// response metadata. Tags do not authenticate ECU identity or certify framing.
class ObdFaultSession {
 public:
  using Ticket = uint64_t;
  ObdFaultSession() = default;
  ObdFaultSession(const ObdFaultSession&) = delete;
  ObdFaultSession& operator=(const ObdFaultSession&) = delete;

  Ticket begin(uint32_t source, uint64_t now_ms, uint64_t window_ms) {
    invalidate();
    if (window_ms == 0 || serial_ == std::numeric_limits<Ticket>::max()) return 0;
    source_ = source;
    start_ = now_ms;
    window_ = window_ms;
    active_ = ++serial_;
    return active_;
  }

  void invalidate() {
    active_ = 0;
    received_ = false;
    report_ = {ObdFaultState::invalid, 0, {}};
  }

  bool complete(Ticket ticket, uint32_t source, uint64_t now_ms, ObdFaultInput input,
                const ObdFaultCode* codes, std::size_t count) {
    if (active_ == 0 || ticket != active_ || source != source_ ||
        received_ || !fresh(now_ms)) return false;
    report_ = obd_fault_report(input, codes, count);
    received_at_ = now_ms;
    received_ = true;
    return true;
  }

  ObdFaultSnapshotState snapshot(uint64_t now_ms, ObdFaultReport& output) const {
    output = {ObdFaultState::invalid, 0, {}};
    if (active_ == 0) return ObdFaultSnapshotState::unavailable;
    if (!fresh(now_ms) || (received_ && now_ms < received_at_))
      return ObdFaultSnapshotState::expired;
    if (!received_) return ObdFaultSnapshotState::waiting;
    output = report_;
    return ObdFaultSnapshotState::received;
  }

  // For a presentation consumer bound to a specific request, do not expose
  // a newer session's report under an older vehicle or request context.
  ObdFaultSnapshotState snapshot_for(Ticket ticket, uint32_t source,
                                    uint64_t now_ms, ObdFaultReport& output) const {
    if (ticket == 0 || ticket != active_ || source != source_) {
      output = {ObdFaultState::invalid, 0, {}};
      return ObdFaultSnapshotState::unavailable;
    }
    return snapshot(now_ms, output);
  }

 private:
  bool fresh(uint64_t now_ms) const {
    return now_ms >= start_ && now_ms - start_ < window_;
  }
  Ticket serial_ = 0;
  Ticket active_ = 0;
  uint32_t source_ = 0;
  uint64_t start_ = 0;
  uint64_t window_ = 0;
  uint64_t received_at_ = 0;
  bool received_ = false;
  ObdFaultReport report_{ObdFaultState::invalid, 0, {}};
};

}  // namespace motolink
