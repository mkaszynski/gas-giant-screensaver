#include "headless_context.hpp"
#include "native_render_policy.hpp"
#include "renderer.hpp"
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
    char name[] = "/tmp/observatory-cloud-quadrature-XXXXXX";
    const auto directory = mkdtemp(name);
    require(directory, "Quadrature fixture directory");
    path = directory;
    const auto root =
        std::filesystem::absolute(Renderer::defaultDataDirectory());
    std::filesystem::copy(root / "shaders", path / "shaders",
                          std::filesystem::copy_options::recursive);
    std::filesystem::create_directory_symlink(root / "assets", path / "assets");
    const auto file = path / "shaders/weather_quadrature.glsl";
    std::ifstream input(file);
    std::ostringstream text;
    text << input.rdbuf();
    auto source = text.str();
    if (perturbed) {
      const auto at = source.find(".2113248654");
      require(at != std::string::npos, "Gaussian negative control entry point");
      source.replace(at, std::string(".2113248654").size(), ".41");
    } else {
      source = "#undef OBSERVATORY_NATIVE_GAUSSIAN_QUADRATURE\n" + source;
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
        {1200, 162000, WeatherPreset::Storm, 321, 181, {}}};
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
      require(before == after,
              "Explicit Gaussian taps must preserve rendered pixels");
      if (!samplingVisible)
        samplingVisible = before != capture(perturbed.path.string(), test);
    }
    require(samplingVisible, "Cases must expose changes to Gaussian sampling");
    std::cout
        << "Native Gaussian specialization: 9 moving frames pixel-identical\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
