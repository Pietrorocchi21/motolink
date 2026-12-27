#include "motolink/navigation_band_commit.hpp"
#include <algorithm>
#include <vector>
#include "motolink/gnss_demo_route.hpp"
#include "driver/uart.h"
#include "motolink/gnss_uart.hpp"
#include "motolink/nmea.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>

static int param_calls, install_calls, pin_calls, delete_calls;
static int param_error, install_error, pin_error, delete_error;
static bool installed;
static bool monitored;
static bool overflow_during_read;
static std::deque<uart_event_type_t> events;

int xQueueReceive(void* queue, void* event, int ticks) {
  assert(queue == &events && monitored && ticks == 0);
  if (events.empty()) return 0;
  static_cast<uart_event_t*>(event)->type = events.front();
  events.pop_front();
  return 1;
}

bool uart_is_driver_installed(int port) {
  assert(port == UART_NUM_1);
  return installed;
}
esp_err_t uart_param_config(int port, const uart_config_t* c) {
  assert(port == UART_NUM_1 && c->baud_rate == 9600 && c->data_bits == UART_DATA_8_BITS);
  ++param_calls;
  return param_error;
}
esp_err_t uart_driver_install(int port, int rx, int tx, int queue, void* out, int flags) {
  assert(port == UART_NUM_1 && !installed && rx == 2048 && tx == 0 && flags == 0);
  assert((queue == 0 && !out) || (queue == 8 && out));
  ++install_calls;
  if (!install_error) {
    installed = true;
    monitored = out != nullptr;
    if (out) *static_cast<void**>(out) = &events;
  }
  return install_error;
}
esp_err_t uart_set_pin(int port, int tx, int rx, int rts, int cts) {
  assert(port == UART_NUM_1 && installed && rx == 4 && tx == -1 && rts == -1 && cts == -1);
  ++pin_calls;
  return pin_error;
}
esp_err_t uart_driver_delete(int port) {
  assert(port == UART_NUM_1 && installed);
  ++delete_calls;
  if (!delete_error) {
    installed = monitored = false;
    events.clear();
  }
  return delete_error;
}

static std::string serial_data;
static int serial_error, read_calls;
int uart_read_bytes(int port, void* bytes, unsigned capacity, int wait_ticks) {
  assert(port == UART_NUM_1 && installed && capacity == 128 && wait_ticks == 0);
  ++read_calls;
  if (overflow_during_read) {
    events.push_back(UART_FIFO_OVF);
    overflow_during_read = false;
  }
  if (serial_error) return serial_error;
  const auto count = serial_data.copy(static_cast<char*>(bytes), capacity);
  serial_data.erase(0, count);
  return static_cast<int>(count);
}

static std::string frame(std::string body) {
  unsigned sum = 0;
  for (unsigned char c : body) sum ^= c;
  char suffix[8];
  std::snprintf(suffix, sizeof suffix, "*%02X\r\n", sum);
  return "$" + body + suffix;
}

static void test_poll() {
  using motolink::NavigationFix;
  motolink::GnssUart uart;
  motolink::Nmea parser;
  assert(uart.poll(parser, 10) == 0 && read_calls == 0);
  assert(uart.begin(4, 9600) == ESP_OK);
  assert(uart.poll(parser, 12) == 0 && parser.fix_state(12) == NavigationFix::no_data);
  const auto good = frame("GNRMC,123519.20,A,4807.038,N,01131.000,E,1,0,230324");
  const auto no_fix = frame("GNRMC,,V,,,,,,,,,,N");
  serial_data = good.substr(0, good.size() - 3);
  assert(uart.poll(parser, 20) > 0 && parser.fix_state(20) == NavigationFix::no_data);
  assert(uart.poll(parser, 21) == 0);
  serial_data = good.substr(good.size() - 3) + no_fix + frame("GNRMC,123519.21,A,4807.038,N,01131.000,E,1,0,230324");
  assert(uart.poll(parser, 30) > 0 && parser.accepted() == 3 && parser.navigation(30).valid);
  serial_data = good.substr(0, 25);
  assert(uart.poll(parser, 40) == 25);
  serial_error = -1;
  assert(uart.poll(parser, 50) == -1 && parser.rejected() == 1 && parser.navigation(50).valid);
  serial_error = 0;
  serial_data = good.substr(25);
  assert(uart.poll(parser, 60) > 0 && parser.accepted() == 3);
  assert(parser.fix_state(3030) == NavigationFix::current);
  assert(parser.fix_state(3031) == NavigationFix::stale);
  serial_data = std::string(128, 'x') + frame("GNRMC,123523.20,A,4807.038,N,01131.000,E,1,0,230324");
  assert(uart.poll(parser, 4000) == 128 && parser.fix_state(4000) == NavigationFix::stale);
  assert(uart.poll(parser, 4010) > 0 && parser.navigation(4010).valid);
  assert(uart.end() == ESP_OK);
  const int reads = read_calls;
  assert(uart.poll(parser, 4020) == 0 && read_calls == reads);
}

