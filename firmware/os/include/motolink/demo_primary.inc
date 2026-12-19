inline const DemoItinerary& demo_primary() {
  static constexpr MapPointMm points[] = {{0,0}, {0,111320}, {111320,111320}, {111320,222640}};
  static constexpr uint32_t chain[] = {0,111320,222640,333960};
  static constexpr TurnCue turns[] = {TurnCue::none, TurnCue::right, TurnCue::left, TurnCue::none};
  static constexpr DemoItinerary route = {points, chain, turns, 4, 0, 0, 111320000};
  return route;
}
