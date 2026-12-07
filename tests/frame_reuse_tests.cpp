#include "frame_reuse.hpp"
#include <iostream>
using namespace observatory;
using namespace std::chrono;
void require(bool ok, const char *reason) {
  if (!ok)
    throw std::runtime_error(reason);
}
int main() {
  try {
    for (int fps : {30, 60}) {
      const auto start = FrameReuse::Clock::time_point{};
      const auto period = duration_cast<FrameReuse::Clock::duration>(
          duration<double>(1. / fps));
      FrameReuse cache(fps);
      require(cache.needsRender("A", start), "cold cache must render");
      cache.produced(start, start + milliseconds(2));
      cache.consumed("A");
      require(!cache.needsRender("B", start + milliseconds(3)),
              "matching monitor shares a complete image");
      require(!cache.needsRender("A", start + milliseconds(4)),
              "extra damage callbacks do not trace extra frames");
      require(cache.needsRender("A", start + period),
              "producer advances at the configured cadence");
      cache.consumed("B");
      require(cache.needsRender("B", start + period),
              "either active monitor can produce the next frame");
      cache.produced(start, start + milliseconds(80));
      cache.consumed("A");
      require(!cache.needsRender("B", start + milliseconds(81)),
              "slow frame is not duplicated for the other monitor");
      require(cache.needsRender("B", start + seconds(10)),
              "DPMS resume cannot preserve a stale image indefinitely");
      require(cache.needsRender("B", start - milliseconds(1)),
              "clock reversal invalidates the cadence");
      cache.invalidate();
      require(cache.needsRender("B", start), "state changes force a new frame");
    }
    for (int fps : {0, 61}) {
      bool rejected = false;
      try {
        FrameReuse invalid(fps);
      } catch (const std::invalid_argument &) {
        rejected = true;
      }
      require(rejected, "invalid frame caps must be rejected");
    }
    std::cout << "Shared-output frame cadence and resume behavior passed\n";
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
