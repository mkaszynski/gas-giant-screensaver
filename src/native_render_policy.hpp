#pragma once
#include <cstdlib>
#include <string_view>

namespace observatory {
// Measured on Comet Lake GT2: the identical fragment solver is faster and
// avoids the compute path's full-float coordinate buffers. Other architectures
// retain their established backend until they have their own measurements.
inline bool preferFragmentWeather(std::string_view vendor,
                                  std::string_view renderer) {
  return vendor == "Intel" && renderer.starts_with("Mesa Intel") &&
         renderer.find("(CML GT2)") != std::string_view::npos;
}

inline void configureNativeRenderPolicy() {
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
  // Animated uniforms cause RadeonSI to compile several literal-specialized
  // graphics variants while drawing. Its background compilers compete with
  // rendering on shared-power APUs. Keep normal shader optimization, but use
  // the general uniform path instead. This is a process-local Mesa option;
  // other drivers ignore it and an explicit operator override takes priority.
  ::setenv("radeonsi_inline_uniforms", "false", 0);
#endif
}
} // namespace observatory
