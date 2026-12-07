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
struct Fixture {
  std::filesystem::path path;
  explicit Fixture(bool perturbed = false) {
    char name[] = "/tmp/observatory-cloud-ray-XXXXXX";
    const auto directory = mkdtemp(name);
    require(directory, "Quadrature fixture directory");
    path = directory;
    const auto root =
        std::filesystem::absolute(Renderer::defaultDataDirectory());
    std::filesystem::copy(root / "shaders", path / "shaders",
                          std::filesystem::copy_options::recursive);
    std::filesystem::create_directory_symlink(root / "assets", path / "assets");
    const auto file = path / "shaders/weather.frag";
    std::ifstream input(file);
    std::ostringstream text;
    text << input.rdbuf();
    auto source = text.str();
    if (perturbed) {
      const auto at = source.find("densityRayNoise=frameRay/14.");
      require(at != std::string::npos,
              "Prepared ray negative control entry point");
      source.replace(at, std::string("densityRayNoise=frameRay/14.").size(),
                     "densityRayNoise=frameRay/15.");
    } else {
      const auto at = source.find('\n');
      source.insert(at + 1, "#undef OBSERVATORY_NATIVE_PREPARED_RAY\n");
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
};
std::vector<Pixels> capture(const std::string &root, const Case &test) {
  SurfaceOptions options{true, 0, test.route};
  options.weatherCache = false;
  options.weatherCompute = false;
  options.weatherComputeAuto = false;
  Renderer renderer(root, {}, options);
  renderer.setWeatherPreset(test.preset);
  std::vector<Pixels> frames;
  for (std::size_t frame = 0; frame < test.scenes.size(); ++frame) {
    const double elapsed = frame / 30.;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, test.width, test.height);
    renderer.renderScene(
        test.width, test.height, test.scenes[frame], test.sky + elapsed, 1800,
        1, true, true, {1790900000. + elapsed, 1. / 30}, 1790900000. + elapsed);
    Pixels pixels(test.width * test.height * 4);
    glReadPixels(0, 0, test.width, test.height, GL_RGBA, GL_UNSIGNED_BYTE,
                 pixels.data());
    require(glGetError() == GL_NO_ERROR,
            "Quadrature reference render GL error");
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
        {510, 162000, WeatherPreset::Auto, 321, 181, {}},
        {1740, 5600.390625, WeatherPreset::Fair, 640, 360, {}},
        {1200, 162000, WeatherPreset::Storm, 321, 181, {}},
        {510, 5600.390625, WeatherPreset::Storm, 640, 360, {}},
        {1254.9, 162000, WeatherPreset::Fair, 321, 181, {}},
        {1180, 0, WeatherPreset::Auto, 640, 360, {}}};
    {
      SurfaceWorld world(root + "/assets/world/moon.ggworld");
      for (auto &test : cases)
        for (int frame = 0; frame < 3; ++frame)
          test.scenes.push_back(travelScene(world, test.sky + frame / 30.,
                                            test.route + frame / 30.));
    }
    Fixture reference, perturbed(true);
    bool samplingVisible = false;
    for (const auto &test : cases) {
      const auto before = capture(reference.path.string(), test);
      const auto after = capture(root, test);
      require(before.size() == after.size(), "Ray comparison frame count");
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
        std::cout << "Ray coordinate difference: peak " << peak << ", mean "
                  << mean << '\n';
        require(peak <= 1 && mean < .001,
                "Ray factoring must differ by at most one display code");
      }
      if (!samplingVisible)
        samplingVisible = before != capture(perturbed.path.string(), test);
    }
    require(samplingVisible,
            "Cases must expose changes to ray noise coordinates");
    std::cout << "Native ray coordinate factoring: moving frames differ by at "
                 "most one display code\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
