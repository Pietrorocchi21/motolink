#pragma once

#include "motolink/trip_badge.hpp"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include "motolink/minimap_observation.hpp"

namespace motolink {

// Experiential RGB565 renderer; no byte-order conversion, driver or screen
// state. A caller supplies scratch space for a single band, not two frames.
class NavigationBandRaster {
 public:
  static constexpr unsigned max_rows = 16;

  // Synchronous 240 px bench only. The logical strip y=32..46 is
  // above all arrows (y>=62), inside the arc and away from the map.
  static void trip_mark(TripBadge::Mark mark, unsigned first, unsigned rows,
                        uint16_t* pixels) {
    using Mark = TripBadge::Mark;
    if (mark == Mark::none || first >= 48 || first + rows <= 29) return;
    const auto label = mark == Mark::recording ? literal("REC") :
                       mark == Mark::waiting ? literal("AVVIO...") :
                       mark == Mark::saving ? literal("SALVO...") :
                       mark == Mark::empty ? literal("0 PUNTI") :
                       mark == Mark::partial ? literal("PARZIALE") : literal("NO FILE");
    for (unsigned y = first; y < first + rows; ++y) {
      const int py = coordinate(y, 240);
      if (py < 32 || py >= 47) continue;
      for (unsigned x = 0; x < 240; ++x)
        if (label_pixel(label, coordinate(x, 240), py, 32, 3))
          pixels[(y - first) * 240 + x] = (mark == Mark::partial || mark == Mark::unsaved) ? 0xFDC0 : status_text;
    }
  }

  bool render(const NavigationFrame& frame, unsigned size, unsigned first_row,
              unsigned rows, uint16_t* out, std::size_t capacity,
              const MapObservation* observation = nullptr) const {
    if (!out || size < 128 || size > 256 || !rows || rows > max_rows ||
        first_row >= size || rows > size - first_row ||
        capacity < static_cast<std::size_t>(size) * rows) return false;

    const bool guide = frame.status == NavigationFrameStatus::guidance &&
        (frame.cue.turn == TurnCue::left || frame.cue.turn == TurnCue::right ||
         frame.cue.turn == TurnCue::straight);
    const auto fill = guide && frame.arc_visible ? frame.arc_permyriad : 0;
    constexpr double turn = 6.283185307179586;
    const auto angle = turn * (fill < 10000 ? fill : 10000) / 10000.0;
    // Endpoint vector from 12 o'clock, clockwise. Floating-point work is
    // bounded per band; no trigonometry or allocations per pixel.
    const int arc_x = fill && fill < 10000 ? static_cast<int>(std::sin(angle) * 1024) : 0;
    const int arc_y = fill && fill < 10000 ? -static_cast<int>(std::cos(angle) * 1024) : -1024;
    Label label{};
    Label detail{};
    Label remaining{};
    if (guide) {
      label = distance(frame.cue.meters);
    } else {
      switch (frame.status) {
        case NavigationFrameStatus::idle:
          label = literal("NESSUNA"); detail = literal("ROTTA");
          break;
        case NavigationFrameStatus::gps_missing:
          label = literal("ATTESA"); detail = literal("GPS");
          break;
        case NavigationFrameStatus::final_leg:
          label = literal("TRATTO"); detail = literal("FINALE");
          if (frame.final_meters) remaining = distance(frame.final_meters);
          break;
        case NavigationFrameStatus::arrived:
          label = literal("FINE"); detail = literal("ROTTA");
          break;
        case NavigationFrameStatus::off_route:
          label = literal("FUORI"); detail = literal("ROTTA");
          break;
        case NavigationFrameStatus::matching:
          label = literal("VERIFICA"); detail = literal("POSIZIONE");
          break;
        case NavigationFrameStatus::unavailable:
          label = literal("GUIDA"); detail = literal("NON DISP.");
          break;
        default: break;  // Malformed instructions supply no direction.
      }
    }
    auto* const band = out;
    for (unsigned y = first_row; y < first_row + rows; ++y) {
      for (unsigned x = 0; x < size; ++x) {
        const int px = coordinate(x, size), py = coordinate(y, size);
        const int dx = px - 128, dy = py - 128;
        const int radius = dx * dx + dy * dy;
        uint16_t color = radius < 126 * 126 ? background : 0;
        if (guide && frame.arc_visible && radius >= 116 * 116 && radius < 122 * 122) {
          const bool first_half = dx >= 0;
          const bool before_endpoint = dx * arc_y >= dy * arc_x;
          const bool filled = fill >= 10000 || (fill &&
              (fill <= 5000 ? first_half && before_endpoint : first_half || before_endpoint));
          color = filled ? accent : track;
        }
        if (guide) {
          if (arrow(frame.cue.turn, px, py) ||
              label_pixel(label, px, py, 137, label.count <= 7 ? 7 : 4)) color = text;
        } else if ((remaining.count && label_pixel(remaining, px, py, 181, 5)) ||
                   label_pixel(label, px, py, 103, 5) ||
                   label_pixel(detail, px, py, 140, 4)) {
          color = status_text;
        }
        *out++ = color;
      }
    }
    if (guide && observation && first_row <= pixel(220, size) &&
        first_row + rows > pixel(184, size)) {
      MapSlice slice;
      if (make_map_slice(frame, *observation, slice))
        draw_map(slice, frame.minimap_opacity, size, first_row, rows, band);
    }
    return true;
  }

