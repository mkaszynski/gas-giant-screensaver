#pragma once
#include <array>
namespace observatory {
// Exactly representable probes cover normal/subnormal values and both tie
// parities. Unrecognized behavior retains the original intermediate target.
inline constexpr std::array<float, 8> halfStorageInputs{
    1.f + 3.f / 4096, 1.f - 1.f / 4096, 3.f / 16777216, 3.f / 67108864,
    1.f + 1.f / 2048, 1.f + 3.f / 2048, 1.f / 33554432, 3.f / 33554432};
inline int classifyHalfStorage(const std::array<float, 8> &stored) {
  constexpr std::array<float, 8> nearest{
      1.f + 1.f / 1024, 1.f, 3.f / 16777216, 1.f / 16777216, 1.f,
      1.f + 2.f / 1024, 0.f, 2.f / 16777216};
  constexpr std::array<float, 8> truncated{
      1.f, 1.f - 1.f / 2048, 3.f / 16777216, 0.f, 1.f, 1.f + 1.f / 1024,
      0.f, 1.f / 16777216};
  if (stored == nearest)
    return 0;
  if (stored == truncated)
    return 1;
  return -1;
}
} // namespace observatory
