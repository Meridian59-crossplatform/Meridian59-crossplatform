/*
 * gl.cpp:  Loads the OpenGL functions of gl.h from a GLSurface.
 */

#include "domain/win32.h"
#include "domain/host/graphics.h"
#include "domain/d3d9/gl.h"

#include <cstdio>

namespace w32::d3d9 {

bool GL::Load(host::GLSurface *surface)
{
   // NOLINTBEGIN(bugprone-macro-parentheses): ret and params are a function's type, not expressions
#define W32_GL_LOAD(ret, name, params) \
   name = reinterpret_cast<ret(*) params>(surface->GetProcAddress("gl" #name)); \
   if (name == nullptr) \
   { \
      fprintf(stderr, "d3d9: OpenGL function gl%s unavailable\n", #name); \
      return false; \
   }
   W32_GL_FUNCTIONS(W32_GL_LOAD)
#undef W32_GL_LOAD
   // NOLINTEND(bugprone-macro-parentheses)
   return true;
}

}  // namespace w32::d3d9
