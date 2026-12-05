/*
 * draw.cpp:  The device drawing: scenes, Clear, DrawPrimitive and
 *   DrawIndexedPrimitive from the streams, and Present, which hands the frame to
 *   the window's surface.
 */

#include "domain/win32.h"
#include "domain/d3d9/d3d9_impl.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace w32::d3d9 {

namespace {

// GL primitive and index count for a Direct3D primitive count.
bool Primitive(D3DPRIMITIVETYPE type, UINT primCount, GLenum *mode, UINT *count)
{
   switch (type)
   {
   // clang-format off
   case D3DPT_POINTLIST:     *mode = GL_POINTS;         *count = primCount; return true;
   case D3DPT_LINELIST:      *mode = GL_LINES;          *count = primCount * 2; return true;
   case D3DPT_LINESTRIP:     *mode = GL_LINE_STRIP;     *count = primCount + 1; return true;
   case D3DPT_TRIANGLELIST:  *mode = GL_TRIANGLES;      *count = primCount * 3; return true;
   case D3DPT_TRIANGLESTRIP: *mode = GL_TRIANGLE_STRIP; *count = primCount + 2; return true;
   case D3DPT_TRIANGLEFAN:   *mode = GL_TRIANGLE_FAN;   *count = primCount + 2; return true;
   default:                  return false;
   // clang-format on
   }
}

}  // namespace

/************************************************************************/
// IDirect3DDevice9: drawing

HRESULT Device::BeginScene()
{
   Begin();
   return D3D_OK;
}

HRESULT Device::EndScene()
{
   return D3D_OK;
}

HRESULT Device::Clear(DWORD count, const D3DRECT *rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
   if (!Begin())
      return D3D_OK;
   GLbitfield mask = 0;
   if (flags & D3DCLEAR_TARGET)
   {
      gl.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
      gl.ClearColor(((color >> 16) & 0xff) / 255.0f, ((color >> 8) & 0xff) / 255.0f, (color & 0xff) / 255.0f,
                    ((color >> 24) & 0xff) / 255.0f);
      mask |= GL_COLOR_BUFFER_BIT;
   }
   if ((flags & D3DCLEAR_ZBUFFER) && depthEnabled)
   {
      gl.DepthMask(GL_TRUE);
      gl.ClearDepth(z);
      mask |= GL_DEPTH_BUFFER_BIT;
   }
   if ((flags & D3DCLEAR_STENCIL) && depthEnabled)
   {
      gl.StencilMask(0xff);
      gl.ClearStencil(stencil);
      mask |= GL_STENCIL_BUFFER_BIT;
   }
   stateDirty = true;   // the masks
   if (mask == 0)
      return D3D_OK;

   // Direct3D clears the viewport, or the given rectangles within it.
   RECT vp = {(LONG) viewport.X, (LONG) viewport.Y, (LONG) (viewport.X + viewport.Width),
              (LONG) (viewport.Y + viewport.Height)};
   auto clearRect = [&](const RECT &r) {
      if (r.left >= r.right || r.top >= r.bottom)
         return;
      bool whole = r.left <= 0 && r.top <= 0 && r.right >= targetWidth && r.bottom >= targetHeight;
      if (whole)
         gl.Disable(GL_SCISSOR_TEST);
      else
      {
         gl.Enable(GL_SCISSOR_TEST);
         gl.Scissor(r.left, r.top, r.right - r.left, r.bottom - r.top);
      }
      gl.Clear(mask);
   };
   if (count == 0 || rects == nullptr)
      clearRect(vp);
   else
      for (DWORD i = 0; i < count; i++)
         clearRect(RECT{std::max(rects[i].x1, vp.left), std::max(rects[i].y1, vp.top), std::min(rects[i].x2, vp.right),
                        std::min(rects[i].y2, vp.bottom)});
   gl.Disable(GL_SCISSOR_TEST);
   return D3D_OK;
}

HRESULT Device::DrawPrimitive(D3DPRIMITIVETYPE type, UINT start, UINT primCount)
{
   GLenum mode;
   UINT count;
   if (!Primitive(type, primCount, &mode, &count) || declaration == nullptr)
      return D3DERR_INVALIDCALL;
   if (primCount == 0 || !Begin())
      return D3D_OK;
   ApplyState();
   ApplyTextures();
   ApplyAttributes();
   UploadVertices(start, start + count - 1);
   gl.DrawArrays(mode, start, count);
   return D3D_OK;
}

