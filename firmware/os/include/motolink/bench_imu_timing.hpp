#pragma once
#include <cstdint>

namespace motolink {
// Single writer and USB reader in app_main. No samples retained.
struct BenchImuTiming {
  struct Summary {
    uint64_t count = 0, total = 0, maximum = 0;
    void add(uint64_t us) {
      ++count;
      total += us;
      if (us > maximum) maximum = us;
    }
  };
  Summary gaps, reads;
  uint64_t previous = 0;
  bool seen = false, polling = false;

  void begin(uint64_t now) {
    if (seen) gaps.add(now - previous);
    previous = now;
    seen = polling = true;
  }
  void end() { polling = false; }

  template<class Clock, class Transfer>
  int read(Clock clock, Transfer transfer) {
    if (!polling) return transfer();
    const uint64_t start = clock();
    const int result = transfer();
    reads.add(static_cast<uint64_t>(clock()) - start);
    return result;
  }
};

inline BenchImuTiming& bench_imu_timing() {
  static BenchImuTiming timing;
  return timing;
}
}
