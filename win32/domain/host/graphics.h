/*
 * graphics.h:  OpenGL over a top-level window: what Direct3D 9 (domain/d3d9/)
 *   renders with.  The host supplies the context and puts frames on screen over
 *   the window's surface; the domain calls it.
 */

#ifndef W32_DOMAIN_HOST_GRAPHICS_H
#define W32_DOMAIN_HOST_GRAPHICS_H

#include "domain/win32.h"

namespace w32::host {

class Top;

class GLSurface
{
public:
   virtual ~GLSurface() = default;

   // Makes the surface's desktop OpenGL 3.3 core context current on this thread;
   // the device renders into its own framebuffer objects with it.  False if the
   // window is gone or has no such context.
   virtual bool MakeCurrent() = 0;

   // Shows texture (GL_TEXTURE_2D, width x height, row 0 at the top) in dest, in
   // the coordinates of the window's surface; the rest of the surface keeps what
   // GDI drew there.  Returns once the frame is queued, not shown.
   virtual void Present(unsigned texture, int width, int height, const RECT &dest) = 0;

   // Address of an OpenGL function, for the loader.
   virtual void *GetProcAddress(const char *name) = 0;
};

class Graphics
{
public:
   virtual ~Graphics() = default;

   // The window's OpenGL surface, its context made on first use; the host's,
   // valid until DestroyTop.
   virtual GLSurface *GLSurfaceOf(Top *top) = 0;
};

}  // namespace w32::host

#endif
