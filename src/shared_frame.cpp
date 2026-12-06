#include "shared_frame.hpp"
#include <stdexcept>

namespace observatory {
namespace {
bool displayColorTarget(GLint framebuffer) {
  // Only copy between linear eight-bit display targets. Higher-precision,
  // sRGB or multiple-target hosts retain direct rendering rather than passing
  // their result through an intermediate format with different semantics.
  const GLenum attachment = framebuffer ? GL_COLOR_ATTACHMENT0 : GL_BACK;
  GLint encoding = 0, component = 0;
  glGetFramebufferAttachmentParameteriv(
      GL_DRAW_FRAMEBUFFER, attachment, GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING,
      &encoding);
  glGetFramebufferAttachmentParameteriv(
      GL_DRAW_FRAMEBUFFER, attachment, GL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE,
      &component);
  if (encoding != GL_LINEAR || component != GL_UNSIGNED_NORMALIZED)
    return false;
  for (auto channel : {GL_FRAMEBUFFER_ATTACHMENT_RED_SIZE,
                       GL_FRAMEBUFFER_ATTACHMENT_GREEN_SIZE,
                       GL_FRAMEBUFFER_ATTACHMENT_BLUE_SIZE}) {
    GLint bits = 0;
    glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, attachment,
                                          channel, &bits);
    if (bits != 8)
      return false;
  }
  GLint maximum = 0;
  glGetIntegerv(GL_MAX_DRAW_BUFFERS, &maximum);
  for (GLint i = 1; i < maximum; ++i) {
    GLint buffer = 0;
    glGetIntegerv(GL_DRAW_BUFFER0 + i, &buffer);
    if (buffer != GL_NONE)
      return false;
  }
  return true;
}
struct SavedFrameState {
  GLint read = 0, draw = 0, texture = 0;
  GLboolean scissor = false;
  SavedFrameState() {
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    scissor = glIsEnabled(GL_SCISSOR_TEST);
  }
  ~SavedFrameState() {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
    glBindTexture(GL_TEXTURE_2D, texture);
    if (scissor)
      glEnable(GL_SCISSOR_TEST);
    else
      glDisable(GL_SCISSOR_TEST);
  }
};
} // namespace
SharedFrame::~SharedFrame() {
  glDeleteFramebuffers(1, &framebuffer);
  glDeleteTextures(1, &texture);
}
void SharedFrame::resize(int w, int h) {
  if (width == w && height == h)
    return;
  if (w <= 0 || h <= 0)
    throw std::invalid_argument("Invalid shared frame dimensions");
  reuse.invalidate();
  glDeleteFramebuffers(1, &framebuffer);
  glDeleteTextures(1, &texture);
  glGenTextures(1, &texture);
  glBindTexture(GL_TEXTURE_2D, texture);
  glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glGenFramebuffers(1, &framebuffer);
  glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                         texture, 0);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    throw std::runtime_error("Shared scene framebuffer unavailable");
  width = w;
  height = h;
}
bool SharedFrame::draw(const std::string &output, int w, int h,
                       const std::function<void()> &render) {
  const SavedFrameState saved;
  if (!displayColorTarget(saved.draw)) {
    reuse.invalidate();
    render();
    ++renderCount;
    return true;
  }
  resize(w, h);
  const auto start = FrameReuse::Clock::now();
  const bool fresh = reuse.needsRender(output, start);
  if (fresh) {
    reuse.invalidate();
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    render();
    ++renderCount;
  }
  glDisable(GL_SCISSOR_TEST);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, saved.draw);
  glBlitFramebuffer(0, 0, width, height, 0, 0, width, height,
                    GL_COLOR_BUFFER_BIT, GL_NEAREST);
  if (fresh)
    reuse.produced(start, FrameReuse::Clock::now());
  reuse.consumed(output);
  return fresh;
}
} // namespace observatory
