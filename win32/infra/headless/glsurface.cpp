/*
 * glsurface.cpp:  OpenGL for Direct3D with no window to show it in.  On Linux
 *   one EGL context for the process, desktop OpenGL 3.3 core, on a GPU without
 *   a window system or the default display, surfaceless or on a small pbuffer:
 *   devices render into their own framebuffer objects with it.  libEGL is
 *   loaded at run time, so nothing links against it.  A presented frame is read
 *   back: kept for the test that asks (script.h), and copied onto the window's
 *   surface where it was presented.  On macOS there is no OpenGL without a
 *   window: no surface.
 */

#include "infra/headless/headless_host.h"

#ifndef __APPLE__

#include <algorithm>
#include <cstdio>
#include <dlfcn.h>
#include <cstddef>

namespace w32::headless {

namespace {

typedef void *EGLDisplay;
typedef void *EGLConfig;
typedef void *EGLContext;
typedef void *EGLSurface;
typedef void *EGLDeviceEXT;
typedef int32_t EGLint;
typedef unsigned EGLBoolean;
typedef unsigned EGLenum;

constexpr EGLint EGL_NONE = 0x3038;
constexpr EGLint EGL_ALPHA_SIZE = 0x3021;
constexpr EGLint EGL_BLUE_SIZE = 0x3022;
constexpr EGLint EGL_GREEN_SIZE = 0x3023;
constexpr EGLint EGL_RED_SIZE = 0x3024;
constexpr EGLint EGL_SURFACE_TYPE = 0x3033;
constexpr EGLint EGL_RENDERABLE_TYPE = 0x3040;
constexpr EGLint EGL_HEIGHT = 0x3056;
constexpr EGLint EGL_WIDTH = 0x3057;
constexpr EGLint EGL_PBUFFER_BIT = 0x0001;
constexpr EGLint EGL_OPENGL_BIT = 0x0008;
constexpr EGLenum EGL_OPENGL_API = 0x30A2;
constexpr EGLint EGL_CONTEXT_MAJOR_VERSION = 0x3098;
constexpr EGLint EGL_CONTEXT_MINOR_VERSION = 0x30FB;
constexpr EGLint EGL_CONTEXT_OPENGL_PROFILE_MASK = 0x30FD;
constexpr EGLint EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT = 0x0001;
constexpr EGLenum EGL_PLATFORM_DEVICE_EXT = 0x313F;

struct
{
   void *(*GetProcAddress)(const char *);
   EGLDisplay (*GetDisplay)(void *);
   EGLBoolean (*Initialize)(EGLDisplay, EGLint *, EGLint *);
   EGLBoolean (*BindAPI)(EGLenum);
   EGLBoolean (*ChooseConfig)(EGLDisplay, const EGLint *, EGLConfig *, EGLint, EGLint *);
   EGLContext (*CreateContext)(EGLDisplay, EGLConfig, EGLContext, const EGLint *);
   EGLBoolean (*DestroyContext)(EGLDisplay, EGLContext);
   EGLSurface (*CreatePbufferSurface)(EGLDisplay, EGLConfig, const EGLint *);
   EGLBoolean (*MakeCurrent)(EGLDisplay, EGLSurface, EGLSurface, EGLContext);
   EGLBoolean (*QueryDevicesEXT)(EGLint, EGLDeviceEXT *, EGLint *);
   EGLDisplay (*GetPlatformDisplayEXT)(EGLenum, void *, const EGLint *);
} egl;

// The OpenGL calls that read a presented frame back.
constexpr unsigned GL_TEXTURE_2D = 0x0DE1;
constexpr unsigned GL_BGRA = 0x80E1;
constexpr unsigned GL_UNSIGNED_BYTE = 0x1401;
constexpr unsigned GL_PACK_ALIGNMENT = 0x0D05;
constexpr unsigned GL_TEXTURE_BINDING_2D = 0x8069;
constexpr unsigned GL_PIXEL_PACK_BUFFER = 0x88EB;
constexpr unsigned GL_PIXEL_PACK_BUFFER_BINDING = 0x88ED;

struct
{
   void (*BindTexture)(unsigned, unsigned);
   void (*GetTexImage)(unsigned, int, unsigned, unsigned, void *);
   void (*PixelStorei)(unsigned, int);
   void (*GetIntegerv)(unsigned, int *);
   void (*BindBuffer)(unsigned, unsigned);
} gl;

// The process's context, once made.
struct Context
{
   EGLDisplay display = nullptr;
   EGLContext context = nullptr;
   EGLSurface surface = nullptr;   // a pbuffer, or none where surfaceless works
   bool ok = false;
};

template <class F>
bool Sym(F &f, void *lib, const char *name)
{
   f = reinterpret_cast<F>(dlsym(lib, name));
   return f != nullptr;
}

template <class F>
bool Proc(F &f, const char *name)
{
   f = reinterpret_cast<F>(egl.GetProcAddress(name));
   return f != nullptr;
}

bool TryDisplay(Context *c, EGLDisplay display)
{
   if (display == nullptr || !egl.Initialize(display, nullptr, nullptr))
      return false;
   // clang-format off
   const EGLint config_attribs[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
                                    EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
                                    EGL_NONE};
   // clang-format on
   EGLConfig config = nullptr;
   EGLint n = 0;
   if (!egl.ChooseConfig(display, config_attribs, &config, 1, &n) || n < 1 || !egl.BindAPI(EGL_OPENGL_API))
      return false;
   // clang-format off
   const EGLint context_attribs[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3,
                                     EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
                                     EGL_NONE};
   // clang-format on
   EGLContext context = egl.CreateContext(display, config, nullptr, context_attribs);
   if (context == nullptr)
      return false;
   EGLSurface surface = nullptr;
   if (!egl.MakeCurrent(display, nullptr, nullptr, context))
   {
      const EGLint pbuffer_attribs[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
      surface = egl.CreatePbufferSurface(display, config, pbuffer_attribs);
      if (surface == nullptr || !egl.MakeCurrent(display, surface, surface, context))
      {
         egl.DestroyContext(display, context);
         return false;
      }
   }
   c->display = display;
   c->context = context;
   c->surface = surface;
   return true;
}

bool MakeContext(Context *c)
{
   void *lib = dlopen("libEGL.so.1", RTLD_NOW);
   if (lib == nullptr)
      return false;
   if (!Sym(egl.GetProcAddress, lib, "eglGetProcAddress") || !Sym(egl.GetDisplay, lib, "eglGetDisplay") ||
       !Sym(egl.Initialize, lib, "eglInitialize") || !Sym(egl.BindAPI, lib, "eglBindAPI") ||
       !Sym(egl.ChooseConfig, lib, "eglChooseConfig") || !Sym(egl.CreateContext, lib, "eglCreateContext") ||
       !Sym(egl.DestroyContext, lib, "eglDestroyContext") ||
       !Sym(egl.CreatePbufferSurface, lib, "eglCreatePbufferSurface") || !Sym(egl.MakeCurrent, lib, "eglMakeCurrent"))
      return false;
   Proc(egl.QueryDevicesEXT, "eglQueryDevicesEXT");
   Proc(egl.GetPlatformDisplayEXT, "eglGetPlatformDisplayEXT");

   // A GPU without a window system first; the default display otherwise.
   bool ok = false;
   if (egl.QueryDevicesEXT && egl.GetPlatformDisplayEXT)
   {
      EGLDeviceEXT devices[8];
      EGLint count = 0;
      if (egl.QueryDevicesEXT(8, devices, &count))
         for (EGLint i = 0; i < count && !ok; i++)
            ok = TryDisplay(c, egl.GetPlatformDisplayEXT(EGL_PLATFORM_DEVICE_EXT, devices[i], nullptr));
   }
   if (!ok)
      ok = TryDisplay(c, egl.GetDisplay(nullptr));
   return ok && Proc(gl.BindTexture, "glBindTexture") && Proc(gl.GetTexImage, "glGetTexImage") &&
          Proc(gl.PixelStorei, "glPixelStorei") && Proc(gl.GetIntegerv, "glGetIntegerv") &&
          Proc(gl.BindBuffer, "glBindBuffer");
}

Context &TheContext()
{
   static Context context = [] {
      Context c;
      c.ok = MakeContext(&c);
      if (!c.ok)
         fprintf(stderr, "m59win32: no EGL desktop OpenGL 3.3 core context\n");
      return c;
   }();
   return context;
}

class OffscreenSurface : public host::GLSurface
{
public:
   explicit OffscreenSurface(HeadlessTop *top) : top_(top) {}

   bool MakeCurrent() override
   {
      Context &c = TheContext();
      return egl.MakeCurrent(c.display, c.surface, c.surface, c.context) != 0;
   }

   void Present(unsigned texture, int width, int height, const RECT &dest) override
   {
      if (width <= 0 || height <= 0 || !MakeCurrent())
         return;
      Frame &f = top_->frame;
      f.presents++;
      f.width = width;
      f.height = height;
      f.dest = dest;
      top_->frame_pixels.assign((size_t) width * height, 0);
      f.pixels = top_->frame_pixels.data();
      // Read with the device's state put back as it was: it doesn't hear of this.
      int bound = 0, alignment = 4, pack_buffer = 0;
      gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
      gl.GetIntegerv(GL_PACK_ALIGNMENT, &alignment);
      gl.GetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack_buffer);
      if (pack_buffer)
         gl.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
      gl.BindTexture(GL_TEXTURE_2D, texture);
      gl.PixelStorei(GL_PACK_ALIGNMENT, 4);
      gl.GetTexImage(GL_TEXTURE_2D, 0, GL_BGRA, GL_UNSIGNED_BYTE, top_->frame_pixels.data());
      gl.PixelStorei(GL_PACK_ALIGNMENT, alignment);
      gl.BindTexture(GL_TEXTURE_2D, (unsigned) bound);
      if (pack_buffer)
         gl.BindBuffer(GL_PIXEL_PACK_BUFFER, (unsigned) pack_buffer);

      // Onto the window's surface, stretched to dest, opaque.
      int dw = dest.right - dest.left, dh = dest.bottom - dest.top;
      if (dw <= 0 || dh <= 0)
         return;
      for (int y = std::max(0, (int) dest.top); y < std::min(top_->height, (int) dest.bottom); y++)
      {
         const uint32_t *from = &f.pixels[(size_t) ((y - dest.top) * height / dh) * width];
         uint8_t *to = &top_->pixels[(size_t) y * top_->width * 4];
         for (int x = std::max(0, (int) dest.left); x < std::min(top_->width, (int) dest.right); x++)
         {
            uint32_t p = from[(x - dest.left) * width / dw];
            uint8_t *out = to + (ptrdiff_t) x * 4;
            out[0] = (uint8_t) p;
            out[1] = (uint8_t) (p >> 8);
            out[2] = (uint8_t) (p >> 16);
            out[3] = 0xFF;
         }
      }
   }

   void *GetProcAddress(const char *name) override { return egl.GetProcAddress(name); }

private:
   HeadlessTop *top_;
};

}  // namespace

host::GLSurface *HeadlessHost::GLSurfaceOf(Top *handle)
{
   HeadlessTop *top = Of(handle);
   if (top->gl == nullptr && TheContext().ok)
      top->gl = new OffscreenSurface(top);
   return top->gl;
}

}  // namespace w32::headless

#else

namespace w32::headless {

host::GLSurface *HeadlessHost::GLSurfaceOf(Top *)
{
   return nullptr;
}

}  // namespace w32::headless

#endif

namespace w32::headless {

void DestroyGLSurface(HeadlessTop *top)
{
   delete top->gl;
   top->gl = nullptr;
}

bool GetPresentedFrame(HWND hwnd, Frame *frame)
{
   HeadlessTop *top = TopOf(hwnd);
   if (top == nullptr || top->frame.presents == 0)
      return false;
   *frame = top->frame;
   return true;
}

}  // namespace w32::headless
