/*
 * device.cpp:  IDirect3DDevice9 on OpenGL 3.3 core: the device made and torn
 *   down, the objects it tracks, its swap chain, render targets and resources.
 *
 * The device renders with the window's GLSurface context into a back buffer
 * FBO.  One shader program (shaders.cpp) emulates the fixed-function pipeline
 * the client uses: three transforms, two texture stages, alpha test, linear W
 * fog and depth bias.  Every target is drawn with clip-space y negated, which
 * leaves row 0 of each target at the top as in Direct3D (culling winding is
 * inverted to match); Present (draw.cpp) copies the presented part of the frame
 * into a texture and hands it to the surface.  The state Direct3D keeps and its
 * application to OpenGL are in state.cpp.
 */

#include "domain/win32.h"
#include "domain/d3d9/d3d9_impl.h"
#include "domain/d3d9/d3d9.h"
#include "domain/host/events.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace w32::d3d9 {

namespace {

Device *gDevices = nullptr;

DWORD AsDword(float f)
{
   DWORD d;
   memcpy(&d, &f, sizeof(d));
   return d;
}

}  // namespace

void Identity(D3DMATRIX *m)
{
   memset(m, 0, sizeof(*m));
   m->_11 = m->_22 = m->_33 = m->_44 = 1.0f;
}

void InvalidateGLState()
{
   for (Device *d = gDevices; d != nullptr; d = d->nextDevice)
      d->glValid = false;
}

void SurfaceGone(host::GLSurface *surface)
{
   for (Device *d = gDevices; d != nullptr; d = d->nextDevice)
      d->SurfaceGone(surface);
}

}  // namespace w32::d3d9

void w32::events::GLStateChanged()
{
   w32::d3d9::InvalidateGLState();
}

