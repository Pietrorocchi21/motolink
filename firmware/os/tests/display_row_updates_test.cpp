#include "motolink/display_row_updates.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace motolink;

static void bounds() {
  constexpr unsigned width = 8, height = 66, stride = 2 * width, size = height * stride;
  std::vector<uint8_t> before(size, 0), after(size, 0);
  auto plan = [&] {
    return plan_display_rows(before.data(), before.size(), after.data(), after.size(), width, height);
  };
  assert(plan().mode == DisplayRefresh::unchanged && plan().count == 0);
  after[0] = 7;
  after[size - 1] = 4;
  auto p = plan();
  assert(p.mode == DisplayRefresh::partial && p.count == 2 && p.transfers[0].first == 0 &&
         p.transfers[0].count == 1 && p.transfers[1].first == height - 1 && p.transfers[1].count == 1);
  after = before;
  for (unsigned y = 0; y < height; y += 2) after[y * stride] = 7;
  p = plan(); // Highly fragmented, use a bounded full refresh.
  assert(p.mode == DisplayRefresh::full && p.count == 5 && p.transfers[4].count == 2);
  assert(plan_display_rows(nullptr, 0, after.data(), size, width, height).mode == DisplayRefresh::full);
  assert(plan_display_rows(before.data(), size - 1, after.data(), size, width, height).mode ==
         DisplayRefresh::invalid);
  assert(plan_display_rows(nullptr, 0, after.data(), size - 1, width, height).mode ==
         DisplayRefresh::invalid);
  assert(display_full_rows(DisplayRowPlan::side_limit).count == DisplayRowPlan::transfer_limit);
  assert(display_full_rows(DisplayRowPlan::side_limit + 1).mode == DisplayRefresh::invalid);
}

static bool load(const char* path, std::vector<uint8_t>& data) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream) return false;
  data.assign(std::istreambuf_iterator<char>(stream), {});
  return !stream.bad();
}

int main(int argc, char** argv) {
  if (argc == 1) { bounds(); return 0; }
  if (argc != 4) return 2;
  const auto side = std::string(argv[1]);
  if (side != "128" && side != "240") return 2;
  const auto dim = static_cast<uint16_t>(std::stoi(side));
  std::vector<uint8_t> before, after;
  const bool known = std::string(argv[2]) != "-";
  if ((known && !load(argv[2], before)) || !load(argv[3], after)) return 3;
  const auto p = plan_display_rows(known ? before.data() : nullptr, before.size(),
                                  after.data(), after.size(), dim, dim);
  if (p.mode == DisplayRefresh::invalid) return 4;
  const char* mode = p.mode == DisplayRefresh::unchanged ? "unchanged" :
      p.mode == DisplayRefresh::partial ? "partial" : "full";
  std::printf("{\"mode\":\"%s\",\"transfers\":[", mode);
  for (std::size_t i = 0; i < p.count; ++i) {
    std::printf("%s[%u,%u]", i ? "," : "", static_cast<unsigned>(p.transfers[i].first),
                static_cast<unsigned>(p.transfers[i].count));
  }
  std::puts("]}");
}
