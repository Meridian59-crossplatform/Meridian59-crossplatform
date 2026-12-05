/*
 * glsurface.cpp:  OpenGL for Direct3D on GTK 4.  Each top-level window that
 *   renders gets a GtkGLArea over its GDI surface, placed where frames are
 *   presented and transparent to input.  Devices render into their own
 *   framebuffer objects with the area's context; the area draws the latest
 *   presented texture when GTK paints it.
 */

#include "infra/gtk/gtk_backend.h"

#include "domain/host/events.h"

#include <epoxy/gl.h>

#include <dlfcn.h>

namespace w32::gtk {

class GLView
{
public:
   Top *top;
   GtkWidget *area = nullptr;
   bool failed = false;
   GLuint texture = 0;                 // the latest presented frame, in the area's context
   int texture_width = 0, texture_height = 0;
   GLuint program = 0, vao = 0;
   gulong after_paint = 0;
   guint drawn_over = 0;  // the timeout that hides the area after GDI drew over it
};

namespace {

// How long a frame may take to follow GDI's drawing and still cover it: longer
// than a program takes to reset its device after its window was resized.
const guint kDrawnOverMs = 250;

gboolean HideDrawnOver(gpointer data)
{
   auto *v = static_cast<GLView *>(data);
   v->drawn_over = 0;
   gtk_widget_set_visible(v->area, FALSE);
   return G_SOURCE_REMOVE;
}

void *(*egl_get_proc_address)(const char *) = nullptr;

const char *const vertex_shader = R"(#version 330 core
out vec2 uv;
void main()
{
   // A strip over the viewport; row 0 of the texture at the top.
   vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1);
   uv = vec2(p.x, 1.0 - p.y);
   gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

const char *const fragment_shader = R"(#version 330 core
in vec2 uv;
out vec4 color;
uniform sampler2D frame;
void main()
{
   color = vec4(texture(frame, uv).rgb, 1.0);
}
)";

GLuint Compile(GLenum type, const char *source)
{
   GLuint s = glCreateShader(type);
   glShaderSource(s, 1, &source, nullptr);
   glCompileShader(s);
   GLint ok = 0;
   glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
   if (!ok)
   {
      char log[512];
      glGetShaderInfoLog(s, sizeof(log), nullptr, log);
      fprintf(stderr, "m59win32: GL shader: %s\n", log);
   }
   return s;
}

GdkGLContext *OnCreateContext(GtkGLArea *area, gpointer)
{
   GdkSurface *surface = gtk_native_get_surface(gtk_widget_get_native(GTK_WIDGET(area)));
   GError *error = nullptr;
   GdkGLContext *context = gdk_surface_create_gl_context(surface, &error);
   if (context == nullptr)
   {
      fprintf(stderr, "m59win32: no GL context: %s\n", error ? error->message : "?");
      g_clear_error(&error);
      return nullptr;
   }
   // Desktop OpenGL 3.3 core, what the Direct3D device is written for.
   gdk_gl_context_set_allowed_apis(context, GDK_GL_API_GL);
   gdk_gl_context_set_required_version(context, 3, 3);
   gdk_gl_context_set_forward_compatible(context, TRUE);
   if (!gdk_gl_context_realize(context, &error))
   {
      fprintf(stderr, "m59win32: GL 3.3 core unavailable: %s\n", error ? error->message : "?");
      g_clear_error(&error);
      g_object_unref(context);
      return nullptr;
   }
   return context;
}

gboolean OnRender(GtkGLArea *area, GdkGLContext *, gpointer data)
{
   auto *v = static_cast<GLView *>(data);
   int scale = gtk_widget_get_scale_factor(GTK_WIDGET(area));
   glViewport(0, 0, gtk_widget_get_width(GTK_WIDGET(area)) * scale, gtk_widget_get_height(GTK_WIDGET(area)) * scale);
   glDisable(GL_DEPTH_TEST);
   glDisable(GL_STENCIL_TEST);
   glDisable(GL_CULL_FACE);
   glDisable(GL_BLEND);
   glDisable(GL_SCISSOR_TEST);
   glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
   if (v->texture == 0)
   {
      glClearColor(0, 0, 0, 1);
      glClear(GL_COLOR_BUFFER_BIT);
   }
   else
   {
      if (v->program == 0)
      {
         v->program = glCreateProgram();
         glAttachShader(v->program, Compile(GL_VERTEX_SHADER, vertex_shader));
         glAttachShader(v->program, Compile(GL_FRAGMENT_SHADER, fragment_shader));
         glLinkProgram(v->program);
         glGenVertexArrays(1, &v->vao);
      }
      glUseProgram(v->program);
      glBindVertexArray(v->vao);
      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D, v->texture);
      glUniform1i(glGetUniformLocation(v->program, "frame"), 0);
      glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
   }
   // The device's state in this context is no longer what it set.
   events::GLStateChanged();
   return TRUE;
}

// GTK's renderer makes its own context current when it paints a frame.
void OnAfterPaint(GdkFrameClock *, gpointer)
{
   events::GLStateChanged();
}

class AreaSurface : public host::GLSurface
{
public:
   explicit AreaSurface(Top *top) : top_(top) {}