namespace w32::d3d9 {

/************************************************************************/
// Creation and teardown

Device *Device::Create(Direct3D9 *d3d, HWND window, HWND focus, DWORD flags, const D3DPRESENT_PARAMETERS &params)
{
   auto *device = new Device;
   if (!device->Init(d3d, window, focus, flags, params))
   {
      delete device;
      return nullptr;
   }
   return device;
}

bool Device::Init(Direct3D9 *d3dIn, HWND windowIn, HWND focus, DWORD flags, const D3DPRESENT_PARAMETERS &params)
{
   d3d = d3dIn;
   d3d->AddRef();
   window = windowIn;
   focusWindow = focus;
   behaviorFlags = flags;
   nextDevice = gDevices;
   gDevices = this;

   width = params.BackBufferWidth;
   height = params.BackBufferHeight;
   if (width <= 0 || height <= 0)
   {
      fprintf(stderr, "d3d9: a back buffer size is required\n");
      return false;
   }

   surface = SurfaceFor(window);
   if (surface == nullptr)
   {
      fprintf(stderr, "d3d9: the window has no OpenGL surface\n");
      return false;
   }
   if (!surface->MakeCurrent())
   {
      fprintf(stderr, "d3d9: could not make the OpenGL context current\n");
      surface = nullptr;
      return false;
   }
   if (!gl.Load(surface))
   {
      surface = nullptr;
      return false;
   }

   GLint major = 0, minor = 0;
   gl.GetIntegerv(GL_MAJOR_VERSION, &major);
   gl.GetIntegerv(GL_MINOR_VERSION, &minor);
   if (major * 10 + minor < 33)
   {
      fprintf(stderr, "d3d9: OpenGL %d.%d; 3.3 core is required\n", major, minor);
      surface = nullptr;
      return false;
   }

   gl.GetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTextureSize);
   GLint numExtensions = 0;
   gl.GetIntegerv(GL_NUM_EXTENSIONS, &numExtensions);
   for (GLint i = 0; i < numExtensions; i++)
   {
      auto *name = reinterpret_cast<const char *>(gl.GetStringi(GL_EXTENSIONS, i));
      if (name &&
          (!strcmp(name, "GL_EXT_texture_filter_anisotropic") || !strcmp(name, "GL_ARB_texture_filter_anisotropic")))
         gl.GetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &maxAnisotropy);
   }
   if (auto *s = reinterpret_cast<const char *>(gl.GetString(GL_RENDERER)))
      snprintf(d3d->renderer, sizeof(d3d->renderer), "%s", s);
   if (auto *s = reinterpret_cast<const char *>(gl.GetString(GL_VENDOR)))
      snprintf(d3d->vendor, sizeof(d3d->vendor), "%s", s);

   GLint maxSamples = 0;
   gl.GetIntegerv(GL_MAX_SAMPLES, &maxSamples);
   samples = params.MultiSampleType >= D3DMULTISAMPLE_2_SAMPLES ? (int) params.MultiSampleType : 0;
   samples = std::min(samples, (int) maxSamples);
   if (samples < 2)
      samples = 0;

   if (!CreateProgram())
   {
      surface = nullptr;
      return false;
   }
   gl.GenVertexArrays(1, &vao);
   gl.GenSamplers(NUM_STAGES, samplers);
   // Texture 0 is incomplete, and macOS's GL warns of every sampler left on it.
   const GLubyte white[4] = {255, 255, 255, 255};
   gl.GenTextures(1, &whiteTexture);
   BindForUpload(whiteTexture);
   gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);

   // Direct3D 9 defaults.
   DWORD *rs = renderState;
   rs[D3DRS_ZENABLE] = params.EnableAutoDepthStencil ? D3DZB_TRUE : D3DZB_FALSE;
   rs[D3DRS_FILLMODE] = D3DFILL_SOLID;
   rs[D3DRS_SHADEMODE] = D3DSHADE_GOURAUD;
   rs[D3DRS_ZWRITEENABLE] = TRUE;
   rs[D3DRS_LASTPIXEL] = TRUE;
   rs[D3DRS_SRCBLEND] = D3DBLEND_ONE;
   rs[D3DRS_DESTBLEND] = D3DBLEND_ZERO;
   rs[D3DRS_CULLMODE] = D3DCULL_CCW;
   rs[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
   rs[D3DRS_ALPHAFUNC] = D3DCMP_ALWAYS;
   rs[D3DRS_FOGEND] = AsDword(1.0f);
   rs[D3DRS_FOGDENSITY] = AsDword(1.0f);
   rs[D3DRS_STENCILFAIL] = D3DSTENCILOP_KEEP;
   rs[D3DRS_STENCILZFAIL] = D3DSTENCILOP_KEEP;
   rs[D3DRS_STENCILPASS] = D3DSTENCILOP_KEEP;
   rs[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
   rs[D3DRS_STENCILMASK] = 0xffffffff;
   rs[D3DRS_STENCILWRITEMASK] = 0xffffffff;
   rs[D3DRS_CLIPPING] = TRUE;
   rs[D3DRS_LIGHTING] = TRUE;
   rs[D3DRS_COLORVERTEX] = TRUE;
   rs[D3DRS_MULTISAMPLEANTIALIAS] = TRUE;
   rs[D3DRS_MULTISAMPLEMASK] = 0xffffffff;
   rs[D3DRS_COLORWRITEENABLE] = 0xf;
   rs[D3DRS_BLENDOP] = D3DBLENDOP_ADD;
   for (int i = 0; i < 8; i++)
   {
      DWORD *v = stage[i].value;
      v[D3DTSS_COLOROP] = i == 0 ? D3DTOP_MODULATE : D3DTOP_DISABLE;
      v[D3DTSS_COLORARG1] = D3DTA_TEXTURE;
      v[D3DTSS_COLORARG2] = D3DTA_CURRENT;
      v[D3DTSS_ALPHAOP] = i == 0 ? D3DTOP_SELECTARG1 : D3DTOP_DISABLE;
      v[D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
      v[D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
      v[D3DTSS_TEXCOORDINDEX] = i;
   }
   Identity(&world);
   Identity(&view);
   Identity(&proj);
   depthEnabled = params.EnableAutoDepthStencil != FALSE;

   CreateBackBuffer();
   currentTarget = &backSurface;
   currentFramebuffer = backFramebuffer;
   targetWidth = width;
   targetHeight = height;
   viewport = {0, 0, (DWORD) width, (DWORD) height, 0.0f, 1.0f};
   backSurface.owner = depthSurface.owner = this;

   glValid = false;
   return Begin();
}

void Device::CreateBackBuffer()
{
   gl.GenFramebuffers(1, &backFramebuffer);
   gl.BindFramebuffer(GL_FRAMEBUFFER, backFramebuffer);

   gl.GenRenderbuffers(1, &backColor);
   gl.BindRenderbuffer(GL_RENDERBUFFER, backColor);
   if (samples)
      gl.RenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, width, height);
   else
      gl.RenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, width, height);
   gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, backColor);

   gl.GenRenderbuffers(1, &backDepth);
   gl.BindRenderbuffer(GL_RENDERBUFFER, backDepth);
   if (samples)
      gl.RenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH24_STENCIL8, width, height);
   else
      gl.RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
   gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, backDepth);

   if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
      fprintf(stderr, "d3d9: back buffer incomplete\n");

   gl.GenFramebuffers(1, &presentFramebuffer);
}

