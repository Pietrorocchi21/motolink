"""Exercise the CLI and compile its output with the production NMEA adapter."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

from export_gnss_log_v1_test import log, record

root = Path(__file__).resolve().parents[1]
fixture = root / "tests/demo_track.gpx"
cli = [sys.executable, str(root / "tools/gpx_demo.py")]
with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    track = work / "test.gpx"
    original = fixture.read_text()

    def reject(xml, turn, expected):
        track.write_text(xml)
        result = subprocess.run(cli + [track, "--turn", turn], capture_output=True, text=True)
        assert result.returncode and expected in result.stderr and not result.stdout, result

    reject(original.replace("<trkpt ", '<trkpt xmlns="" ', 1), "3:left", "namespace")
    reject(original.replace("45.0005", "nan"), "3:left", "invalid")
    reject(original.replace("45.0005", "4_5.0005"), "3:left", "invalid")
    reject(original.replace("10.0005", "1.00005e1"), "3:left", "invalid")
    track.write_text(original.replace("45.0005", " +45.000500 "))
    assert subprocess.check_output(cli + [track, "--turn", "3:left"]) == subprocess.check_output(
        cli + [fixture, "--turn", "3:left"])
    reject(original, "6:left", "interior")
    reject(original, "3:auto", "POINT:left")
    reject(original.replace("</trkseg>", "</trkseg><trkseg/>"), "3:right", "continuous")
    reject(original.replace("45.0005", "45.0000"), "3:right", "repeated")
    reject(original.replace("45.0005", "45.1"), "3:right", "gap")
    reject(original.replace("45.0005", "49.0"), "3:right", "100 km")
    for size in (2, 513):
        reject("<gpx><trk><trkseg>" + "<trkpt/>" * size + "</trkseg></trk></gpx>",
               "3:right", "3 to 512")
    shutil.copytree(root / "include", work / "include")
    output = work / "include/motolink/demo_primary.inc"
    left = subprocess.check_output(cli + [fixture, "--turn", "3:left"])
    assert b"TurnCue::left" in left and b"TurnCue::right" not in left
    # Feed the production adapter from a finalized synthetic V1 recording.
    recording = work / "trip.bin"
    coords = [(450000000, 100000000), (450005000, 100000000),
              (450010000, 100000000), (450010000, 100005000),
              (450010000, 100010000)]
    samples = [record(i * 100, lat, lon, 0, 1) for i, (lat, lon) in enumerate(coords)]

    def export(rows):
        recording.write_bytes(log(rows, start=0, stop=400))
        return subprocess.check_output([sys.executable, root / "tools/export_gnss_gpx_v1.py",
                                        recording, "--gap-ms", "150"], text=True)

    interrupted = export(samples[:2] + [record(150, 2147483647, 2147483647, -1, 0)] + samples[2:])
    segments = ET.fromstring(interrupted).findall(".//{*}trkseg")
    positions = [[(point.get("lat"), point.get("lon")) for point in segment] for segment in segments]
    expected = [(f"{lat / 1e7:.7f}", f"{lon / 1e7:.7f}") for lat, lon in coords]
    assert positions == [expected[:2], expected[2:]]
    reject(interrupted, "3:right", "continuous")

    track.write_text(export(samples))
    route = subprocess.check_output(cli + [track, "--turn", "3:right"])
    assert route == subprocess.check_output(cli + [fixture, "--turn", "3:right"])
    output.write_bytes(route)
    source = work / "test.cpp"
    source.write_text(r"""