HRESULT Device::DrawIndexedPrimitive(D3DPRIMITIVETYPE type, INT baseVertex, UINT, UINT, UINT startIndex, UINT primCount)
{
   GLenum mode;
   UINT count;
   if (!Primitive(type, primCount, &mode, &count) || indices == nullptr || declaration == nullptr)
      return D3DERR_INVALIDCALL;
   bool wide = indices->format == D3DFMT_INDEX32;
   UINT indexSize = wide ? 4 : 2;
   uint64_t firstByte = (uint64_t) startIndex * indexSize;
   uint64_t endByte = firstByte + (uint64_t) count * indexSize;
   if (endByte > indices->store.length)
      return D3DERR_INVALIDCALL;
   if (primCount == 0 || !Begin())
      return D3D_OK;

   ApplyState();
   ApplyTextures();
   ApplyAttributes();

   // The vertices the indices name, from the CPU copy; MinVertexIndex and
   // NumVertices are only hints (the client's are not exact).
   UINT lo = UINT32_MAX, hi = 0;
   const BYTE *p = indices->store.memory.get() + firstByte;
   if (wide)
      for (UINT i = 0; i < count; i++)
      {
         uint32_t v;
         memcpy(&v, p + (size_t) 4 * i, 4);
         lo = std::min(lo, v);
         hi = std::max(hi, v);
      }
   else
      for (UINT i = 0; i < count; i++)
      {
         uint16_t v;
         memcpy(&v, p + (size_t) 2 * i, 2);
         lo = std::min<UINT>(lo, v);
         hi = std::max<UINT>(hi, v);
      }
   int64_t first = std::max<int64_t>(0, (int64_t) baseVertex + lo);
   int64_t last = std::max<int64_t>(0, (int64_t) baseVertex + hi);
   UploadVertices((UINT) first, (UINT) last);
   indices->store.Ensure(gl, (UINT) firstByte, (UINT) endByte);

   gl.DrawElementsBaseVertex(mode, count, wide ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT,
                             reinterpret_cast<const void *>((uintptr_t) firstByte), baseVertex);
   return D3D_OK;
}

/************************************************************************/
// IDirect3DDevice9: presenting

HRESULT Device::Present(const RECT *src, const RECT *dst, HWND override, const RGNDATA *)
{
   if (lost)
      return D3DERR_DEVICELOST;
   if (SurfaceFor(window) != surface)
   {
      lost = true;
      return D3DERR_DEVICELOST;
   }
   host::GLSurface *out = override && override != window ? SurfaceFor(override) : surface;
   if (out == nullptr || !Begin())
      return D3D_OK;

   RECT s = src ? *src : RECT{0, 0, width, height};
   s.left = std::clamp<LONG>(s.left, 0, width);
   s.right = std::clamp<LONG>(s.right, 0, width);
   s.top = std::clamp<LONG>(s.top, 0, height);
   s.bottom = std::clamp<LONG>(s.bottom, 0, height);
   int w = s.right - s.left, h = s.bottom - s.top;
   if (w <= 0 || h <= 0)
      return D3D_OK;
   // Without a destination, the frame keeps its size at the client area's origin.
   RECT d = dst ? *dst : RECT{0, 0, w, h};

   int i = presentIndex;
   presentIndex ^= 1;
   GLuint &tex = presentTextures[i];
   if (tex == 0)
      gl.GenTextures(1, &tex);
   if (presentSize[i][0] != w || presentSize[i][1] != h)
   {
      BindForUpload(tex);
      gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
      presentSize[i][0] = w;
      presentSize[i][1] = h;
   }

   // Equal sizes, so this also resolves a multisampled back buffer.  Rows count
   // from the top in both, so the texture has row 0 at the top.
   gl.BindFramebuffer(GL_READ_FRAMEBUFFER, backFramebuffer);
   gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, presentFramebuffer);
   gl.FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
   gl.BlitFramebuffer(s.left, s.top, s.right, s.bottom, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
   gl.BindFramebuffer(GL_FRAMEBUFFER, currentFramebuffer);
   gl.Flush();

   out->Present(tex, w, h, d);
   // The surface may have used the context; rebind everything on the next call.
   glValid = false;
   return D3D_OK;
}

}  // namespace w32::d3d9