Device::~Device()
{
   bool current = surface != nullptr && !lost && surface->MakeCurrent();
   while (resources != nullptr)
   {
      Tracked *t = resources;
      Untrack(t);
      if (current)
         t->Orphan();
      else
         t->device = nullptr;
   }
   if (current)
   {
      gl.DeleteFramebuffers(1, &backFramebuffer);
      gl.DeleteFramebuffers(1, &presentFramebuffer);
      gl.DeleteRenderbuffers(1, &backColor);
      gl.DeleteRenderbuffers(1, &backDepth);
      gl.DeleteTextures(2, presentTextures);
      gl.DeleteSamplers(NUM_STAGES, samplers);
      gl.DeleteTextures(1, &whiteTexture);
      gl.DeleteVertexArrays(1, &vao);
      gl.DeleteProgram(program);
   }
   for (Device **p = &gDevices; *p != nullptr; p = &(*p)->nextDevice)
      if (*p == this)
      {
         *p = nextDevice;
         break;
      }
   if (d3d != nullptr)
      d3d->Release();
}

bool Device::HasInterface(REFIID riid)
{
   return SameIID(riid, kIID_IDirect3DDevice9);
}

void Device::Destroy()
{
   delete this;
}

void Device::Track(Tracked *t)
{
   t->device = this;
   t->prev = nullptr;
   t->next = resources;
   if (resources != nullptr)
      resources->prev = t;
   resources = t;
}

void Device::Untrack(Tracked *t)
{
   if (t->prev != nullptr)
      t->prev->next = t->next;
   else if (resources == t)
      resources = t->next;
   if (t->next != nullptr)
      t->next->prev = t->prev;
   t->prev = t->next = nullptr;
}

void Device::Unbind(Texture *t)
{
   for (auto &bound : texture)
      if (bound == t)
      {
         bound = nullptr;
         texturesDirty = true;
      }
   if (currentTarget == &t->level0)
      SetRenderTarget(0, &backSurface);
}

void Device::Unbind(VertexBuffer *b)
{
   for (Stream &s : streams)
      if (s.buffer == b)
      {
         s.buffer = nullptr;
         attributesDirty = true;
      }
}

void Device::Unbind(IndexBuffer *b)
{
   if (indices == b)
   {
      indices = nullptr;
      attributesDirty = true;
   }
}

void Device::Unbind(VertexDeclaration *d)
{
   if (declaration == d)
   {
      declaration = nullptr;
      attributesDirty = true;
   }
}

void Device::SurfaceGone(host::GLSurface *gone)
{
   if (surface != gone)
      return;
   lost = true;
   surface = nullptr;
}

