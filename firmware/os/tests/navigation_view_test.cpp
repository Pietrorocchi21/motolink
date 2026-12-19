#include "motolink/navigation_view.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace motolink;

int main(int argc, char** argv) {
  const RouteCue left{TurnCue::left, 180, 400};
  const auto current = navigation_view(left, true, true, 500, 300);
  assert(current.turn == TurnCue::left && current.meters == 180);
  assert(navigation_view(left, false, true, 500, 300).turn == TurnCue::none);
  assert(navigation_view(left, true, false, 500, 300).turn == TurnCue::none);
  assert(navigation_view(left, true, true, 700, 300).turn == TurnCue::none);
  assert(navigation_view(left, true, true, 400, 0).turn == TurnCue::none);
  assert(navigation_view(left, true, true, 699, 300).turn == TurnCue::left);
  const RouteCue right{TurnCue::right, 0, UINT32_MAX - 20};
  const auto immediate = navigation_view(right, true, true, 9, 300);
  assert(immediate.turn == TurnCue::right && immediate.meters == 0);
  assert(navigation_view(right, true, true, 279, 300).turn == TurnCue::none);
  assert(navigation_view({TurnCue::none, 0, 0}, true, true, 0, 300).turn == TurnCue::none);
  assert(navigation_view({TurnCue::straight, 50, 0}, true, true, 0, 300).turn == TurnCue::straight);
  assert(approach_progress(current, 300).percent == 40);
  assert(approach_progress({TurnCue::left, 80}, 300).percent == 73);
  assert(approach_progress({TurnCue::left, 350}, 300).percent == 0);
  assert(approach_progress(current, 0).percent == 0);
  assert(approach_progress(immediate, 300).percent == 100);
  assert(!approach_progress({TurnCue::none, 0}, 300).visible);
  assert(approach_progress({TurnCue::right, 1}, UINT32_MAX).percent == 99);
  if (argc == 2 && std::strcmp(argv[1], "--fixtures") == 0) {
    std::printf("{\"direction\":\"left\",\"meters\":%lu}\n", static_cast<unsigned long>(current.meters));
    const auto expired = navigation_view(left, true, true, 700, 300);
    assert(expired.turn == TurnCue::none);
    std::puts("{\"direction\":null,\"meters\":null}");
  }
}
