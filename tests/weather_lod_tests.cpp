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
    char name[] = "/tmp/observatory-cloud-lod-XXXXXX";
    const auto directory = mkdtemp(name);
    require(directory, "LOD fixture directory");
    path = directory;
    const auto root =
        std::filesystem::absolute(Renderer::defaultDataDirectory());
    std::filesystem::copy(root / "shaders", path / "shaders",
                          std::filesystem::copy_options::recursive);
    std::filesystem::create_directory_symlink(root / "assets", path / "assets");
    const auto file = path / "shaders/weather_common.glsl";
    std::ifstream input(file);
    std::ostringstream text;
    text << input.rdbuf();
    auto source = text.str();
    const auto begin = source.find("float weatherDensityLod("),
               end = source.find("\n}", begin);
    require(begin != std::string::npos && end != std::string::npos,
            "LOD differential reference entry point");
    source.replace(begin, end + 2 - begin,
                   perturbed
                       ? "float weatherDensityLod(float footprint){float "
                         "lambda=footprint*(64./14.);return lambda<=.125?3.:"
                         "clamp(log2(lambda),-6.,3.);}"
                       : "float weatherDensityLod(float footprint){return "
                         "clamp(log2(footprint*(64./14.)),-6.,3.);}");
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
std::vector<Pixels> capture(const std::string &root, const Case &test,
                            bool compute) {
  SurfaceOptions options{true, 0, test.route};
  options.weatherCache = false;
  options.weatherCompute = compute;
  options.weatherComputeAuto = false;
  Renderer renderer(root, {}, options);
  if (compute && !renderer.computingWeather())
    return {};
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
    require(glGetError() == GL_NO_ERROR, "LOD reference render GL error");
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
    for (bool compute : {false, true}) {
      bool tested = false, nearSamplesVisible = false;
      for (const auto &test : cases) {
        const auto before = capture(reference.path.string(), test, compute);
        if (before.empty())
          break;
        const auto after = capture(root, test, compute);
        require(before == after,
                "mip-zero shortcut must preserve rendered pixels");
        tested = true;
        if (!nearSamplesVisible)
          nearSamplesVisible =
              before != capture(perturbed.path.string(), test, compute);
      }
      if (tested) {
        require(
            nearSamplesVisible,
            "LOD cases must exercise visible sampling in the mip-zero range");
        std::cout << (compute ? "Compute" : "Fragment")
                  << " cloud LOD: 9 moving frames pixel-identical\n";
      } else {
        std::cout << "Compute unavailable; fragment coverage retained\n";
      }
    }
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