static void test_partial_timeout() {
  using namespace motolink;
  GnssUart uart;
  Nmea parser;
  assert(uart.begin(4, 9600) == ESP_OK);
  const auto first = frame("GNRMC,123519.20,A,4807.038,N,01131.000,E,1,10,230324");
  const auto next = frame("GNRMC,123520.20,A,4907.038,N,01131.000,E,1,10,230324");
  serial_data = first;
  assert(uart.poll(parser, 100) > 0 && parser.navigation(100).valid);
  serial_data = next.substr(0, 25);
  assert(uart.poll(parser, 1000) == 25);
  assert(uart.poll(parser, 2501) == 0 && parser.rejected() == 1);
  serial_data = next.substr(25);
  assert(uart.poll(parser, 2502) > 0);
  assert(parser.accepted() == 1 && parser.rejected() == 1);
  assert(parser.navigation(2502).valid && parser.navigation(2502).updated_ms == 100);
  serial_data = next;
  assert(uart.poll(parser, 2503) > 0 && parser.accepted() == 2);
  assert(parser.navigation(2503).updated_ms == 2503);

  // The maximum allowed duration survives one ordinary timer wrap.
  Nmea wrapping;
  serial_data = next.substr(0, 25);
  assert(uart.poll(wrapping, UINT32_MAX - 400) == 25);
  serial_data = next.substr(25);
  assert(uart.poll(wrapping, 1099) > 0 && wrapping.accepted() == 1);
  assert(wrapping.rejected() == 0);
  assert(wrapping.navigation(1099).updated_ms == 1099); // Keep the accepted-record timestamp.
  assert(uart.poll(wrapping, 2599) == 0 && wrapping.fix_state(2599) == NavigationFix::current);
  assert(uart.poll(wrapping, 2600) == 0 && wrapping.fix_state(2600) == NavigationFix::stale);

  Nmea details_parser;
  GnssFixDetails details;
  const auto gga = frame("GPGGA,123520.20,4907.038,N,01131.000,E,1,08,0.9,100,M");
  serial_data = gga.substr(0, 25);
  assert(uart.poll(details_parser, 3000) == 25);
  serial_data = gga.substr(25) + next;
  assert(uart.poll(details_parser, 4400) > 0 && serial_data.empty());
  assert(details_parser.fix_details(6000, details));
  assert(uart.poll(details_parser, 6001) == 0 && !details_parser.fix_details(6001, details));
  assert(details_parser.fix_state(6001) == NavigationFix::current);
  assert(uart.end() == ESP_OK);
}

