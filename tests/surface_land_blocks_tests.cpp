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
    char name[] = "/tmp/observatory-land-blocks-XXXXXX";
    const auto directory = mkdtemp(name);
    require(directory, "Land block fixture directory");
    path = directory;
    const auto root =
        std::filesystem::absolute(Renderer::defaultDataDirectory());
    std::filesystem::copy(root / "shaders", path / "shaders",
                          std::filesystem::copy_options::recursive);
    std::filesystem::create_directory_symlink(root / "assets", path / "assets");
    const auto file = path / "shaders/surface.frag";
    std::ifstream input(file);
    std::ostringstream text;
    text << input.rdbuf();
    auto source = text.str();
    if (perturbed) {
      const std::string anchor =
          " color=vec4(min(land*uSceneScale,vec3(60000.)),1.);";
      const auto at = source.find(anchor);
      require(at != std::string::npos, "Land shader negative-control marker");
      source.insert(at, "#ifdef SURFACE_PURE_LAND\n land*=.9;\n#endif\n");
    } else {
      source.insert(source.find('\n') + 1, "#undef SURFACE_PURE_LAND\n");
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
  options.weatherCache = true;
  options.weatherComposite = true;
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
            "Land block reference render GL error");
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
        {510, 16200, WeatherPreset::Clear, 321, 181, {}},
        {1740, 16200, WeatherPreset::Fair, 640, 360, {}},
        {1200, 16200, WeatherPreset::Storm, 321, 181, {}},
        {510, 16200, WeatherPreset::Fog, 640, 360, {}},
        {510, 5600.390625, WeatherPreset::Fair, 321, 181, {}},
        {1740, 5600.390625, WeatherPreset::Storm, 640, 360, {}}};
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
      require(before.size() == after.size(),
              "Land block comparison frame count");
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
        std::cout << "Land block image difference: peak " << peak << ", mean "
                  << mean << '\n';
        require(
            peak <= 1 && mean < .001,
            "Land block evaluation must differ by at most one display code");
      }
      if (!samplingVisible)
        samplingVisible = before != capture(perturbed.path.string(), test);
    }
    require(samplingVisible,
            "Cases must expose changes to selected land shader");
    std::cout << "Native land shaders: moving frames differ by at "
                 "most one display code\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