 private:
  // 0..256 logical grid with pixel centers, independent of resolution.
  static int coordinate(unsigned p, unsigned size) {
    return static_cast<int>((p * 256u + 128u) / size);
  }
  static constexpr uint16_t background = 0x0822, track = 0x29A7;
  static constexpr uint16_t accent = 0xBAFE, text = 0xF79F, status_text = 0xB63A;

  struct Pixel { int x, y; };

  static unsigned pixel(unsigned logical, unsigned size) {
    return logical * size / 256u;
  }

  static uint16_t fade_map(unsigned opacity, uint16_t color) {
    if (opacity > 10000u) opacity = 10000u;
    const auto mix = [opacity](unsigned bg, unsigned fg) {
      return (bg * (10000u - opacity) + fg * opacity + 5000u) / 10000u;
    };
    return static_cast<uint16_t>((mix(background >> 11, color >> 11) << 11) |
        (mix((background >> 5) & 63u, (color >> 5) & 63u) << 5) |
        mix(background & 31u, color & 31u));
  }

  // Both axes use one scale. Coordinates were validated by make_map_slice.
  // This rectangle is entirely inside the dial and below the fixed cue.
  static void draw_map(const MapSlice& slice, unsigned opacity, unsigned size,
                       unsigned first, unsigned rows, uint16_t* out) {
    auto lo = slice.matched, hi = slice.matched;
    for (std::size_t i = 0; i < slice.count; ++i) {
      const auto p = slice.ahead[i];
      if (p.east < lo.east) lo.east = p.east;
      if (p.north < lo.north) lo.north = p.north;
      if (p.east > hi.east) hi.east = p.east;
      if (p.north > hi.north) hi.north = p.north;
    }
    const int32_t dx = hi.east - lo.east, dy = hi.north - lo.north;
    if (!dx && !dy) return;
    const bool wide = static_cast<int64_t>(dx) * 28 >= static_cast<int64_t>(dy) * 96;
    const int32_t span = wide ? dx : dy;
    // Reserve an inset for stroke and dot; the full overlay still fits
    // inside logical columns 76..180 and rows 184..220 at every size.
    const int32_t scale = wide ? 96 : 28;
    const int left = 128 - static_cast<int>(static_cast<int64_t>(dx) * scale / span) / 2;
    const int top = 202 - static_cast<int>(static_cast<int64_t>(dy) * scale / span) / 2;
    const auto project = [=](MapPointMm p) -> Pixel {
      const auto x = left + static_cast<int>(static_cast<int64_t>(p.east - lo.east) * scale / span);
      const auto y = top + static_cast<int>(static_cast<int64_t>(hi.north - p.north) * scale / span);
      return {static_cast<int>(pixel(x, size)), static_cast<int>(pixel(y, size))};
    };
    const auto color = fade_map(opacity, 0x7C39);
    const auto position = fade_map(opacity, 0xCEBF);
    if (color == background && position == background) return;
    const auto origin = project(slice.matched);
    auto prev = origin;
    for (std::size_t i = 0; i < slice.count; ++i) {
      const auto next = project(slice.ahead[i]);
      if (color != background)
        segment(prev, next, color, size, static_cast<int>(first),
                static_cast<int>(first + rows), out);
      prev = next;
    }
    if (position != background)
      dab(origin, size < 192 ? 2 : 3, position, size, first, first + rows, out);
  }

  // Simple solid mark, constant work and zero extra buffers.
  static void dab(Pixel p, int radius, uint16_t color, unsigned size,
                  int first, int end, uint16_t* out) {
    for (int dy = -radius; dy <= radius; ++dy) {
      const auto y = p.y + dy;
      if (y < first || y >= end) continue;
      const int half = radius - (dy < 0 ? -dy : dy);
      for (int x = p.x - half; x <= p.x + half; ++x)
        out[(y - first) * size + x] = color;
    }
  }

  static void segment(Pixel a, Pixel b, uint16_t color, unsigned size,
                      int first, int end, uint16_t* out) {
    // Widen the route within the existing marker inset on the 240 px dial.
    const int radius = size == 240 ? 2 : 1;
    if ((a.y + radius < first && b.y + radius < first) ||
        (a.y - radius >= end && b.y - radius >= end)) return;
    const int dx = a.x < b.x ? b.x - a.x : a.x - b.x;
    const int dy = a.y < b.y ? a.y - b.y : b.y - a.y;
    const int sx = a.x < b.x ? 1 : -1, sy = a.y < b.y ? 1 : -1;
    int err = dx + dy;
    // Band clipping is on writes; stepping from the true endpoint makes the
    // pixel path invariant across band heights.
    while (true) {
      dab(a, radius, color, size, first, end, out);
      if (a.x == b.x && a.y == b.y) return;
      const int e2 = 2 * err;
      if (e2 >= dy) { err += dy; a.x += sx; }
      if (e2 <= dx) { err += dx; a.y += sy; }
    }
  }