static void test_uptime_wrap() {
  using namespace motolink;
  GnssUart uart;
  Nmea parser;
  assert(uart.begin(4, 9600) == ESP_OK);
  const auto rmc = frame("GNRMC,123519.20,A,4807.038,N,01131.000,E,1,10,230324");
  const auto gga = frame("GPGGA,123519.20,4807.038,N,01131.000,E,1,08,0.9,100,M");
  constexpr uint32_t first = UINT32_MAX - 1000;
  serial_data = rmc + gga;
  assert(uart.poll(parser, first) > 0 && serial_data.empty());
  GnssFixDetails details;
  double course;
  assert(uart.poll(parser, 500) == 0 && parser.navigation(500).valid);
  assert(parser.fix_details(500, details) && parser.course_over_ground(500, course));
  serial_error = -1;
  assert(uart.poll(parser, 2000) == -1 && parser.fix_state(2000) == NavigationFix::stale);
  serial_error = 0;
  // Advance near the same uptime value in the next cycle, in place of
  // waiting ~49.7 days. A modulo-only age check would see 10 ms here.
  assert(uart.poll(parser, first + 10) == 0);
  assert(parser.fix_state(first + 10) == NavigationFix::stale);
  assert(!parser.navigation(first + 10).valid && !parser.fix_details(first + 10, details));
  assert(!parser.course_over_ground(first + 10, course));
  serial_data = rmc;  // A repeated receiver timestamp cannot clear expiry.
  assert(uart.poll(parser, first + 20) > 0 && parser.fix_state(first + 20) == NavigationFix::stale);
  serial_data = frame("GNRMC,123519.20,A,4807.038,N,01131.000,E,0,10,120524");
  assert(uart.poll(parser, first + 30) > 0 && parser.navigation(first + 30).valid);
  assert(parser.course_over_ground(first + 30, course));
  assert(!parser.fix_details(first + 30, details));  // Don't pair the old GGA.
  serial_data = gga;
  assert(uart.poll(parser, first + 31) > 0 && parser.fix_details(first + 31, details));
  assert(parser.accepted() == 3 && parser.rejected() == 0 && uart.end() == ESP_OK);
}

static void test_backlog_quarantine() {
  using namespace motolink;
  GnssUart uart{GnssUart::ResumePolicy::drain_after_gap};
  Nmea parser;
  assert(uart.begin(4, 9600) == ESP_OK);
  const auto rmc = [](const char* utc) {
    return frame(std::string("GNRMC,") + utc + ",A,4807.038,N,01131.000,E,1,10,230324");
  };
  const auto gga = [](const char* utc) {
    return frame(std::string("GPGGA,") + utc + ",4807.038,N,01131.000,E,1,08,0.9,100,M");
  };
  constexpr std::uint32_t first = UINT32_MAX - 1000;
  serial_data = rmc("123519") + gga("123519");
  assert(uart.poll(parser, first) > 0 && serial_data.empty());
  GnssReportedTime reported;
  assert(parser.reported_fix_time(first, reported));
  serial_data = rmc("123520").substr(0, 25);
  assert(uart.poll(parser, first + 3000u) == 25);  // Exact boundary across rollover.
  assert(parser.reported_fix_time(first + 3000u, reported));
  constexpr std::uint32_t resume = first + 6001u;
  serial_data = rmc("123520").substr(25) + rmc("123521") + gga("123521");
  assert(serial_data.size() > 128);
  assert(uart.poll(parser, resume) == 0 && !serial_data.empty());
  assert(parser.fix_state(resume) == NavigationFix::stale && parser.accepted() == 1);
  serial_error = -1;
  assert(uart.poll(parser, resume + 10) == -1);
  serial_error = 0;
  assert(uart.poll(parser, resume + 20) == 0 && serial_data.empty());
  // A short positive read did not end quarantine; discard one more late pair.
  serial_data = rmc("123522") + gga("123522");
  assert(uart.poll(parser, resume + 30) == 0 && serial_data.empty());
  assert(uart.poll(parser, resume + 40) == 0 && parser.accepted() == 1);
  assert(!parser.reported_fix_time(resume + 40, reported));
  serial_data = rmc("123523") + gga("123523");
  assert(uart.poll(parser, resume + 50) > 0 && parser.accepted() == 2);
  assert(parser.navigation(resume + 50).updated_ms == resume + 50);
  assert(parser.reported_fix_time(resume + 50, reported) && reported.time_of_day_ms == 45323000);
  assert(uart.end() == ESP_OK);
}

