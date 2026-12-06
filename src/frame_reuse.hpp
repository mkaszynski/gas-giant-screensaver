#pragma once
#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <string>
#include <unordered_set>

namespace observatory {
// Outputs with identical scene settings share one frame. A second output may
// consume a slow frame after its nominal deadline, without tracing it again.
// An output returning from DPMS cannot keep an arbitrarily old frame alive.
class FrameReuse {
public:
  using Clock = std::chrono::steady_clock;
  explicit FrameReuse(int fps = 30) {
    if (fps < 1 || fps > 60)
      throw std::invalid_argument("Invalid shared frame rate");
    period = std::chrono::duration_cast<Clock::duration>(
        std::chrono::duration<double>(1. / fps));
  }
  bool needsRender(const std::string &output, Clock::time_point now) const {
    if (!valid || now < started)
      return true;
    if (now < deadline)
      return false;
    return now >= finished + period || presented.contains(output);
  }
  void produced(Clock::time_point start, Clock::time_point finish) {
    started = start;
    finished = std::max(start, finish);
    deadline = start + period;
    presented.clear();
    valid = true;
  }
  void consumed(const std::string &output) { presented.insert(output); }
  void invalidate() { valid = false; }

private:
  Clock::duration period{};
  Clock::time_point started{}, finished{}, deadline{};
  std::unordered_set<std::string> presented;
  bool valid = false;
};
} // namespace observatory