  struct Label { char chars[12] = {}; unsigned count = 0; };

  template <std::size_t N>
  static Label literal(const char (&value)[N]) {
    Label label;
    static_assert(N - 1 <= sizeof(label.chars), "Status label exceeds pixel-font buffer");
    for (std::size_t i = 0; i + 1 < N; ++i) label.chars[label.count++] = value[i];
    return label;
  }

  static Label distance(uint32_t meters) {
    Label label;
    if (!meters) {
      label.chars[0] = 'O'; label.chars[1] = 'R'; label.chars[2] = 'A';
      label.count = 3;
      return label;
    }
    // Round without adding to the full uint32_t distance. Keep the same
    // glyph height across 1.0 km / 999 m, including the decimal carry.
    const bool km = meters >= 1000;
    const bool decimal = km && meters < 99950;
    unsigned fraction = 0;
    if (decimal) {
      const auto tenths = meters / 100 + (meters % 100 >= 50);
      fraction = tenths % 10;
      meters = tenths / 10;
    } else if (km) {
      meters = meters / 1000 + (meters % 1000 >= 500);
    }
    char reversed[10];
    unsigned n = 0;
    while (meters) {
      reversed[n++] = static_cast<char>('0' + meters % 10u);
      meters /= 10u;
    }
    while (n) label.chars[label.count++] = reversed[--n];
    if (decimal) {
      label.chars[label.count++] = '.';
      label.chars[label.count++] = static_cast<char>('0' + fraction);
    }
    label.chars[label.count++] = ' ';
    if (km) label.chars[label.count++] = 'k';
    label.chars[label.count++] = 'm';
    return label;
  }

  static uint16_t glyph(char c) {
    constexpr uint16_t digits[] = {
        0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9,
        0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF,
    };
    if (c >= '0' && c <= '9') return digits[c - '0'];
    switch (c) {
      case 'O': return 0x7B6F;
      case 'R': return 0x6BED;
      case 'A': return 0x2BED;
      case 'C': return 0x7927;
      case 'D': return 0x6B6E;
      case 'E': return 0x79A7;
      case 'F': return 0x79A4;
      case 'G': return 0x796F;
      case 'L': return 0x4927;
      case 'I': return 0x7497;
      case 'N': return 0x5FFD;
      case 'P': return 0x6BA4;
      case 'S': return 0x79CF;
      case 'T': return 0x7492;
      case 'U': return 0x5B6F;
      case 'V': return 0x5B6A;
      case 'Z': return 0x72A7;
      case 'k': return 0x4975;
      case '.': return 0x0002;
      default: return 0;
    }
  }

  static bool label_pixel(const Label& label, int x, int y, int top, int scale) {
    if (!label.count) return false;
    const bool metric = label.chars[label.count - 1] == 'm';
    const int last = 4 * (static_cast<int>(label.count) - 1);
    const int width = (last + (metric ? 5 : 3)) * scale;
    const int u = x - (256 - width) / 2, v = y - top;
    if (u < 0 || u >= width || v < 0 || v >= 5 * scale) return false;
    const int cell = u / scale;
    const int row = v / scale;
    if (metric && cell >= last) {
      // Wider lowercase unit; three columns would look like an 'n'.
      constexpr unsigned m[] = {0, 0, 31, 21, 21};
      return (m[row] >> (4 - (cell - last))) & 1u;
    }
    const int col = cell % 4;
    if (col >= 3) return false;
    return (glyph(label.chars[u / (4 * scale)]) >> (14 - row * 3 - col)) & 1u;
  }

  static bool line(int x, int y, int ax, int ay, int bx, int by) {
    constexpr int r2 = 5 * 5;
    const int ux = x - ax, uy = y - ay, vx = bx - ax, vy = by - ay;
    const int dot = ux * vx + uy * vy, length2 = vx * vx + vy * vy;
    if (dot <= 0) return ux * ux + uy * uy <= r2;
    if (dot >= length2) return (x - bx) * (x - bx) + (y - by) * (y - by) <= r2;
    const int cross = ux * vy - uy * vx;
    return cross * cross <= r2 * length2;
  }

  static bool arrow(TurnCue cue, int x, int y) {
    if (y < 62 || y > 117 || x < 82 || x > 174) return false;
    if (cue == TurnCue::straight) {
      return line(x, y, 128, 112, 128, 70) || line(x, y, 128, 70, 111, 87) ||
             line(x, y, 128, 70, 145, 87);
    }
    if (cue == TurnCue::right) x = 256 - x;
    return line(x, y, 151, 110, 151, 84) || line(x, y, 151, 84, 100, 84) ||
           line(x, y, 100, 84, 113, 70) || line(x, y, 100, 84, 113, 98);
  }
};

}  // namespace motolink
