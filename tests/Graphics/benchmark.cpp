// Host microbenchmarks. Compare identical compiler flags and the median of multiple runs.
#include "Sprite.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace {
template<class F> void bench(const char *name, int count, F paint) {
  using Clock = std::chrono::steady_clock;
  for (int i = 0; i < 50; ++i) paint(i);
  const auto start = Clock::now();
  for (int i = 0; i < count; ++i) paint(i);
  const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start);
  std::printf("%s %lld\n", name, static_cast<long long>(elapsed.count()/count));
}
}

#include "P4Graphics/Bench.h"

struct HostBench {
  template<class F> void operator()(const char *name, int count, F paint) const {
    bench(name, count, paint);
  }
};

int main() {
  return paintScenes(HostBench{});
}