   bool MakeCurrent() override
   {
      GLView *v = View();
      if (v == nullptr)
         return false;
      gtk_gl_area_make_current(GTK_GL_AREA(v->area));
      if (gtk_gl_area_get_error(GTK_GL_AREA(v->area)) != nullptr)
      {
         v->failed = true;
         return false;
      }
      return true;
   }

   void Present(unsigned texture, int width, int height, const RECT &dest) override
   {
      GLView *v = View();
      if (v == nullptr)
         return;
      // The area sits on the surface, in its coordinates.
      int x = dest.left, y = dest.top;
      int w = dest.right - dest.left, h = dest.bottom - dest.top;
      if (gtk_widget_get_margin_start(v->area) != x || gtk_widget_get_margin_top(v->area) != y)
      {
         gtk_widget_set_margin_start(v->area, x);
         gtk_widget_set_margin_top(v->area, y);
      }
      int rw, rh;
      gtk_widget_get_size_request(v->area, &rw, &rh);
      if (rw != w || rh != h)
         gtk_widget_set_size_request(v->area, w, h);
      v->texture = texture;
      v->texture_width = width;
      v->texture_height = height;
      if (v->drawn_over != 0)
      {
         g_source_remove(v->drawn_over);
         v->drawn_over = 0;
      }
      gtk_widget_set_visible(v->area, TRUE);
      gtk_gl_area_queue_render(GTK_GL_AREA(v->area));
   }

   void *GetProcAddress(const char *name) override
   {
      // GDK's contexts are EGL's (Wayland, and X11 since GTK 4.14), with every
      // function available through eglGetProcAddress; epoxy loaded libEGL locally.
      if (egl_get_proc_address == nullptr)
      {
         void *egl = dlopen("libEGL.so.1", RTLD_NOW | RTLD_NOLOAD);
         if (egl == nullptr)
            egl = dlopen("libEGL.so.1", RTLD_NOW);
         if (egl)
            egl_get_proc_address = (void *(*) (const char *) ) dlsym(egl, "eglGetProcAddress");
      }
      void *p = egl_get_proc_address ? egl_get_proc_address(name) : nullptr;
      if (p == nullptr)
         p = dlsym(RTLD_DEFAULT, name);
      return p;
   }

private:
   // The window's view, made (and realized, for its context) on first use;
   // nullptr if GL failed.
   GLView *View()
   {
      Top *top = top_;
      if (top->gl == nullptr)
      {
         auto *v = new GLView{top};
         v->area = gtk_gl_area_new();
         gtk_gl_area_set_auto_render(GTK_GL_AREA(v->area), FALSE);
         gtk_gl_area_set_has_depth_buffer(GTK_GL_AREA(v->area), FALSE);
         gtk_widget_set_can_target(v->area, FALSE);
         gtk_widget_set_focusable(v->area, FALSE);
         gtk_widget_set_halign(v->area, GTK_ALIGN_START);
         gtk_widget_set_valign(v->area, GTK_ALIGN_START);
         gtk_widget_set_visible(v->area, FALSE);
         g_signal_connect(v->area, "create-context", G_CALLBACK(OnCreateContext), v);
         g_signal_connect(v->area, "render", G_CALLBACK(OnRender), v);
         gtk_overlay_add_overlay(GTK_OVERLAY(top->overlay), v->area);
         top->gl = v;
      }
      GLView *v = top->gl;
      if (v->failed)
         return nullptr;
      if (!gtk_widget_get_realized(v->area))
      {
         // The context comes with realizing, which needs the window's surface.
         gtk_widget_realize(top->window);
         gtk_widget_realize(v->area);
         if (GdkFrameClock *clock = gtk_widget_get_frame_clock(top->window); clock && v->after_paint == 0)
            v->after_paint = g_signal_connect(clock, "after-paint", G_CALLBACK(OnAfterPaint), nullptr);
      }
      if (gtk_gl_area_get_context(GTK_GL_AREA(v->area)) == nullptr)
      {
         v->failed = true;
         return nullptr;
      }
      return v;
   }

   Top *top_;
};

}  // namespace

host::GLSurface *GtkHost::GLSurfaceOf(Top *top)
{
   if (top->gl_surface == nullptr)
      top->gl_surface = new AreaSurface(top);
   return top->gl_surface;
}

void GLViewDrawnOver(Top *top, const cairo_rectangle_int_t &r)
{
   GLView *v = top->gl;
   if (v == nullptr || !gtk_widget_get_visible(v->area) || v->drawn_over != 0)
      return;
   int x = gtk_widget_get_margin_start(v->area), y = gtk_widget_get_margin_top(v->area), w, h;
   gtk_widget_get_size_request(v->area, &w, &h);
   if (r.x >= x + w || r.y >= y + h || r.x + r.width <= x || r.y + r.height <= y)
      return;
   v->drawn_over = g_timeout_add(kDrawnOverMs, HideDrawnOver, v);
}

void DestroyGLView(Top *top)
{
   delete top->gl_surface;
   top->gl_surface = nullptr;
   if (top->gl)
   {
      if (top->gl->after_paint)
         if (GdkFrameClock *clock = gtk_widget_get_frame_clock(top->window))
            g_signal_handler_disconnect(clock, top->gl->after_paint);
      if (top->gl->drawn_over != 0)
         g_source_remove(top->gl->drawn_over);
      delete top->gl;
      top->gl = nullptr;
   }
}

}  // namespace w32::gtk
