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
enum class Flavor { Perturbed, ForcedEmpty, Unsupported };
struct Fixture {
  std::filesystem::path path;
  explicit Fixture(Flavor flavor) {
    char name[] = "/tmp/observatory-weather-empty-XXXXXX";
    const auto directory = mkdtemp(name);
    require(directory, "Empty weather fixture directory");
    path = directory;
    const auto root =
        std::filesystem::absolute(Renderer::defaultDataDirectory());
    std::filesystem::copy(root / "shaders", path / "shaders",
                          std::filesystem::copy_options::recursive);
    std::filesystem::create_directory_symlink(root / "assets", path / "assets");
    const auto file = path / "shaders" /
                      (flavor == Flavor::Perturbed ? "weather_sky_cache.glsl"
                                                   : "weather-empty.frag");
    std::ifstream input(file);
    std::ostringstream text;
    text << input.rdbuf();
    auto source = text.str();
    if (flavor == Flavor::Unsupported) {
      source.insert(source.find('\n') + 1,
                    "#error expected unsupported empty shader\n");
    } else {
      const std::string from = flavor == Flavor::Perturbed
                                   ? "estimate=vec4(0.,0.,0.,1.)"
                                   : "bool emptyWeatherCone(vec3 d){";
      const auto at = source.find(from);
      require(at != std::string::npos, "Empty weather negative control marker");
      source.replace(at, from.size(),
                     flavor == Flavor::Perturbed
                         ? "estimate=vec4(0.,0.,0.,.5)"
                         : "bool emptyWeatherCone(vec3 d){return true;");
    }
    std::ofstream(file) << source;
  }
  ~Fixture() { std::filesystem::remove_all(path); }
};
struct Case {
  double sky, route;
  WeatherPreset preset;
  int width, height;
  std::vector<Scene> scenes;
  bool cache = true, compute = false, transitions = false, meteors = false;
  double weather = 1790900000.;
  std::optional<GraphicsSettings> graphics;
};
double elapsed(const Case &test, size_t frame) {
  return test.transitions && frame ? 600. + (frame - 1) / 30. : frame / 30.;
}
std::vector<Pixels> capture(const std::string &root, const Case &test,
                            bool enabled) {
  SurfaceOptions options{true, 0, test.route};
  options.weatherCache = test.cache;
  options.weatherComposite = true;
  options.weatherEmptyCache = enabled;
  options.weatherCompute = test.compute;
  options.weatherComputeAuto = false;
  Renderer renderer(root, {}, options, test.graphics);
  std::vector<Pixels> frames;
  for (size_t frame = 0; frame < test.scenes.size(); ++frame) {
    renderer.setWeatherPreset(
        test.transitions && frame == 1 ? WeatherPreset::Storm : test.preset);
    if (test.meteors) {
      MeteorFrame meteor;
      meteor.seconds = 1200.9 + frame / 30.;
      meteor.options.mode = MeteorMode::Preview;
      meteor.options.rate = 1800;
      meteor.options.previewStart = 1200;
      renderer.setMeteorFrame(meteor);
    }
    const int width = test.transitions && frame == 1 ? 321 : test.width;
    const int height = test.transitions && frame == 1 ? 181 : test.height;
    const double time = elapsed(test, frame);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    renderer.renderScene(width, height, test.scenes[frame], test.sky + time,
                         1800, 1, true, true, {test.weather + time, 1. / 30},
                         test.weather + time);
    Pixels pixels(width * height * 4);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    require(glGetError() == GL_NO_ERROR, "Empty weather reference GL error");
    frames.push_back(std::move(pixels));
  }
  return frames;
}
void compare(const std::vector<Pixels> &before,
             const std::vector<Pixels> &after) {
  require(before.size() == after.size(),
          "Empty weather comparison frame count");
  for (size_t frame = 0; frame < before.size(); ++frame) {
    require(before[frame].size() == after[frame].size(),
            "Empty weather comparison dimensions");
    unsigned long long error = 0;
    int peak = 0;
    for (size_t channel = 0; channel < before[frame].size(); ++channel) {
      const int difference =
          std::abs(int(before[frame][channel]) - int(after[frame][channel]));
      error += difference;
      peak = std::max(peak, difference);
    }
    const double mean = double(error) / before[frame].size();
    std::cout << "Empty weather image difference: peak " << peak << ", mean "
              << mean << std::endl;
    require(peak <= 1 && mean < .001,
            "Empty weather certificates must preserve display values");
  }
}
} // namespace
int main() {
  try {
    unsetenv("OBSERVATORY_DISABLE_EMPTY_WEATHER");
    configureNativeRenderPolicy();
    HeadlessContext context(1920, 1080);
    const auto root = Renderer::defaultDataDirectory();
    std::vector<Case> cases{
        {510, 162000, WeatherPreset::Auto, 1920, 1080, {}},
        {1740, 162000, WeatherPreset::Auto, 321, 181, {}},
        {510, 5600.390625, WeatherPreset::Auto, 640, 360, {}},
        {1740, 5600.390625, WeatherPreset::Fair, 640, 360, {}},
        {1200, 162000, WeatherPreset::Storm, 321, 181, {}},
        {510, 5600.390625, WeatherPreset::Storm, 640, 360, {}},
        {1254.9, 162000, WeatherPreset::Fair, 321, 181, {}},
        {1180, 0, WeatherPreset::Auto, 640, 360, {}},
        {510, 162000, WeatherPreset::Fog, 321, 181, {}},
        {1740, 5600.390625, WeatherPreset::Overcast, 321, 181, {}},
        {510, 16200, WeatherPreset::Clear, 640, 360, {}},
        {1740, 16200, WeatherPreset::Fog, 191, 337, {}},
        {510, 162000, WeatherPreset::Overcast, 640, 360, {}}};
    auto transitions = cases[0];
    transitions.width = 640;
    transitions.height = 360;
    transitions.transitions = true;
    cases.push_back(transitions);
    auto later = cases[0];
    later.width = 640;
    later.height = 360;
    later.weather += 4. * 3600.;
    cases.push_back(later);
    auto uncached = cases[3];
    uncached.cache = false;
    cases.push_back(uncached);
    auto compute = cases[3];
    compute.compute = true;
    cases.push_back(compute);
    auto reduced = cases[3];
    reduced.graphics = GraphicsSettings::forPreset(GraphicsPreset::Medium);
    cases.push_back(reduced);
    auto meteors = cases[6];
    meteors.width = 640;
    meteors.height = 360;
    meteors.meteors = true;
    cases.push_back(meteors);
    {
      SurfaceWorld world(root + "/assets/world/moon.ggworld");
      for (auto &test : cases)
        for (size_t frame = 0; frame < 3; ++frame)
          test.scenes.push_back(travelScene(world,
                                            test.sky + elapsed(test, frame),
                                            test.route + frame / 30.));
    }
    Fixture perturbed(Flavor::Perturbed), forced(Flavor::ForcedEmpty),
        unsupported(Flavor::Unsupported);
    bool samplingVisible = false;
    for (const auto &test : cases) {
      const auto before = capture(root, test, false);
      compare(before, capture(root, test, true));
      if (!samplingVisible)
        samplingVisible =
            before != capture(perturbed.path.string(), test, true);
    }
    require(samplingVisible,
            "Empty certificate comparisons must exercise a certified column");
    const auto &overcast = cases[12];
    const auto reference = capture(root, overcast, false);
    require(reference != capture(forced.path.string(), overcast, true),
            "Tests must detect an unsafe always-empty certificate");
    compare(reference, capture(unsupported.path.string(), overcast, true));
    auto withoutMeteors = cases.back();
    withoutMeteors.meteors = false;
    require(capture(root, cases.back(), true) !=
                capture(root, withoutMeteors, true),
            "Meteor comparison must contain visible meteors");
    std::cout << "Native empty weather certificates preserve moving frames\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