#include "motolink/gnss_demo_route.hpp"
#include <cassert>
#include <cstdio>
using namespace motolink;
int main() {
  Nmea receiver;
  GnssDemoRoute demo;
  const char body[] = "GNRMC,120000,A,4500.015,N,01000.000,E,1,0,230324";
  unsigned checksum = 0;
  for (char c : body) checksum ^= c;
  char line[100];
  std::snprintf(line, sizeof line, "$%s*%02X\r\n", body, checksum);
  for (const char* p = line; *p; ++p) receiver.feed(*p, 100);
  demo.toggle_layout();
  auto view = demo.update(receiver, 100);
  assert(view.cue.turn == TurnCue::right && view.cue.meters == 84);
  MapSlice slice{};
  assert(make_map_slice(view, demo.geometry(), slice) && slice.count == 2);
  assert(demo.geometry().count == 5 && demo.geometry().turn_vertex == 2);
}
""")
    subprocess.run(["c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                    "-I", work / "include", source, root / "src/nmea.cpp",
                    "-o", work / "test"], check=True)
    subprocess.run([work / "test"], check=True)
print("PASS: V1 to GPX to NMEA demo, explicit right at 84 m")

# A bend without a cue precedes three explicit turns about 45 m apart.
with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    track = work / "close.gpx"
    track.write_text("""<gpx><trk><trkseg>
      <trkpt lat="0" lon="0"/>
      <trkpt lat="0.0003" lon="0.0003"/>
      <trkpt lat="0.0006" lon="0.0003"/>
      <trkpt lat="0.0006" lon="0.0007"/>
      <trkpt lat="0.0010" lon="0.0007"/>
      <trkpt lat="0.0010" lon="0.0011"/>
      <trkpt lat="0.0004" lon="0.0011"/>
      <trkpt lat="0.0004" lon="0.0012"/>
      <trkpt lat="0.0010" lon="0.0012"/>
      <trkpt lat="0.0010" lon="0.0016"/>
    </trkseg></trk></gpx>""")
    shutil.copytree(root / "include", work / "include")
    route = subprocess.check_output(cli + [track, "--turn", "3:right", "--turn", "4:left",
                                           "--turn", "5:right", "--turn", "6:right",
                                           "--turn", "7:left", "--turn", "8:left",
                                           "--turn", "9:right"])
    (work / "include/motolink/demo_primary.inc").write_bytes(route)
    source = work / "close.cpp"
    source.write_text(r"""