/************************************************************************/
// IDirect3DDevice9: device, swap chain, resources

HRESULT Device::TestCooperativeLevel()
{
   // A lost device (its window's surface went away or was replaced) is reset
   // by creating a new one; the client does that on D3DERR_DEVICENOTRESET.
   return lost ? D3DERR_DEVICENOTRESET : D3D_OK;
}

UINT Device::GetAvailableTextureMem()
{
   // GL does not report it portably; budget the caches as for a 1 GB card.
   return 1024u * 1024u * 1024u;
}

HRESULT Device::GetDirect3D(IDirect3D9 **out)
{
   if (out == nullptr)
      return D3DERR_INVALIDCALL;
   d3d->AddRef();
   *out = d3d;
   return D3D_OK;
}

HRESULT Device::GetDeviceCaps(D3DCAPS9 *caps)
{
   if (caps == nullptr)
      return D3DERR_INVALIDCALL;
   FillCaps(caps, maxTextureSize, maxAnisotropy);
   return D3D_OK;
}

HRESULT Device::GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS *params)
{
   if (params == nullptr)
      return D3DERR_INVALIDCALL;
   params->AdapterOrdinal = 0;
   params->DeviceType = D3DDEVTYPE_HAL;
   params->hFocusWindow = focusWindow;
   params->BehaviorFlags = behaviorFlags;
   return D3D_OK;
}

HRESULT Device::GetBackBuffer(UINT swapChain, UINT index, D3DBACKBUFFER_TYPE type, IDirect3DSurface9 **out)
{
   if (out == nullptr || swapChain != 0 || index != 0 || type != D3DBACKBUFFER_TYPE_MONO)
      return D3DERR_INVALIDCALL;
   backSurface.AddRef();
   *out = &backSurface;
   return D3D_OK;
}

HRESULT Device::CreateTexture(UINT w, UINT h, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                              IDirect3DTexture9 **out, HANDLE *shared)
{
   if (out == nullptr)
      return D3DERR_INVALIDCALL;
   *out = nullptr;
   PixelFormat f;
   if (w == 0 || h == 0 || shared != nullptr || levels > 1 || !LookupFormat(format, &f) || w > (UINT) maxTextureSize ||
       h > (UINT) maxTextureSize)
      return D3DERR_INVALIDCALL;
   bool target = (usage & D3DUSAGE_RENDERTARGET) != 0;
   if (target && (pool != D3DPOOL_DEFAULT || (format != D3DFMT_A8R8G8B8 && format != D3DFMT_X8R8G8B8)))
      return D3DERR_INVALIDCALL;
   if (pool != D3DPOOL_SYSTEMMEM && !Begin())
      return D3DERR_DEVICELOST;

   auto *t = new Texture;
   t->width = w;
   t->height = h;
   t->format = format;
   t->usage = usage;
   t->pool = pool;
   Track(t);

   if (pool != D3DPOOL_SYSTEMMEM)
   {
      gl.GenTextures(1, &t->glTexture);
      BindForUpload(t->glTexture);
      gl.TexImage2D(GL_TEXTURE_2D, 0, f.internal, w, h, 0, f.format, f.type, nullptr);
      gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
      if (f.opaque)
         gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ONE);
      if (target)
      {
         gl.GenFramebuffers(1, &t->glFramebuffer);
         gl.BindFramebuffer(GL_FRAMEBUFFER, t->glFramebuffer);
         gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->glTexture, 0);
         gl.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
         gl.ClearColor(0, 0, 0, 0);
         gl.Clear(GL_COLOR_BUFFER_BIT);
         gl.BindFramebuffer(GL_FRAMEBUFFER, currentFramebuffer);
         stateDirty = true;   // the color mask
         t->hasContent = true;
      }
   }
   *out = t;
   return D3D_OK;
}

