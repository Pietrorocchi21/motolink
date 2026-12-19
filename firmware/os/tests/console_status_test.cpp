#include "motolink/console_status.hpp"
#include <cassert>
#include <string>
#include <utility>

using namespace motolink;

int main() {
  const std::uint8_t mac[] = {0, 0x0A, 0x0F, 0x80, 0xAB, 0xFF};
  const auto status_line = [&](Status status, std::uint32_t heap, bool modules, BleState ble) {
    auto* out = std::tmpfile();
    assert(out != nullptr);
    write_console_status(out, status, heap, modules, modules, modules, ble, modules, modules, mac);
    std::rewind(out);
    char line[256];
    assert(std::fgets(line, sizeof(line), out) != nullptr);
    assert(std::fgetc(out) == EOF && !std::ferror(out));
    std::fclose(out);
    return std::string(line);
  };
  assert(status_line({State::booting, 0, 0}, 123, false, BleState::starting) ==
      "{\"state\":0,\"fault\":0,\"uptime_ms\":0,\"heap_free\":123,\"gnss_enabled\":false,\"fix\":false,"
      "\"imu\":\"off\",\"ble\":\"starting\",\"storage\":\"off\",\"can\":\"off\",\"mac\":\"000A0F80ABFF\"}\n");
  assert(status_line({State::fault, 102, UINT32_MAX}, UINT32_MAX, false, BleState::failed) ==
      "{\"state\":2,\"fault\":102,\"uptime_ms\":4294967295,\"heap_free\":4294967295,\"gnss_enabled\":false,"
      "\"fix\":false,\"imu\":\"off\",\"ble\":\"failed\",\"storage\":\"off\",\"can\":\"off\",\"mac\":\"000A0F80ABFF\"}\n");
  for (const auto& pair : {std::pair<BleState, const char*>{BleState::off, "off"},
                           {BleState::advertising, "advertising"},
                           {BleState::connected, "connected"}, {BleState::pairing, "pairing"}}) {
    assert(status_line({State::ready, 0, 1}, 0, true, pair.first) ==
        "{\"state\":1,\"fault\":0,\"uptime_ms\":1,\"heap_free\":0,\"gnss_enabled\":true,\"fix\":true,"
        "\"imu\":\"active\",\"ble\":\"" + std::string(pair.second) +
        "\",\"storage\":\"mounted\",\"can\":\"running\",\"mac\":\"000A0F80ABFF\"}\n");
  }
}
