#define GLFW_INCLUDE_ES3
#include "renderer.hpp"
#include "headless_context.hpp"
#include "native_render_policy.hpp"
#include "weather_profile.hpp"
#include <GLES2/gl2ext.h>
#include <GLFW/glfw3.h>
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <thread>
namespace observatory {
GLuint weatherProfileQueries[weatherProfileNames.size()]{};
}
int main(int argc, char **argv) {
  observatory::configureNativeRenderPolicy();
  using namespace observatory;
  try {
    const bool headless = argc > 1 && std::string(argv[1]) == "--headless";
    if (headless) {
      --argc;
      ++argv;
    }
    const std::string data =
        argc > 1 ? argv[1] : Renderer::defaultDataDirectory();
    const int width = argc > 2 ? std::stoi(argv[2]) : 1920;
    const int height = argc > 3 ? std::stoi(argv[3]) : 1080;
    const int count = argc > 4 ? std::stoi(argv[4]) : 120;
    const double sky = argc > 5 ? std::stod(argv[5]) : 1740;
    const double route = argc > 6 ? std::stod(argv[6]) : 5600.390625;
    const double clock = argc > 7 ? std::stod(argv[7]) : 1790900000.;
    const double step = argc > 8 ? std::stod(argv[8]) : 0.;
    const int cache = argc > 9 ? std::stoi(argv[9]) : 1;
    const int compute = argc > 10 ? std::stoi(argv[10]) : 2;
    if (argc > 11 || compute < 0 || compute > 2 || cache < 0 || cache > 1 || width < 1 || height < 1 ||
        width > 16384 || height > 16384 || count < 1 || count > 10000 ||
        !std::isfinite(sky) || !std::isfinite(route) || !std::isfinite(clock) ||
        !std::isfinite(step) || step < 0 || step > 60)
      throw std::runtime_error("Usage: weather-benchmark [--headless] [data width height "
                               "frames sky route weather step cache compute]");
    std::unique_ptr<HeadlessContext> offscreen;
    GLFWwindow *window = nullptr;
    if (headless) {
      offscreen = std::make_unique<HeadlessContext>(width, height);
    } else {
      if (!glfwInit())
        throw std::runtime_error("GLFW initialization failed");
      glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
      glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
      glfwWindowHint(GLFW_CONTEXT_CREATION_API, GLFW_EGL_CONTEXT_API);
      glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
      window = glfwCreateWindow(width, height, "Weather benchmark", nullptr, nullptr);
      if (!window)
        throw std::runtime_error("GLES context unavailable");
      glfwMakeContextCurrent(window);
      glfwSwapInterval(0);
    }
    bool timer = false;
    GLint extensions = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &extensions);
    for (GLint i = 0; i < extensions; ++i)
      timer |= std::string(reinterpret_cast<const char *>(
                   glGetStringi(GL_EXTENSIONS, i))) == "GL_EXT_disjoint_timer_query";
    if (!timer)
      throw std::runtime_error("GPU elapsed queries unavailable");
    glGenQueries(weatherProfileNames.size(), weatherProfileQueries);
    std::cerr << "Renderer: " << glGetString(GL_RENDERER) << '\n';
    std::cout << "frame,scene_seconds,render_ms";
    for (auto name : weatherProfileNames)
      std::cout << ',' << name << "_ms";
    std::cout << ",mesh_revision,shadow_revision,upload_bytes,mesh_build_pending,"
                 "mesh_builds_started\n" << std::setprecision(12);
    glViewport(0, 0, width, height);
    {
      SurfaceWorld world(data + "/assets/world/moon.ggworld");
      SurfaceOptions options{true, 0, route};
      options.weatherCache = cache;
      options.weatherComposite =
          std::getenv("OBSERVATORY_FUSED_WEATHER") != nullptr;
      options.weatherEmptyCache =
          std::getenv("OBSERVATORY_EMPTY_WEATHER") != nullptr;
      options.weatherCompute = compute != 0;
      options.weatherComputeAuto = compute == 2;
      Renderer renderer(data, {}, options);
      for (int frame = -30; frame < count; ++frame) {
        const double elapsed = std::max(frame, 0) * step;
        const auto scene = travelScene(world, sky + elapsed, route + elapsed);
        using Clock = std::chrono::steady_clock;
        const auto start = Clock::now();
        renderer.renderScene(width, height, scene, sky + elapsed, 1800, 1, true,
                             true, {clock + elapsed, 1. / 30}, clock + elapsed);
        glFinish();
        const double total =
            std::chrono::duration<double, std::milli>(Clock::now() - start)
                .count();
        GLint disjoint = 0;
        glGetIntegerv(GL_GPU_DISJOINT_EXT, &disjoint);
        if (disjoint)
          throw std::runtime_error("Disjoint GPU clock; rerun benchmark");
        if (frame >= 0)
          std::cout << frame << ',' << sky + elapsed << ',' << total;
        for (size_t stage = 0; stage < weatherProfileNames.size(); ++stage) {
          GLuint ns = 0;
          glGetQueryObjectuiv(weatherProfileQueries[stage], GL_QUERY_RESULT,
                              &ns);
          if (frame >= 0)
            std::cout << ',' << ns / 1.e6;
        }
        if (frame >= 0)
          std::cout << ',' << renderer.surfaceMeshRevision() << ','
                    << renderer.surfaceShadowRevision() << ','
                    << renderer.surfaceUploadBytes() << ','
                    << renderer.surfaceBuildPending() << ','
                    << renderer.surfaceBuildsStarted() << '\n';
        if (glGetError() != GL_NO_ERROR)
          throw std::runtime_error("GPU profiling error");
        std::this_thread::sleep_until(start + std::chrono::microseconds(33333));
      }
    }
    glDeleteQueries(weatherProfileNames.size(), weatherProfileQueries);
    if (window)
      glfwDestroyWindow(window);
    glfwTerminate();
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