HRESULT Device::CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer9 **out,
                                   HANDLE *shared)
{
   if (out == nullptr)
      return D3DERR_INVALIDCALL;
   *out = nullptr;
   if (length == 0 || shared != nullptr)
      return D3DERR_INVALIDCALL;
   if (!Begin())
      return D3DERR_DEVICELOST;
   auto *b = new VertexBuffer;
   b->usage = usage;
   b->fvf = fvf;
   b->pool = pool;
   b->store.length = length;
   b->store.memory.reset(new BYTE[length]());
   gl.GenBuffers(1, &b->store.glBuffer);
   gl.BindBuffer(GL_COPY_WRITE_BUFFER, b->store.glBuffer);
   gl.BufferData(GL_COPY_WRITE_BUFFER, length, nullptr, GL_STREAM_DRAW);
   Track(b);
   *out = b;
   return D3D_OK;
}

HRESULT Device::CreateIndexBuffer(UINT length, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer9 **out,
                                  HANDLE *shared)
{
   if (out == nullptr)
      return D3DERR_INVALIDCALL;
   *out = nullptr;
   if (length == 0 || shared != nullptr || (format != D3DFMT_INDEX16 && format != D3DFMT_INDEX32))
      return D3DERR_INVALIDCALL;
   if (!Begin())
      return D3DERR_DEVICELOST;
   auto *b = new IndexBuffer;
   b->usage = usage;
   b->format = format;
   b->pool = pool;
   b->store.length = length;
   b->store.memory.reset(new BYTE[length]());
   gl.GenBuffers(1, &b->store.glBuffer);
   // The element array binding belongs to the VAO; upload through another target.
   gl.BindBuffer(GL_COPY_WRITE_BUFFER, b->store.glBuffer);
   gl.BufferData(GL_COPY_WRITE_BUFFER, length, nullptr, GL_STREAM_DRAW);
   Track(b);
   *out = b;
   return D3D_OK;
}

HRESULT Device::UpdateTexture(IDirect3DBaseTexture9 *source, IDirect3DBaseTexture9 *dest)
{
   if (source == nullptr || dest == nullptr || source->GetType() != D3DRTYPE_TEXTURE ||
       dest->GetType() != D3DRTYPE_TEXTURE)
      return D3DERR_INVALIDCALL;
   auto *src = static_cast<Texture *>(source);
   auto *dst = static_cast<Texture *>(dest);
   PixelFormat f;
   if (dst->glTexture == 0 || src->format != dst->format || src->width != dst->width || src->height != dst->height ||
       !LookupFormat(src->format, &f))
      return D3DERR_INVALIDCALL;
   if (!Begin())
      return D3D_OK;

   if (src->glTexture == 0)
   {
      if (src->staging == nullptr)
         return D3D_OK;   // never written
      BindForUpload(dst->glTexture);
      gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
      gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, dst->width, dst->height, f.format, f.type, src->staging.get());
   }
   else
   {
      GLuint fbo[2];
      gl.GenFramebuffers(2, fbo);
      gl.BindFramebuffer(GL_READ_FRAMEBUFFER, fbo[0]);
      gl.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, src->glTexture, 0);
      gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo[1]);
      gl.FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, dst->glTexture, 0);
      gl.BlitFramebuffer(0, 0, src->width, src->height, 0, 0, dst->width, dst->height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
      gl.DeleteFramebuffers(2, fbo);
      gl.BindFramebuffer(GL_FRAMEBUFFER, currentFramebuffer);
   }
   dst->hasContent = true;
   return D3D_OK;
}

