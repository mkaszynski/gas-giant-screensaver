#include "headless_context.hpp"
#include "native_render_policy.hpp"
#include "renderer.hpp"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <vector>
using namespace observatory;
namespace {
using Pixels = std::vector<unsigned char>;
void require(bool value, const char *message) {
  if (!value)
    throw std::runtime_error(message);
}
enum class Flavor { Perturbed, UnsupportedStorage, Nearest, NearestPerturbed };
struct Fixture {
  std::filesystem::path path;
  explicit Fixture(Flavor flavor) {
    char name[] = "/tmp/observatory-weather-fused-XXXXXX";
    const auto directory = mkdtemp(name);
    require(directory, "Fusion fixture directory");
    path = directory;
    const auto root =
        std::filesystem::absolute(Renderer::defaultDataDirectory());
    std::filesystem::copy(root / "shaders", path / "shaders",
                          std::filesystem::copy_options::recursive);
    std::filesystem::create_directory_symlink(root / "assets", path / "assets");
    if (flavor == Flavor::Perturbed || flavor == Flavor::NearestPerturbed) {
      const auto file = path / "shaders/weather_composite.glsl";
      std::ifstream input(file);
      std::ostringstream text;
      text << input.rdbuf();
      auto source = text.str();
      const std::string anchor = "return displayColor(L);";
      const auto at = source.find(anchor);
      require(at != std::string::npos, "Fused negative control anchor");
      source.replace(at, anchor.size(), "return displayColor(L*.9);");
      std::ofstream(file) << source;
    }
    if (flavor == Flavor::UnsupportedStorage) {
      const auto file = path / "shaders/weather-half-probe.frag";
      std::ifstream input(file);
      std::ostringstream text;
      text << input.rdbuf();
      auto source = text.str();
      const std::string from = "color=uProbeValues[int(gl_FragCoord.x)];";
      const auto at = source.find(from);
      require(at != std::string::npos, "Storage probe negative control anchor");
      source.replace(at, from.size(), "color=vec4(0.);");
      std::ofstream(file) << source;
    }
    if (flavor == Flavor::Nearest || flavor == Flavor::NearestPerturbed) {
      const std::string helper = "vec4 nearestWeather(vec4 v){return "
                                 "vec4(unpackHalf2x16(packHalf2x16(v.rg)),"
                                 "unpackHalf2x16(packHalf2x16(v.ba)));}\n";
      for (const auto *name : {"weather-half-probe.frag", "weather.frag"}) {
        const auto file = path / "shaders" / name;
        std::ifstream input(file);
        std::ostringstream text;
        text << input.rdbuf();
        auto source = text.str();
        const auto main = source.find("void main()");
        require(main != std::string::npos,
                "Nearest storage fixture entry point");
        source.insert(main, helper);
        if (std::string(name) == "weather-half-probe.frag") {
          const std::string from = "color=uProbeValues[int(gl_FragCoord.x)];";
          const auto at = source.find(from);
          require(at != std::string::npos, "Nearest probe anchor");
          source.replace(
              at, from.size(),
              "color=nearestWeather(uProbeValues[int(gl_FragCoord.x)]);");
        } else {
          const std::string from =
              "#ifdef OBSERVATORY_FUSED_WEATHER\n color=weatherDisplay";
          const auto at = source.find(from);
          require(at != std::string::npos, "Nearest target anchor");
          source.insert(at, "color=nearestWeather(color);skyWeather="
                            "nearestWeather(skyWeather);\n");
          // A simulated nearest target must select the nearest fused program.
          // A wrong mode fails compilation, then the existing fused-only
          // negative control detects the fallback instead of passing vacuously.
          source.insert(
              source.find('\n') + 1,
              "#if defined(OBSERVATORY_FUSED_WEATHER) && "
              "defined(OBSERVATORY_HALF_TRUNCATE)\n"
              "#error nearest fixture selected truncating storage\n#endif\n");
        }
        std::ofstream(file) << source;
      }
    }
  }
  ~Fixture() { std::filesystem::remove_all(path); }
};
struct Case {
  double sky, route;
  WeatherPreset preset;
  int width, height;
  std::vector<Scene> scenes;
  bool cache = true, meteors = false;
};
std::vector<Pixels> capture(const std::string &root, const Case &test,
                            bool fused) {
  SurfaceOptions options{true, 0, test.route};
  options.weatherCache = test.cache;
  options.weatherComposite = fused;
  options.weatherCompute = false;
  options.weatherComputeAuto = false;
  Renderer renderer(root, {}, options);
  renderer.setWeatherPreset(test.preset);
  std::vector<Pixels> frames;
  for (std::size_t frame = 0; frame < test.scenes.size(); ++frame) {
    const double elapsed = frame / 30.;
    if (test.meteors) {
      MeteorFrame meteor;
      // Begin after the preview stream's 0.55-second lead-in.
      meteor.seconds = 1200.9 + elapsed;
      meteor.options.mode = MeteorMode::Preview;
      meteor.options.rate = 1800;
      meteor.options.previewStart = 1200;
      renderer.setMeteorFrame(meteor);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, test.width, test.height);
    renderer.renderScene(
        test.width, test.height, test.scenes[frame], test.sky + elapsed, 1800,
        1, true, true, {1790900000. + elapsed, 1. / 30}, 1790900000. + elapsed);
    Pixels pixels(test.width * test.height * 4);
    glReadPixels(0, 0, test.width, test.height, GL_RGBA, GL_UNSIGNED_BYTE,
                 pixels.data());
    require(glGetError() == GL_NO_ERROR, "Fusion reference render GL error");
    frames.push_back(std::move(pixels));
  }
  return frames;
}
} // namespace
int main() {
  try {
    configureNativeRenderPolicy();
    HeadlessContext context(640, 360);
    const auto root = Renderer::defaultDataDirectory();
    std::vector<Case> cases{
        {510, 162000, WeatherPreset::Clear, 321, 181, {}},
        {1740, 5600.390625, WeatherPreset::Fair, 640, 360, {}},
        {1200, 162000, WeatherPreset::Storm, 321, 181, {}},
        {510, 5600.390625, WeatherPreset::Storm, 640, 360, {}},
        {1254.9, 162000, WeatherPreset::Fair, 321, 181, {}},
        {1180, 0, WeatherPreset::Auto, 640, 360, {}},
        {510, 162000, WeatherPreset::Fog, 321, 181, {}},
        {1740, 5600.390625, WeatherPreset::Overcast, 321, 181, {}}};
    auto uncached = cases[1];
    uncached.cache = false;
    cases.push_back(uncached);
    auto meteors = cases[0];
    meteors.meteors = true;
    meteors.width = 640;
    meteors.height = 360;
    cases.push_back(meteors);
    {
      SurfaceWorld world(root + "/assets/world/moon.ggworld");
      for (auto &test : cases)
        for (int frame = 0; frame < 3; ++frame)
          test.scenes.push_back(travelScene(world, test.sky + frame / 30.,
                                            test.route + frame / 30.));
    }
    Fixture perturbed(Flavor::Perturbed),
        unsupported(Flavor::UnsupportedStorage);
    Fixture nearest(Flavor::Nearest),
        nearestPerturbed(Flavor::NearestPerturbed);
    const auto nearestReference =
        capture(nearest.path.string(), cases[1], false);
    const auto nearestCandidate =
        capture(nearest.path.string(), cases[1], true);
    for (size_t frame = 0; frame < nearestReference.size(); ++frame) {
      int peak = 0;
      unsigned long long error = 0;
      for (size_t channel = 0; channel < nearestReference[frame].size();
           ++channel) {
        const int difference = std::abs(int(nearestReference[frame][channel]) -
                                        int(nearestCandidate[frame][channel]));
        peak = std::max(peak, difference);
        error += difference;
      }
      const double mean = double(error) / nearestReference[frame].size();
      std::cout << "Nearest storage image difference: peak " << peak
                << ", mean " << mean << '\n';
      // Use the same display-code bound as the ordinary image comparisons:
      // software compiler reassociation may round a few final colors apart.
      require(peak <= 1 && mean < .001,
              "Nearest storage policy must preserve the target conversion");
    }
    require(nearestReference !=
                capture(nearestPerturbed.path.string(), cases[1], true),
            "Nearest policy comparison must exercise the fused shader");
    require(capture(root, cases.front(), false) ==
                capture(unsupported.path.string(), cases.front(), true),
            "Unknown half storage must retain the reference display path");
    bool samplingVisible = false;
    for (const auto &test : cases) {
      const auto before = capture(root, test, false);
      const auto after = capture(root, test, true);
      if (test.meteors) {
        auto without = test;
        without.meteors = false;
        require(before != capture(root, without, false),
                "Meteor case must contain visible events");
      }
      require(before.size() == after.size(), "Fusion comparison frame count");
      for (size_t frame = 0; frame < before.size(); ++frame) {
        unsigned long long error = 0;
        int peak = 0;
        for (size_t channel = 0; channel < before[frame].size(); ++channel) {
          const int difference = std::abs(int(before[frame][channel]) -
                                          int(after[frame][channel]));
          error += difference;
          peak = std::max(peak, difference);
        }
        const double mean = double(error) / before[frame].size();
        std::cout << "Fusion image difference: peak " << peak << ", mean "
                  << mean << '\n';
        require(peak <= 1 && mean < .001,
                "Fusion evaluation must differ by at most one display code");
      }
      if (!samplingVisible)
        samplingVisible =
            before != capture(perturbed.path.string(), test, true);
    }
    require(samplingVisible,
            "Cases must expose changes to foreground lighting");
    std::cout << "Native weather fusion: moving frames differ by at "
                 "most one display code\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
