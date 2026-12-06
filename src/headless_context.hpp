#pragma once
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <sstream>
#include <stdexcept>

namespace observatory {
// An owned pbuffer has a real default framebuffer, but no native window or
// connection to X11/Wayland. Failure never falls back to the user's desktop.
class HeadlessContext {
public:
  HeadlessContext(int width, int height) {
    try {
      display = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA,
                                      EGL_DEFAULT_DISPLAY, nullptr);
      if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr))
        fail("initialize surfaceless EGL");
      if (!eglBindAPI(EGL_OPENGL_ES_API))
        fail("select GLES");
      const EGLint attributes[] = {
          EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE,
          EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
          EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24,
          EGL_STENCIL_SIZE, 8, EGL_NONE};
      EGLConfig config;
      EGLint count = 0;
      if (!eglChooseConfig(display, attributes, &config, 1, &count) || !count)
        fail("select an offscreen GLES framebuffer");
      const EGLint size[] = {EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE};
      surface = eglCreatePbufferSurface(display, config, size);
      if (surface == EGL_NO_SURFACE)
        fail("create an offscreen framebuffer");
      const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
      context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
      if (context == EGL_NO_CONTEXT ||
          !eglMakeCurrent(display, surface, surface, context))
        fail("activate the offscreen GLES context");
    } catch (...) {
      release();
      throw;
    }
  }
  ~HeadlessContext() { release(); }
  HeadlessContext(const HeadlessContext &) = delete;
  HeadlessContext &operator=(const HeadlessContext &) = delete;

private:
  EGLDisplay display = EGL_NO_DISPLAY;
  EGLSurface surface = EGL_NO_SURFACE;
  EGLContext context = EGL_NO_CONTEXT;
  [[noreturn]] static void fail(const char *operation) {
    std::ostringstream message;
    message << "Cannot " << operation << " (EGL 0x" << std::hex
            << eglGetError() << ')';
    throw std::runtime_error(message.str());
  }
  void release() noexcept {
    if (display == EGL_NO_DISPLAY)
      return;
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (context != EGL_NO_CONTEXT)
      eglDestroyContext(display, context);
    if (surface != EGL_NO_SURFACE)
      eglDestroySurface(display, surface);
    eglTerminate(display);
    display = EGL_NO_DISPLAY;
  }
};
} // namespace observatory