#include "motolink/gnss_demo_route.hpp"
#include <cassert>
#include <cstdio>
#include "motolink/navigation_band_raster.hpp"
#include <string>
#include <vector>
using namespace motolink;
using Pixels = std::vector<uint16_t>;
Pixels raster(const NavigationFrame& frame, const MapObservation& geometry) {
  Pixels pixels(240 * 240);
  for (unsigned y = 0; y < 240; y += 16)
    assert(NavigationBandRaster{}.render(frame, 240, y, 16, pixels.data() + y * 240, 16 * 240, &geometry));
  return pixels;
}
void replay(bool interrupted, int loop = 0, bool detour = false) {
  Nmea rx;
  GnssDemoRoute demo;
  uint32_t now = 0;
  Pixels gps, checking, outside, arrival, final_leg;
  bool expect_final_leg = false;
  unsigned expected_remaining = 0;
  bool expect_arrival = false;
  bool expect_outside = false;
  std::string previous, latest;
  auto feed = [&](const char* position, const char* utc) {
    char body[100], line[120];
    std::snprintf(body, sizeof body, "GNRMC,%s,%s", utc, position);
    unsigned sum = 0;
    for (const char* p = body; *p; ++p) sum ^= *p;
    std::snprintf(line, sizeof line, "$%s*%02X\r\n", body, sum);
    for (const char* p = line; *p; ++p) rx.feed(*p, now);
    previous = latest;
    latest = line;
  };
  auto sample = [&](const char* position, TurnCue turn, unsigned meters, unsigned vertex) {
    now += 500;
    char utc[24];
    std::snprintf(utc, sizeof utc, "1200%02u.%u", unsigned(now / 1000), unsigned(now % 1000));
    feed(position, utc);
    const auto a = demo.update(rx, now);
    auto settled = demo;
    if (a.layout == NavigationLayout::arrow) settled.toggle_layout();
    settled.update(rx, now);  // Start the transition at the button event.
    demo.toggle_layout();
    const auto b = demo.update(rx, now);
    assert(a.layout != b.layout && a.arc_permyriad == b.arc_permyriad);
    assert(a.cue.turn == b.cue.turn && a.cue.meters == b.cue.meters);
    assert(a.maneuver == b.maneuver && a.status == b.status);
    assert(a.final_meters == expected_remaining && b.final_meters == expected_remaining);
    assert(a.cue.turn == turn && a.cue.meters == meters && a.maneuver == vertex);
    if (turn == TurnCue::none) {
      const bool lost = position[0] == 'V';
      const auto expected = lost ? NavigationFrameStatus::gps_missing :
          expect_final_leg ? NavigationFrameStatus::final_leg :
          expect_arrival ? NavigationFrameStatus::arrived :
          expect_outside ? NavigationFrameStatus::off_route : NavigationFrameStatus::matching;
      assert(a.status == expected);
      const auto pixels = raster(a, demo.geometry());
      assert(pixels == raster(b, demo.geometry()));
      auto& reference = lost ? gps : expect_final_leg ? final_leg : expect_arrival ? arrival : expect_outside ? outside : checking;
      auto stable = pixels;
      if (expect_final_leg) {
        auto blank = a;
        blank.final_meters = 0;
        stable = raster(blank, demo.geometry());
        assert(pixels != stable);
      }
      if (reference.empty()) reference = stable;
      assert(reference == stable);
      assert(!a.arc_visible && !b.arc_visible && !a.minimap_opacity && !b.minimap_opacity);
      MapSlice empty{};
      assert(!make_map_slice(a, demo.geometry(), empty));
      assert(!make_map_slice(b, demo.geometry(), empty));
      return;
    }
    assert(a.status == NavigationFrameStatus::guidance && a.arc_visible && b.arc_visible);
    assert(a.sampled_ms == now && demo.geometry().turn_vertex == vertex);
    MapSlice slice{};
    assert(a.minimap_opacity == b.minimap_opacity);
    assert(make_map_slice(settled.update(rx, now + 260), demo.geometry(), slice));
  };
  auto final_sample = [&](const char* position, unsigned meters) {
    expect_final_leg = true;
    expected_remaining = meters;
    sample(position, TurnCue::none, 0, 0);
    expect_final_leg = false;
    expected_remaining = 0;
  };
  if (loop) {
    // A jump from one terminal fix is insufficient.
    const char* seam = "A,0000.000,N,00000.000,E,1,0,230324";
    sample(seam, TurnCue::none, 0, 0);
    if (loop == 1) {
      sample("A,0000.012,N,00000.000,E,1,0,230324", TurnCue::right, 34, 1);
      sample("A,0000.030,N,00000.018,E,1,90,230324", TurnCue::right, 23, 2);
      sample("A,0000.012,N,00000.030,E,1,180,230324", TurnCue::right, 23, 3);
    }
    final_sample("A,0000.000,N,00000.012,E,1,270,230324", 23);
    const auto approach_loop = [&]() {
      final_sample("A,0000.000,N,00000.0042,E,12,270,230324", 8);
      final_sample("A,0000.000,N,00000.002,E,12,270,230324", 4);
    };
    if (interrupted) {
      sample(seam, TurnCue::none, 0, 0);
      approach_loop();
      sample("V,,,,,,,230324,,,N", TurnCue::none, 0, 0);
      sample(seam, TurnCue::none, 0, 0);
    }
    approach_loop();
    if (interrupted) {
      now += 4000;
      assert(demo.update(rx, now).status == NavigationFrameStatus::gps_missing);
    }
    expect_arrival = !interrupted && loop == 1;
    sample(seam, TurnCue::none, 0, 0);
    if (expect_arrival) assert(arrival != checking && arrival != gps);
    return;
  }
  // 47.23 m diagonal plus 33.4 m north, rounded up, not the 75 m chord.
  sample("A,0000.000,N,00000.000,E,1,0,230324", TurnCue::right, 81, 2);
  sample("A,0000.033,N,00000.018,E,1,0,230324", TurnCue::right, 6, 2);
  if (detour) {
    // Continue north past the right turn with uninterrupted valid RMC.
    sample("A,0000.042,N,00000.018,E,32,0,230324", TurnCue::none, 0, 0);
    // A delayed batch repeats the previous on-route fix and the same
    // distant fix. Both are valid, but there is no second distant epoch.
    for (char c : previous + latest) rx.feed(c, now + 317);
    assert(rx.navigation(now + 317).valid);
    const auto repeated = demo.update(rx, now + 317);
    assert(repeated.status == NavigationFrameStatus::matching);
    assert(raster(repeated, demo.geometry()) == checking);
    now += 400;
    feed("A,0000.042,N,00000.020,E,14,90,230324", "120001.250");
    assert(rx.navigation(now).valid);
    assert(demo.update(rx, now).status == NavigationFrameStatus::matching);
    expect_outside = true;
    sample("A,0000.042,N,00000.022,E,14,90,230324", TurnCue::none, 0, 0);
    sample("A,0000.042,N,00000.026,E,14,90,230324", TurnCue::none, 0, 0);
    assert(outside != checking);
    expect_outside = false;
    sample("A,0000.036,N,00000.026,E,21,180,230324", TurnCue::left, 30, 3);
    sample("A,0000.036,N,00000.030,E,14,90,230324", TurnCue::left, 23, 3);
    auto observe = [&](const char* utc, const char* position) {
      now += 100;
      feed(position, utc);
      assert(rx.navigation(now).valid);
      return demo.update(rx, now);
    };
    const auto accepted = now;
    assert(observe("115959", "A,0000.033,N,00000.018,E,1,0,230324").sampled_ms == accepted);
    assert(demo.geometry().turn_vertex == 3);
    observe("235959", "A,0000.036,N,00000.031,E,1,0,230324");
    auto midnight = observe("000000", "A,0000.036,N,00000.032,E,1,0,240324");
    assert(midnight.sampled_ms == now && demo.geometry().turn_vertex == 3);
    assert(observe("235959.5", "A,0000.033,N,00000.018,E,1,0,230324").sampled_ms == midnight.sampled_ms);
    now += 3100;
    assert(demo.update(rx, now).status == NavigationFrameStatus::gps_missing);
    auto resumed = observe("235959", "A,0000.036,N,00000.033,E,1,0,311299");
    assert(resumed.sampled_ms == now && demo.geometry().turn_vertex == 3);
    auto rollover = observe("000000", "A,0000.036,N,00000.034,E,1,0,010100");
    assert(rollover.sampled_ms == now && demo.geometry().turn_vertex == 3);
    // Receiver clock corrected backwards across a void within one display poll.
    for (char c : std::string("$GNRMC,,V,,,,,,,,,,N*4D\r\n")) rx.feed(c, now + 50);
    auto corrected = observe("235958", "A,0000.180,N,00000.024,E,1,0,311299");
    assert(corrected.status == NavigationFrameStatus::matching);
    assert(raster(corrected, demo.geometry()) == checking);
    auto recovered = observe("235959", "A,0000.036,N,00000.035,E,1,0,311299");
    assert(recovered.sampled_ms == now && demo.geometry().turn_vertex == 3);
    return;
  }
  if (interrupted) {
    sample("V,,,,,,,230324,,,N", TurnCue::none, 0, 0);
    // A valid fix well away from the track must not revive the missed right.
    sample("A,0000.180,N,00000.024,E,1,0,230324", TurnCue::none, 0, 0);
    // A void and recovery can both arrive between display updates.
    for (char c : std::string("$GNRMC,,V,,,,,,,,,,N*4D\r\n")) rx.feed(c, now + 250);
    sample("A,0000.180,N,00000.024,E,1,0,230324", TurnCue::none, 0, 0);
    // Repainting the first distant observation must not count as another fix.
    expect_outside = true;
    sample("A,0000.179,N,00000.024,E,1,0,230324", TurnCue::none, 0, 0);
    expect_outside = false;
    assert(outside != checking && outside != gps && checking != gps);
    // At the right-angle vertex the projection is ambiguous again.
    sample("A,0000.036,N,00000.018,E,1,0,230324", TurnCue::none, 0, 0);
  }
  sample("A,0000.036,N,00000.024,E,1,0,230324", TurnCue::left, 34, 3);
  sample("A,0000.036,N,00000.039,E,1,0,230324", TurnCue::left, 6, 3);
  sample("A,0000.042,N,00000.042,E,1,0,230324", TurnCue::right, 34, 4);
  // Separate approach to a hairpin with 11.13 m between parallel legs.
  // Drift towards the return leg, then recover on the actual approach.
  now += 20000;
  sample("A,0000.042,N,00000.066,E,12,180,230324", TurnCue::left, 34, 6);
  if (!interrupted) {
    // Slow approach. Alternate the nearest leg by ~0.93 m on each side
    // of the midpoint without leaving the existing ambiguity margin.
    for (int i = 0; i < 4; ++i) {
      sample("A,0000.040,N,00000.0685,E,0,180,230324", TurnCue::none, 0, 0);
      sample("A,0000.040,N,00000.0695,E,0,180,230324", TurnCue::none, 0, 0);
    }
    sample("A,0000.039,N,00000.066,E,4,180,230324", TurnCue::left, 28, 6);
  } else {
    sample("A,0000.040,N,00000.069,E,12,180,230324", TurnCue::none, 0, 0);
    sample("A,0000.038,N,00000.0695,E,12,180,230324", TurnCue::none, 0, 0);
  }
  sample("A,0000.036,N,00000.066,E,12,180,230324", TurnCue::left, 23, 6);
  sample("A,0000.032,N,00000.066,E,14,180,230324", TurnCue::left, 15, 6);
  sample("A,0000.028,N,00000.066,E,14,180,230324", TurnCue::left, 8, 6);
  sample("A,0000.025,N,00000.066,E,11,180,230324", TurnCue::none, 0, 0);
  sample("A,0000.024,N,00000.069,E,11,90,230324", TurnCue::left, 6, 7);
  sample("A,0000.025,N,00000.072,E,11,0,230324", TurnCue::none, 0, 0);
  sample("A,0000.028,N,00000.072,E,11,0,230324", TurnCue::right, 60, 8);
  sample("A,0000.032,N,00000.072,E,14,0,230324", TurnCue::right, 52, 8);
  // Last turn, then a unique approach on the terminal eastbound segment.
  sample("A,0000.054,N,00000.072,E,14,0,230324", TurnCue::right, 12, 8);
  const char* approach = "A,0000.060,N,00000.090,E,1,90,230324";
  const char* end = "A,0000.060,N,00000.096,E,1,90,230324";
  final_sample(approach, 12);
  if (interrupted) {
    sample("V,,,,,,,230324,,,N", TurnCue::none, 0, 0);
    // A lone terminal projection after GPS loss is insufficient.
    sample(end, TurnCue::none, 0, 0);
    final_sample(approach, 12);
    // The corner is ambiguous and breaks the evidence of progression.
    sample("A,0000.060,N,00000.072,E,1,90,230324", TurnCue::none, 0, 0);
    sample(end, TurnCue::none, 0, 0);
    final_sample(approach, 12);
  }
  expect_arrival = true;
  sample(end, TurnCue::none, 0, 0);
  sample(end, TurnCue::none, 0, 0);
  expect_arrival = false;
  assert(arrival != checking && final_leg != arrival && final_leg != checking && final_leg != gps);
  if (interrupted) assert(arrival != gps && arrival != outside);
  // A delayed RMC keeps the receiver current without refreshing the route match.
  now += 2500;
  feed(approach, "115959");
  assert(demo.update(rx, now).status == NavigationFrameStatus::arrived);
  now += 501;
  assert(rx.navigation(now).valid);
  for (int view = 0; view < 2; ++view) {
    const auto expired = demo.update(rx, now);
    assert(expired.status == NavigationFrameStatus::matching);
    assert(raster(expired, demo.geometry()) == checking);
    demo.toggle_layout();
  }
  final_sample(approach, 12);
  expect_arrival = true;
  sample(end, TurnCue::none, 0, 0);
  expect_arrival = false;
  sample("V,,,,,,,230324,,,N", TurnCue::none, 0, 0);
}
int main(int argc, char**) {
  if (argc == 1) replay(false, 0, true);
  replay(false, argc - 1);
  replay(true, argc - 1);
}
""")
    subprocess.run(["c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                    "-I", work / "include", source, root / "src/nmea.cpp",
                    "-o", work / "close"], check=True)
    subprocess.run([work / "close"], check=True)
    track.write_text("""<gpx><trk><trkseg>
      <trkpt lat="0" lon="0"/><trkpt lat="0.0005" lon="0"/>
      <trkpt lat="0.0005" lon="0.0005"/><trkpt lat="0" lon="0.0005"/>
      <trkpt lat="0" lon="0"/></trkseg></trk></gpx>""")
    loop = subprocess.check_output(cli + [track, "--turn", "2:right", "--turn", "3:right",
                                          "--turn", "4:right"])
    (work / "include/motolink/demo_primary.inc").write_bytes(loop)
    subprocess.run(["c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                    "-I", work / "include", source, root / "src/nmea.cpp",
                    "-o", work / "loop"], check=True)
    subprocess.run([work / "loop", "loop"], check=True)
    # A third segment crossing the shared vertex vetoes the same approach.
    track.write_text(track.read_text().replace('<trkpt lat="0" lon="0.0005"/>',
        '<trkpt lat="0.0005" lon="0.0001"/><trkpt lat="-0.0005" lon="-0.0001"/><trkpt lat="0" lon="0.0005"/>'))
    crossing = subprocess.check_output(cli + [track, "--turn", "2:right"])
    (work / "include/motolink/demo_primary.inc").write_bytes(crossing)
    subprocess.run(["c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                    "-I", work / "include", source, root / "src/nmea.cpp",
                    "-o", work / "crossing"], check=True)
    subprocess.run([work / "crossing", "loop", "crossing"], check=True)
print("PASS: no false arrival at shared GPX start and finish")
print("PASS: close GPX turns and ambiguous hairpin through NMEA in both layouts")
