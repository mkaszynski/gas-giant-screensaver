#pragma once
#include "frame_reuse.hpp"
#include <GLES3/gl3.h>
#include <functional>

namespace observatory {
// One final display-color image per matching scene/context. Authentication and
// monitor-specific controls are drawn by the host after this opaque image.
class SharedFrame {
public:
  explicit SharedFrame(int fps = 30) : reuse(fps) {}
  ~SharedFrame();
  SharedFrame(const SharedFrame &) = delete;
  bool draw(const std::string &output, int width, int height,
            const std::function<void()> &render);
  void invalidate() { reuse.invalidate(); }
  size_t renders() const { return renderCount; }

private:
  FrameReuse reuse;
  GLuint framebuffer = 0, texture = 0;
  int width = 0, height = 0;
  size_t renderCount = 0;
  void resize(int, int);
};
} // namespace observatory
