#include "motolink/bench_imu_timing.hpp"
#include <cassert>

int main() {
  motolink::BenchImuTiming t;
  uint64_t now = (uint64_t{1} << 32) - 20;
  auto clock = [&] { return now; };
  auto transfer = [&] { now += 40; return 0; };
  assert(t.read(clock, transfer) == 0 && !t.reads.count);
  now = (uint64_t{1} << 32) - 20;
  t.begin(now);
  assert(t.read(clock, transfer) == 0);
  t.end();
  assert(!t.gaps.count && t.reads.maximum == 40);
  now += 9960;
  t.begin(now);
  assert(t.gaps.maximum == 10000);
  assert(t.read(clock, [&] { now += 1700; return -1; }) == -1);
  t.end();
  now += 14800;
  t.begin(now);
  t.end();
  assert(t.gaps.count == 2 && t.gaps.total == 26500 && t.gaps.maximum == 16500);
  assert(t.reads.count == 2 && t.reads.total == 1740 && t.reads.maximum == 1700);
  // A 32-bit millisecond uptime also wraps without affecting the timer.
  motolink::BenchImuTiming ms;
  ms.begin((uint64_t{1} << 32) * 1000 - 5000);
  ms.end();
  ms.begin((uint64_t{1} << 32) * 1000 + 5000);
  assert(ms.gaps.maximum == 10000);
}
