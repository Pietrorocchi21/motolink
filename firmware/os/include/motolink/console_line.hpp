#pragma once

#include <cstddef>
#include <cstdint>

namespace motolink {

// Decimal argument for the console LED command. Spaces and leading zeros
// are accepted; a missing number, a suffix, or a value outside 0-6 is not.
inline int parse_led_pattern(const char* arg) {
  while (*arg == ' ') ++arg;
  if (*arg == '+') ++arg;
  if (*arg < '0' || *arg > '9') return -1;
  int value = 0;
  do {
    // At entry value is at most 6, so there is no overflow.
    value = value * 10 + (*arg++ - '0');
    if (value > 6) return -1;
  } while (*arg >= '0' && *arg <= '9');
  while (*arg == ' ') ++arg;
  return *arg == '\0' ? value : -1;
}

// Bounded UART line framing. CR, LF and CRLF remain accepted.
class ConsoleLine {
 public:
  static constexpr std::size_t capacity = 95;
  static constexpr std::uint32_t idle_limit_ms = 5000;
  enum class Result { pending, ready, invalid };

  // Once timed out, stay in discard mode until a line delimiter; a suffix
  // is never treated as a fresh command. Idle console reads do not emit replies.
  void expire(std::uint32_t now_ms) {
    if (used_ && now_ms - last_byte_ms_ >= idle_limit_ms) discard_ = true;
  }

  Result feed(std::uint8_t byte, std::uint32_t now_ms) {
    expire(now_ms);
    if (byte == '\r' || byte == '\n') {
      const auto result = discard_ ? Result::invalid :
                        used_ ? Result::ready : Result::pending;
      if (result == Result::ready) line_[used_] = '\0';
#if CONFIG_MOTOLINK_N16R8_CANDIDATE
      received_ = 0;
#endif
      used_ = 0;
      discard_ = false;
      return result;
    }
    if (!discard_) {
#if CONFIG_MOTOLINK_N16R8_CANDIDATE
      // Terminal Backspace may send BS or DEL. Count edits against the
      // original wire limit and never recover a discarded or truncated line.
      if (++received_ > capacity) {
        discard_ = true;
        return Result::pending;
      }
      if (byte == 8 || byte == 127) {
        if (!used_) discard_ = true;
        else {
          --used_;
          last_byte_ms_ = now_ms;
        }
        return Result::pending;
      }
#endif
      if (byte < 32 || byte > 126 || used_ >= capacity) discard_ = true;
      else {
        line_[used_++] = static_cast<char>(byte);
        last_byte_ms_ = now_ms;
      }
    }
    return Result::pending;
  }

  // A read error may interrupt a command. Ignore bytes until the next
  // terminator rather than joining a partial line to later input.
  void read_failed() { discard_ = true; }

  // Read only after ready, before the next feed.
  const char* text() const { return line_; }

 private:
  char line_[capacity + 1]{};
#if CONFIG_MOTOLINK_N16R8_CANDIDATE
  std::uint8_t received_ = 0;
#endif
  std::size_t used_ = 0;
  bool discard_ = false;
  std::uint32_t last_byte_ms_ = 0;
};

}  // namespace motolink
