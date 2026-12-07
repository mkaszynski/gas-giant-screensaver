#include "headless_context.hpp"
#include "renderer.hpp"
#include "shared_frame.hpp"
#include <algorithm>
#include <iostream>
#include <numeric>
#include <vector>
using namespace observatory;
namespace {
int width = 480, height = 270;
void require(bool ok, const char *reason) {
  if (!ok)
    throw std::runtime_error(reason);
}
struct Target {
  GLuint fbo = 0, texture = 0;
  explicit Target(GLenum format = GL_RGBA8) {
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexStorage2D(GL_TEXTURE_2D, 1, format, width, height);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           texture, 0);
    require(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE,
            "test output framebuffer");
  }
  ~Target() {
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &texture);
  }
  void bind() const { glBindFramebuffer(GL_FRAMEBUFFER, fbo); }
  std::vector<unsigned char> read() const {
    bind();
    std::vector<unsigned char> pixels(width * height * 4);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    return pixels;
  }
};
} // namespace
int main(int argc, char **argv) {
  try {
    if (argc == 4 && std::string(argv[1]) == "--benchmark") {
      width = std::stoi(argv[2]);
      height = std::stoi(argv[3]);
      require(width > 0 && height > 0 && width <= 3840 && height <= 2160,
              "benchmark dimensions");
    }
    HeadlessContext context(width, height);
    SurfaceWorld world(Renderer::defaultDataDirectory() +
                       "/assets/world/moon.ggworld");
    SurfaceOptions options{true};
    options.weatherComposite = true;
    options.weatherEmptyCache = true;
    options.weatherCompute = false;
    options.weatherComputeAuto = false;
    Renderer renderer(Renderer::defaultDataDirectory(), {}, options);
    SharedFrame frame;
    Target reference, a, b;
    auto render = [&] {
      renderer.renderScene(width, height, travelScene(world, 510, 162000), 510,
                           1800, 1, true, true, {1790900000, 1. / 30},
                           1790900000);
    };
    reference.bind();
    render();
    a.bind();
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, 1, 1);
    require(frame.draw("A", width, height, render),
            "first output traces a frame");
    GLint draw = 0, read = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    require(GLuint(draw) == a.fbo && GLuint(read) == a.fbo &&
                glIsEnabled(GL_SCISSOR_TEST),
            "host framebuffer and clipping restored");
    b.bind();
    require(
        !frame.draw("B", width, height,
                    [] { throw std::runtime_error("duplicate scene render"); }),
        "second output copies the existing full-resolution image");
    glDisable(GL_SCISSOR_TEST);
    const auto truth = reference.read();
    require(a.read() == truth && b.read() == truth,
            "both complete monitor images must be bit-identical to direct "
            "rendering");
    require(frame.renders() == 1, "two outputs performed one scene render");
    frame.invalidate();
    a.bind();
    require(frame.draw("A", width, height, render),
            "invalidated frame is rebuilt");
    require(a.read() == truth, "rebuilding preserves every display pixel");
    frame.invalidate();
    bool threw = false;
    try {
      frame.draw("A", width, height, [] { throw std::runtime_error("test"); });
    } catch (const std::runtime_error &) {
      threw = true;
    }
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    require(threw && GLuint(draw) == a.fbo,
            "failed render restores host framebuffer");
    require(frame.draw("A", width, height, render),
            "failed image cannot be reused");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    frame.invalidate();
    require(frame.draw("A", width, height, render),
            "default EGL framebuffer can receive the shared image");
    require(!frame.draw("B", width, height,
                        [] {
                          throw std::runtime_error(
                              "default framebuffer duplicated the scene");
                        }),
            "default framebuffer retains the same sharing behavior");
    std::vector<unsigned char> defaultPixels(width * height * 4);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE,
                 defaultPixels.data());
    require(defaultPixels == truth,
            "default framebuffer preserves every display pixel");
    {
      Target hdr(GL_RGBA16F);
      hdr.bind();
      require(frame.draw("A", width, height, render) &&
                  frame.draw("B", width, height, render),
              "higher-precision targets retain direct rendering");
    }
    {
      Target srgb(GL_SRGB8_ALPHA8);
      srgb.bind();
      require(frame.draw("A", width, height, render) &&
                  frame.draw("B", width, height, render),
              "sRGB targets retain their original rendering semantics");
    }
    if (argc > 1 && std::string(argv[1]) == "--benchmark") {
      for (bool shared : {false, true}) {
        std::vector<double> times;
        for (int i = 0; i < 45; ++i) {
          glFinish();
          const auto start = FrameReuse::Clock::now();
          frame.invalidate();
          a.bind();
          if (shared)
            frame.draw("A", width, height, render);
          else
            render();
          b.bind();
          if (shared)
            frame.draw("B", width, height, render);
          else
            render();
          glFinish();
          if (i >= 5)
            times.push_back(std::chrono::duration<double, std::milli>(
                                FrameReuse::Clock::now() - start)
                                .count());
        }
        std::sort(times.begin(), times.end());
        std::cout << (shared ? "shared" : "separate") << " output pair median "
                  << times[times.size() / 2] << " ms\n";
      }
    }
    require(glGetError() == GL_NO_ERROR, "shared-output GL state");
    std::cout
        << "Shared monitor captures are bit-identical to the full renderer\n";
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
