#include "native_render_policy.hpp"
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

int main() {
  try {
    using observatory::preferFragmentWeather;
    if (!preferFragmentWeather("Intel", "Mesa Intel(R) UHD Graphics (CML GT2)"))
      throw std::runtime_error("measured Comet Lake backend selection");
    for (auto [vendor, renderer] : {
             std::pair{"Intel", "Mesa Intel(R) Graphics (RPL-P)"},
             {"Intel", "Mesa Intel(R) HD Graphics (SKL GT2)"},
             {"AMD", "AMD Radeon Graphics"},
             {"Mesa", "llvmpipe (LLVM 21.1)"},
             {"Intel", "Observatory WebGPU"},
             {"Unknown", "Mesa Intel(R) UHD Graphics (CML GT2)"}})
      if (preferFragmentWeather(vendor, renderer))
        throw std::runtime_error("unmeasured architectures must retain their policy");
#if defined(__linux__) && !defined(__EMSCRIPTEN__)
    constexpr auto option = "radeonsi_inline_uniforms";
    ::unsetenv(option);
    observatory::configureNativeRenderPolicy();
    if (!std::getenv(option) || std::string(std::getenv(option)) != "false")
      throw std::runtime_error(
          "default native policy must avoid live uniform specialization");
    for (const char *overrideValue : {"true", "false", ""}) {
      ::setenv(option, overrideValue, 1);
      observatory::configureNativeRenderPolicy();
      if (std::string(std::getenv(option)) != overrideValue)
        throw std::runtime_error(
            "explicit operator policy must remain unchanged");
    }
#endif
    std::cout << "Native render policy and operator overrides passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
