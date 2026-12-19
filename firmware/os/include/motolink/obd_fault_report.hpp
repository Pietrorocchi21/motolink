#pragma once

#include <array>
#include <cstddef>

namespace motolink {

// Boundary after adapter-specific parsing. 'complete' certifies one ECU's
// entire report, not a received frame, ACK, partial list, or guessed empty list.
enum class ObdFaultInput { complete, no_response, rejected, unsupported, invalid };
enum class ObdFaultState { no_codes, codes, no_response, rejected, unsupported, invalid, too_many };

struct ObdFaultCode {
  const char* data;
  std::size_t size;
};

struct ObdFaultReport {
  static constexpr std::size_t capacity = 32;  // Prototype limit, not a protocol limit.
  using Code = std::array<char, 6>;
  ObdFaultState state;
  std::size_t count;
  std::array<Code, capacity> codes;
};

// Accept canonical five-character legacy OBD codes only. No classification
// by component, severity, active/stored status, or OEM-specific interpretation.
inline ObdFaultReport obd_fault_report(ObdFaultInput input, const ObdFaultCode* entries,
                                       std::size_t count) {
  const ObdFaultReport invalid{ObdFaultState::invalid, 0, {}};
  if (input != ObdFaultInput::complete) {
    if (count != 0) return invalid;
    switch (input) {
      case ObdFaultInput::no_response: return {ObdFaultState::no_response, 0, {}};
      case ObdFaultInput::rejected: return {ObdFaultState::rejected, 0, {}};
      case ObdFaultInput::unsupported: return {ObdFaultState::unsupported, 0, {}};
      default: return invalid;
    }
  }
  if (count == 0) return {ObdFaultState::no_codes, 0, {}};
  if (!entries) return invalid;
  if (count > ObdFaultReport::capacity) return {ObdFaultState::too_many, 0, {}};

  ObdFaultReport result{ObdFaultState::codes, count, {}};
  for (std::size_t i = 0; i < count; ++i) {
    const auto* code = entries[i].data;
    if (!code || entries[i].size != 5) return invalid;
    if ((code[0] != 'P' && code[0] != 'C' && code[0] != 'B' && code[0] != 'U') ||
        code[1] < '0' || code[1] > '3') return invalid;
    for (std::size_t j = 2; j < 5; ++j) {
      const auto c = code[j];
      if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) return invalid;
    }
    // A transport placeholder must be handled by its parser, never exposed as a DTC.
    if (code[0] == 'P' && code[1] == '0' && code[2] == '0' &&
        code[3] == '0' && code[4] == '0') return invalid;
    for (std::size_t j = 0; j < 5; ++j) result.codes[i][j] = code[j];
  }
  return result;
}

}  // namespace motolink
