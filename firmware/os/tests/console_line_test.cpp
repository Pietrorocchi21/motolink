#include "motolink/console_line.hpp"
#include <cassert>
#include <string>
#include <vector>

using motolink::ConsoleLine;

int main() {
  ConsoleLine console;
  std::vector<std::string> seen;
  const auto chunk = [&](const std::string& data, uint32_t now = 0) {
    for (unsigned char byte : data) {
      switch (console.feed(byte, now)) {
        case ConsoleLine::Result::ready: seen.emplace_back(console.text()); break;
        case ConsoleLine::Result::invalid: seen.emplace_back("<invalid>"); break;
        case ConsoleLine::Result::pending: break;
      }
    }
  };

  chunk("\r\nPI");
  assert(seen.empty());
  chunk("NG\r");
  chunk("\nSTATUS\nGN");
  chunk("SS_STATS\rSD_TEST\n");
  assert((seen == std::vector<std::string>{"PING", "STATUS", "GNSS_STATS", "SD_TEST"}));
  seen.clear();
  chunk(std::string(ConsoleLine::capacity, 'A'));
  assert(seen.empty());
  chunk("\n");
  assert(seen.size() == 1 && seen[0].size() == ConsoleLine::capacity);
  seen.clear();
  chunk(std::string(ConsoleLine::capacity + 1, 'A'));
  chunk("PING");
  assert(seen.empty());
  chunk("\r\nPING\n");
  assert((seen == std::vector<std::string>{"<invalid>", "PING"}));
  seen.clear();
  chunk(std::string("SD\0", 3));
  chunk("_TEST\r\n");
  chunk(std::string(1, static_cast<char>(0xff)));
  chunk("PING\nSTATUS\n");
  assert((seen == std::vector<std::string>{"<invalid>", "<invalid>", "STATUS"}));
  seen.clear();
  chunk("LED 3");
  assert(seen.empty());
  chunk("  \r\nLED 2extra\nLED \rLED 0006\n");
  assert(seen.size() == 4);
  assert(motolink::parse_led_pattern(seen[0].c_str() + 4) == 3);
  assert(motolink::parse_led_pattern(seen[1].c_str() + 4) == -1);
  assert(motolink::parse_led_pattern(seen[2].c_str() + 4) == -1);
  assert(motolink::parse_led_pattern(seen[3].c_str() + 4) == 6);

  for (int i = 0; i <= 6; ++i) {
    auto number = std::to_string(i);
    assert(motolink::parse_led_pattern(number.c_str()) == i);
  }
  assert(motolink::parse_led_pattern(" +0005 ") == 5);
  for (const char* invalid : {"  ", "+", "-1", "7", "60", "0x1", "word", "0 1",
                              "4294967296", "999999999999999999999999"}) {
    assert(motolink::parse_led_pattern(invalid) == -1);
  }
  // The next byte could be a terminator after a lost byte, or a suffix.
  // Neither may dispatch, even if the buffered prefix is a valid command.
  seen.clear();
  chunk("LED 5");
  console.read_failed();
  console.read_failed();
  assert(seen.empty());
  chunk("\r\nPING\n");
  assert((seen == std::vector<std::string>{"<invalid>", "PING"}));
  seen.clear();
  chunk("ST");
  console.read_failed();
  chunk("ATUS\nSTATUS\n");
  assert((seen == std::vector<std::string>{"<invalid>", "STATUS"}));
  seen.clear();
  console.read_failed();
  chunk("LED 1\nPING\n");
  assert((seen == std::vector<std::string>{"<invalid>", "PING"}));

  seen.clear();
  chunk("SD", 100);
  chunk("_TEST", 5099);  // Inter-byte age, renewed by the new bytes.
  chunk("\n", 10098);
  assert((seen == std::vector<std::string>{"SD_TEST"}));
  seen.clear();
  chunk("LED 5", UINT32_MAX-4000);
  chunk("\r\nPING\n", 999);  // Exactly 5000 ms, after rollover.
  assert((seen == std::vector<std::string>{"<invalid>", "PING"}));
  seen.clear();
  chunk("ST", 2000);
  console.expire(7000);
  assert(seen.empty());
  // An expired command stays discarded through a complete timer cycle.
  chunk("ATUS\nSTATUS\n", 2001);
  assert((seen == std::vector<std::string>{"<invalid>", "STATUS"}));

  seen.clear();
  chunk("PINX\bG\r\n");
#if CONFIG_MOTOLINK_N16R8_CANDIDATE
  assert((seen == std::vector<std::string>{"PING"}));
  seen.clear();
  chunk("PINX", 10);
  chunk("\bG\n", 5010);
  chunk("PINX");
  console.read_failed();
  chunk("\177G\n");
  chunk("\bPING\n");
  for (int i = 0; i < 46; ++i) chunk("X\b");
  chunk("PING\nPING\n");
  assert((seen == std::vector<std::string>{"<invalid>", "<invalid>", "<invalid>", "<invalid>", "PING"}));
#else
  assert((seen == std::vector<std::string>{"<invalid>"}));
#endif
}