// Polling the driver is not evidence that the receive queue was observed:
// repeated errors can hide a backlog even when the main loop runs on time.
static void test_backlog_after_repeated_read_errors(bool had_success) {
  using namespace motolink;
  GnssUart uart{GnssUart::ResumePolicy::drain_after_gap};
  Nmea parser;
  assert(uart.begin(4, 9600) == ESP_OK);
  const auto old = frame("GNRMC,123519.20,A,4807.038,N,01131.000,E,1,10,230324");
  const auto fresh = frame("GNRMC,123525.20,A,4807.038,N,01131.000,E,1,10,230324");
  constexpr std::uint32_t start = UINT32_MAX - 1000;
  serial_error = had_success ? 0 : -1;
  assert(uart.poll(parser, start) == (had_success ? 0 : -1));
  serial_data = old;
  serial_error = -1;
  assert(uart.poll(parser, start + 900) == -1);
  assert(uart.poll(parser, start + 1800) == -1);
  assert(uart.poll(parser, start + 2700) == -1);
  assert(uart.poll(parser, start + 3001) == -1);
  serial_error = 0;
  assert(uart.poll(parser, start + 3100) == 0 && serial_data.empty());
  assert(parser.accepted() == 0 && !parser.navigation(start + 3100).valid);
  assert(uart.poll(parser, start + 3110) == 0);
  serial_data = fresh;
  assert(uart.poll(parser, start + 3120) > 0 && parser.accepted() == 1);
  assert(parser.navigation(start + 3120).updated_ms == start + 3120);
  assert(uart.end() == ESP_OK);
}

static void test_driver_discontinuity() {
  using namespace motolink;
  GnssUart uart{GnssUart::ResumePolicy::monitor_discontinuities};
  Nmea parser;
  assert(uart.begin(4, 9600) == ESP_OK && monitored);
  const auto rmc = [](const char* utc) {
    return frame(std::string("GPRMC,") + utc + ",A,4807.038,N,01131.000,E,1,10,230324");
  };
  const auto gga = [](const char* utc) {
    return frame(std::string("GPGGA,") + utc + ",4807.038,N,01131.000,E,1,08,0.9,100,M");
  };
  GnssFixDetails details;
  events = {UART_DATA, UART_BUFFER_FULL};
  serial_data = rmc("123519") + gga("123519");
  assert(uart.poll(parser, 100) > 0 && parser.fix_details(100, details));

  // An actual loss during read must invalidate the exposed fix and discard
  // even a coherent pair returned by that very read.
  serial_data = rmc("123520") + gga("123520");
  overflow_during_read = true;
  assert(uart.poll(parser, 200) == 0 && serial_data.empty());
  assert(parser.accepted() == 1 && parser.fix_state(200) == NavigationFix::stale);
  serial_data = rmc("123521") + gga("123521");
  assert(uart.poll(parser, 210) == 0 && parser.accepted() == 1);
  assert(uart.poll(parser, 220) == 0);
  serial_data = rmc("123522");
  assert(uart.poll(parser, 230) > 0 && !parser.navigation(230).valid);
  serial_data = gga("123522");
  assert(uart.poll(parser, 240) > 0 && parser.fix_details(240, details));

  // A full batch can conceal an event; zero in this poll isn't a boundary.
  events.assign(8, UART_DATA);
  assert(uart.poll(parser, 250) == 0 && !parser.navigation(250).valid);
  serial_data = rmc("123523") + gga("123523");
  assert(uart.poll(parser, 260) == 0 && parser.accepted() == 2 && serial_data.empty());
  assert(uart.poll(parser, 270) == 0);
  serial_data = rmc("123524") + gga("123524");
  assert(uart.poll(parser, 280) > 0 && parser.fix_details(280, details));

  // A line break can precede a receiver restart without FIFO overflow.
  events = {UART_BREAK};
  assert(uart.poll(parser, 290) == 0);
  assert(parser.fix_state(290) == NavigationFix::stale && !parser.fix_details(290, details));
  serial_data = rmc("123525") + gga("123525");
  assert(uart.poll(parser, 300) == 0 && !parser.navigation(300).valid);
  assert(uart.poll(parser, 310) == 0);
  serial_data = rmc("123526");
  assert(uart.poll(parser, 320) > 0 && !parser.navigation(320).valid);
  serial_data = gga("123526");
  assert(uart.poll(parser, 330) > 0 && parser.fix_details(330, details));
  assert(uart.end() == ESP_OK && !monitored && events.empty());
}