HRESULT Device::StretchRect(IDirect3DSurface9 *source, const RECT *sourceRect, IDirect3DSurface9 *dest,
                            const RECT *destRect, D3DTEXTUREFILTERTYPE filter)
{
   auto *src = static_cast<Surface *>(source);
   auto *dst = static_cast<Surface *>(dest);
   if (src == nullptr || dst == nullptr || src == dst || src->kind == Surface::DEPTH_STENCIL ||
       dst->kind == Surface::DEPTH_STENCIL)
      return D3DERR_INVALIDCALL;
   Texture *st = src->texture, *dt = dst->texture;
   if ((st && !st->glFramebuffer) || (dt && !dt->glFramebuffer))
      return D3DERR_INVALIDCALL;   // only render targets
   if (!Begin())
      return D3D_OK;

   int sw = st ? st->width : width, sh = st ? st->height : height;
   int dw = dt ? dt->width : width, dh = dt ? dt->height : height;
   RECT s = sourceRect ? *sourceRect : RECT{0, 0, sw, sh};
   RECT d = destRect ? *destRect : RECT{0, 0, dw, dh};
   bool same = s.right - s.left == d.right - d.left && s.bottom - s.top == d.bottom - d.top;

   gl.BindFramebuffer(GL_READ_FRAMEBUFFER, st ? st->glFramebuffer : backFramebuffer);
   gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, dt ? dt->glFramebuffer : backFramebuffer);
   // Rows count from the top in both, as in Direct3D.
   gl.BlitFramebuffer(s.left, s.top, s.right, s.bottom, d.left, d.top, d.right, d.bottom, GL_COLOR_BUFFER_BIT,
                      !same && filter == D3DTEXF_LINEAR ? GL_LINEAR : GL_NEAREST);
   gl.BindFramebuffer(GL_FRAMEBUFFER, currentFramebuffer);
   if (dt)
      dt->hasContent = true;
   return D3D_OK;
}

HRESULT Device::SetRenderTarget(DWORD index, IDirect3DSurface9 *target)
{
   auto *s = static_cast<Surface *>(target);
   if (index != 0 || s == nullptr || s->kind == Surface::DEPTH_STENCIL)
      return D3DERR_INVALIDCALL;
   if (s->kind == Surface::BACK_BUFFER)
   {
      currentTarget = &backSurface;
      BindTarget(backFramebuffer, width, height);
      return D3D_OK;
   }
   Texture *t = s->texture;
   if (t->glFramebuffer == 0)
      return D3DERR_INVALIDCALL;
   currentTarget = s;
   t->hasContent = true;
   BindTarget(t->glFramebuffer, t->width, t->height);
   return D3D_OK;
}

HRESULT Device::GetRenderTarget(DWORD index, IDirect3DSurface9 **out)
{
   if (out == nullptr)
      return D3DERR_INVALIDCALL;
   *out = nullptr;
   if (index != 0)
      return D3DERR_NOTFOUND;
   currentTarget->AddRef();
   *out = currentTarget;
   return D3D_OK;
}

HRESULT Device::SetDepthStencilSurface(IDirect3DSurface9 *s)
{
   if (s != nullptr && s != &depthSurface)
      return D3DERR_INVALIDCALL;
   // The back buffer keeps its own depth buffer; texture targets draw without one.
   depthEnabled = s != nullptr;
   stateDirty = true;
   return D3D_OK;
}

HRESULT Device::GetDepthStencilSurface(IDirect3DSurface9 **out)
{
   if (out == nullptr)
      return D3DERR_INVALIDCALL;
   *out = nullptr;
   if (!depthEnabled)
      return D3DERR_NOTFOUND;
   depthSurface.AddRef();
   *out = &depthSurface;
   return D3D_OK;
}

HRESULT Device::CreateVertexDeclaration(const D3DVERTEXELEMENT9 *elements, IDirect3DVertexDeclaration9 **out)
{
   if (out == nullptr || elements == nullptr)
      return D3DERR_INVALIDCALL;
   *out = nullptr;
   int n = 0;
   while (elements[n].Stream != 0xFF)
      if (++n > VertexDeclaration::MAX_ELEMENTS)
         return D3DERR_INVALIDCALL;
   auto *d = new VertexDeclaration;
   std::copy(elements, elements + n, d->elements);
   d->numElements = n;
   Track(d);
   *out = d;
   return D3D_OK;
}

}  // namespace w32::d3d9