static void test_demo_route(bool preview) {
  using namespace motolink;
  GnssUart uart(GnssUart::ResumePolicy::monitor_discontinuities);
  Nmea parser;
  GnssDemoRoute demo;
  assert(uart.begin(4, 9600) == ESP_OK);
  constexpr unsigned size = 240;
  uint16_t scratch[size * NavigationBandRaster::max_rows];
  NavigationBandCommit display(size, scratch, sizeof scratch / sizeof *scratch);
  std::vector<uint16_t> pixels(size * size);
  auto draw = [&](NavigationFrame view) {
    unsigned next = 0;
    auto result = display.present(view, &demo.geometry(), [&](unsigned row, unsigned rows,
        const uint16_t* data, std::size_t count) {
      assert(row == next && count == size * rows && row + rows <= size);
      std::copy(data, data + count, pixels.begin() + row * size);
      next += rows;
      return true;
    });
    assert(result == DisplayCommitResult::committed && next == size);
    if (view.cue.turn == TurnCue::none) {
      for (auto color : {0xBAFE, 0xF79F, 0x29A7, 0xCEBF, 0x7C39})
        assert(!std::count(pixels.begin(), pixels.end(), color));
    }
  };
  auto capture = [&]() {
    for (uint16_t pixel : pixels) {
      assert(std::putchar(pixel & 255) != EOF);
      assert(std::putchar(pixel >> 8) != EOF);
    }
  };
  auto sample = [&](uint32_t now, const char* body, TurnCue turn, unsigned meters) {
    if (body) serial_data = frame(body);
    assert(uart.poll(parser, now) >= 0);
    auto view = demo.update(parser, now);
    assert(view.cue.turn == turn && view.cue.meters == meters);
    assert(view.arc_visible == (turn != TurnCue::none));
    draw(view);
    if (preview && ((now >= 100 && now <= 300) || now == 500)) capture();
    if (now == 200 || now == 750) {
      const auto arrow = pixels;
      assert(view.arc_permyriad && std::count(arrow.begin(), arrow.end(), 0xF79F));
      demo.toggle_layout();
      // Follow the fade on a copy so the next UART fix keeps its original time.
      auto transition = demo;
      auto start = transition.update(parser, now);
      draw(start);
      assert(pixels == arrow && !start.minimap_opacity);
      auto middle = transition.update(parser, now + 130);
      assert(middle.minimap_opacity == 7500);
      draw(middle);
      const auto half = pixels;
      assert(half != arrow);
      auto reverse = transition;
      reverse.toggle_layout();
      draw(reverse.update(parser, now + 130));
      assert(pixels == half);
      draw(reverse.update(parser, now + 390));
      assert(pixels == arrow);
      auto map = transition.update(parser, now + 260);
      assert(map.cue.turn == turn && map.cue.meters == meters &&
             map.arc_permyriad == view.arc_permyriad && map.minimap_opacity == 10000);
      draw(map);
      assert(pixels != half);
      if (preview && now == 200) capture();
      assert(std::count(pixels.begin(), pixels.end(), 0xCEBF));
      for (unsigned i = 0; i < pixels.size(); ++i) {
        if (pixels[i] == arrow[i]) continue;
        assert(arrow[i] == 0x0822 && i / size >= 184 * size / 256 &&
               i / size <= 220 * size / 256);
      }
      // Export one continuous switch. The reverse toggle is tested separately.
      if (preview && now == 200) return;
      demo.toggle_layout();
      draw(demo.update(parser, now + 2));
      assert(pixels == arrow);
      demo.toggle_layout();
      draw(demo.update(parser, now + 3));
    }
    if (now == 300) demo.toggle_layout();
  };
  sample(0, nullptr, TurnCue::none, 0);
  sample(100, "GNRMC,120000,A,0000.006,N,00000.000,E,1,0,230324", TurnCue::right, 101);
  sample(150, "GNRMC,120000.50,A,0000.018,N,00000.000,E,1,0,230324", TurnCue::right, 78);
  sample(200, "GNRMC,120001,A,0000.030,N,00000.000,E,1,0,230324", TurnCue::right, 56);
  if (!preview) {
    const auto old = demo.geometry();
    assert(old.route == 1 && old.vertices);
    // A fix already buffered by the board but not yet seen by the adapter.
    serial_data = frame("GNRMC,120001.05,A,0000.030,N,00000.000,E,1,0,230324");
    assert(uart.poll(parser, 209) > 0);
    demo.switch_itinerary(210);
    assert(!demo.geometry().vertices);
    sample(210, nullptr, TurnCue::none, 0);
    sample(210, "GNRMC,120001.10,A,0000.030,N,00000.000,E,1,0,230324", TurnCue::none, 0);
    sample(220, nullptr, TurnCue::none, 0);
    sample(230, "GNRMC,,V,,,,,,,,,,N", TurnCue::none, 0);
    sample(240, "GNRMC,120001.20,A,0000.030,N,00000.000,E,1,0,230324", TurnCue::left, 112);
    const auto fresh = demo.update(parser, 241);
    MapSlice slice{};
    assert(fresh.route == 2 && fresh.minimap_opacity && !fresh.arc_permyriad);
    assert(!make_map_slice(fresh, old, slice));
    assert(make_map_slice(fresh, demo.geometry(), slice));
    assert(std::count(pixels.begin(), pixels.end(), 0xCEBF));
    demo.switch_itinerary(250);
    sample(250, nullptr, TurnCue::none, 0);
    sample(260, "GNRMC,120001.30,A,0000.030,N,00000.000,E,1,0,230324", TurnCue::right, 56);
    assert(demo.geometry().route == 3);
  }
  sample(300, "GNRMC,,V,,,,,,,,,,N", TurnCue::none, 0);
  sample(400, "GNRMC,120002,A,0000.060,N,00000.000,E,1,0,230324", TurnCue::none, 0);
  sample(500, "GNRMC,120003,A,0000.060,N,00000.030,E,1,90,230324", TurnCue::left, 56);
  sample(600, "GNRMC,120004,A,4807.038,N,01131.000,E,1,90,230324", TurnCue::none, 0);
  sample(700, "GNRMC,120005,A,0000.060,N,00000.045,E,1,90,230324", TurnCue::left, 28);
  sample(750, "GNRMC,120005.50,A,0000.060,N,00000.050,E,1,90,230324", TurnCue::left, 19);
  sample(800, "GNRMC,120006,A,0000.090,N,00000.060,E,1,0,230324", TurnCue::none, 0);
  sample(900, "GNRMC,120007,A,0000.006,N,00000.000,E,1,0,230324", TurnCue::right, 101);
  sample(1000, nullptr, TurnCue::right, 101);
  sample(3901, nullptr, TurnCue::none, 0);
  assert(uart.end() == ESP_OK);
}

int main(int argc, char** argv) {
  if (argc == 2 && std::strcmp(argv[1], "--rgb565") == 0) {
    test_demo_route(true);
    return std::fflush(stdout) == 0 ? 0 : 1;
  }
  if (argc != 1) return 2;
  motolink::GnssUart uart;
  installed = true;
  assert(uart.begin(4, 9600) == ESP_ERR_INVALID_STATE && param_calls == 0);
  assert(uart.end() == ESP_OK && delete_calls == 0);
  installed = false;
  param_error = 3;
  assert(uart.begin(4, 9600) == 3 && install_calls == 0);
  param_error = 0;
  install_error = 4;
  assert(uart.begin(4, 9600) == 4 && pin_calls == 0 && delete_calls == 0);
  install_error = 0;
  pin_error = 5;
  assert(uart.begin(4, 9600) == 5 && delete_calls == 1 && !installed);
  delete_error = 6;
  assert(uart.begin(4, 9600) == 5 && delete_calls == 2 && installed);
  assert(uart.begin(4, 9600) == ESP_ERR_INVALID_STATE && install_calls == 3);
  assert(uart.end() == 6 && delete_calls == 3 && installed);
  delete_error = 0;
  assert(uart.end() == ESP_OK && delete_calls == 4 && !installed);
  pin_error = 0;
  assert(uart.begin(4, 9600) == ESP_OK && uart.begin(4, 9600) == ESP_OK);
  assert(uart.begin(5, 9600) == ESP_ERR_INVALID_STATE && install_calls == 4);
  assert(uart.end() == ESP_OK && uart.end() == ESP_OK && delete_calls == 5);
  test_poll();
  test_uptime_wrap();
  test_partial_timeout();
  test_backlog_quarantine();
  test_driver_discontinuity();
  test_backlog_after_repeated_read_errors(true);
  test_backlog_after_repeated_read_errors(false);
  test_demo_route(false);
}
