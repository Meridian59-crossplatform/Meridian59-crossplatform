/*
 * state.cpp:  The device's state: OpenGL's brought to what Direct3D's is before
 *   a draw (the context made current and everything rebound after another used
 *   it, then only what changed applied), and the IDirect3DDevice9 calls that set
 *   and report transforms, the viewport, render, texture stage and sampler
 *   states, textures, the vertex declaration, streams and indices.
 */

#include "domain/win32.h"
#include "domain/d3d9/d3d9_impl.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace w32::d3d9 {

namespace {

// Uploads and readbacks bind here, so they never disturb the stages' bindings.
constexpr GLuint UPLOAD_UNIT = NUM_STAGES;

enum AttribLocation { ATTRIB_POSITION = 0, ATTRIB_COLOR = 1, ATTRIB_TEX0 = 2, ATTRIB_TEX1 = 3 };

GLenum CompareFunc(DWORD f)
{
   switch (f)
   {
   case D3DCMP_NEVER:        return GL_NEVER;
   case D3DCMP_LESS:         return GL_LESS;
   case D3DCMP_EQUAL:        return GL_EQUAL;
   case D3DCMP_LESSEQUAL:    return GL_LEQUAL;
   case D3DCMP_GREATER:      return GL_GREATER;
   case D3DCMP_NOTEQUAL:     return GL_NOTEQUAL;
   case D3DCMP_GREATEREQUAL: return GL_GEQUAL;
   default:                  return GL_ALWAYS;
   }
}

GLenum BlendFactor(DWORD b)
{
   switch (b)
   {
   case D3DBLEND_ZERO:         return GL_ZERO;
   case D3DBLEND_ONE:          return GL_ONE;
   case D3DBLEND_SRCCOLOR:     return GL_SRC_COLOR;
   case D3DBLEND_INVSRCCOLOR:  return GL_ONE_MINUS_SRC_COLOR;
   case D3DBLEND_SRCALPHA:     return GL_SRC_ALPHA;
   case D3DBLEND_INVSRCALPHA:  return GL_ONE_MINUS_SRC_ALPHA;
   case D3DBLEND_DESTALPHA:    return GL_DST_ALPHA;
   case D3DBLEND_INVDESTALPHA: return GL_ONE_MINUS_DST_ALPHA;
   case D3DBLEND_DESTCOLOR:    return GL_DST_COLOR;
   case D3DBLEND_INVDESTCOLOR: return GL_ONE_MINUS_DST_COLOR;
   case D3DBLEND_SRCALPHASAT:  return GL_SRC_ALPHA_SATURATE;
   default:                    return GL_ONE;
   }
}

GLenum BlendEquation(DWORD op)
{
   switch (op)
   {
   case D3DBLENDOP_SUBTRACT:    return GL_FUNC_SUBTRACT;
   case D3DBLENDOP_REVSUBTRACT: return GL_FUNC_REVERSE_SUBTRACT;
   case D3DBLENDOP_MIN:         return GL_MIN;
   case D3DBLENDOP_MAX:         return GL_MAX;
   default:                     return GL_FUNC_ADD;
   }
}

GLenum StencilOp(DWORD op)
{
   switch (op)
   {
   case D3DSTENCILOP_ZERO:    return GL_ZERO;
   case D3DSTENCILOP_REPLACE: return GL_REPLACE;
   case D3DSTENCILOP_INCRSAT: return GL_INCR;
   case D3DSTENCILOP_DECRSAT: return GL_DECR;
   case D3DSTENCILOP_INVERT:  return GL_INVERT;
   case D3DSTENCILOP_INCR:    return GL_INCR_WRAP;
   case D3DSTENCILOP_DECR:    return GL_DECR_WRAP;
   default:                   return GL_KEEP;
   }
}

GLenum AddressMode(DWORD a)
{
   switch (a)
   {
   case D3DTADDRESS_MIRROR: return GL_MIRRORED_REPEAT;
   case D3DTADDRESS_CLAMP:  return GL_CLAMP_TO_EDGE;
   case D3DTADDRESS_BORDER: return GL_CLAMP_TO_BORDER;
   default:                 return GL_REPEAT;
   }
}

float AsFloat(DWORD d)
{
   float f;
   memcpy(&f, &d, sizeof(f));
   return f;
}

// GL attribute layout of a declaration type: components, type, normalized,
// bytes; false if the shader cannot read it.
bool AttribFormat(BYTE type, GLint *size, GLenum *glType, GLboolean *normalized, UINT *bytes)
{
   *normalized = GL_FALSE;
   switch (type)
   {
   // clang-format off
   case D3DDECLTYPE_FLOAT1:   *size = 1; *glType = GL_FLOAT; *bytes = 4; return true;
   case D3DDECLTYPE_FLOAT2:   *size = 2; *glType = GL_FLOAT; *bytes = 8; return true;
   case D3DDECLTYPE_FLOAT3:   *size = 3; *glType = GL_FLOAT; *bytes = 12; return true;
   case D3DDECLTYPE_FLOAT4:   *size = 4; *glType = GL_FLOAT; *bytes = 16; return true;
   case D3DDECLTYPE_D3DCOLOR:
      // Stored B, G, R, A in memory.
      *size = GL_BGRA; *glType = GL_UNSIGNED_BYTE; *normalized = GL_TRUE; *bytes = 4; return true;
   case D3DDECLTYPE_UBYTE4N:
      *size = 4; *glType = GL_UNSIGNED_BYTE; *normalized = GL_TRUE; *bytes = 4; return true;
   // clang-format on
   default: return false;
   }
}

}  // namespace

/************************************************************************/
// GL state

bool Device::Begin()
{
   if (lost || surface == nullptr)
      return false;
   if (glValid)
      return true;
   if (!surface->MakeCurrent())
      return false;
   Rebind();
   glValid = true;
   return true;
}

void Device::Rebind()
{
   gl.BindFramebuffer(GL_FRAMEBUFFER, currentFramebuffer);
   ApplyViewport();
   gl.UseProgram(program);
   gl.BindVertexArray(vao);
   for (int i = 0; i < NUM_STAGES; i++)
   {
      gl.BindSampler(i, samplers[i]);
      sampler[i].dirty = true;
   }
   gl.Disable(GL_SCISSOR_TEST);
   gl.Disable(GL_FRAMEBUFFER_SRGB);
   gl.Disable(GL_DITHER);
   gl.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
   gl.PixelStorei(GL_UNPACK_SKIP_ROWS, 0);
   gl.PixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
   gl.PixelStorei(GL_PACK_ROW_LENGTH, 0);
   stateDirty = transformsDirty = texturesDirty = attributesDirty = true;
}

void Device::BindTarget(GLuint framebuffer, int w, int h)
{
   currentFramebuffer = framebuffer;
   targetWidth = w;
   targetHeight = h;
   // Setting a render target resets the viewport to the whole target.
   viewport = {0, 0, (DWORD) w, (DWORD) h, 0.0f, 1.0f};
   if (Begin())
   {
      gl.BindFramebuffer(GL_FRAMEBUFFER, framebuffer);
      ApplyViewport();
   }
}

void Device::ApplyViewport()
{
   // Targets are stored top row first, so the Direct3D origin maps directly.
   gl.Viewport(viewport.X, viewport.Y, viewport.Width, viewport.Height);
   gl.DepthRange(viewport.MinZ, viewport.MaxZ);
}

void Device::BindForUpload(GLuint tex)
{
   gl.ActiveTexture(GL_TEXTURE0 + UPLOAD_UNIT);
   gl.BindTexture(GL_TEXTURE_2D, tex);
}

void Device::ApplySampler(int i)
{
   SamplerState &s = sampler[i];
   if (!s.dirty)
      return;
   s.dirty = false;

   GLuint id = samplers[i];
   gl.SamplerParameteri(id, GL_TEXTURE_WRAP_S, AddressMode(s.addressU));
   gl.SamplerParameteri(id, GL_TEXTURE_WRAP_T, AddressMode(s.addressV));
   float border[4] = {((s.borderColor >> 16) & 0xff) / 255.0f, ((s.borderColor >> 8) & 0xff) / 255.0f,
                      (s.borderColor & 0xff) / 255.0f, ((s.borderColor >> 24) & 0xff) / 255.0f};
   gl.SamplerParameterfv(id, GL_TEXTURE_BORDER_COLOR, border);

   bool linearMag = s.magFilter == D3DTEXF_LINEAR || s.magFilter == D3DTEXF_ANISOTROPIC;
   bool linearMin = s.minFilter == D3DTEXF_LINEAR || s.minFilter == D3DTEXF_ANISOTROPIC;
   // Textures have a single level, so the mip filter never selects another level.
   gl.SamplerParameteri(id, GL_TEXTURE_MAG_FILTER, linearMag ? GL_LINEAR : GL_NEAREST);
   gl.SamplerParameteri(id, GL_TEXTURE_MIN_FILTER, linearMin ? GL_LINEAR : GL_NEAREST);
   if (maxAnisotropy > 1.0f)
   {
      float aniso = 1.0f;
      if (s.minFilter == D3DTEXF_ANISOTROPIC || s.magFilter == D3DTEXF_ANISOTROPIC)
         aniso = std::clamp((float) s.maxAnisotropy, 1.0f, maxAnisotropy);
      gl.SamplerParameterf(id, GL_TEXTURE_MAX_ANISOTROPY, aniso);
   }
}

void Device::ApplyTextures()
{
   if (!texturesDirty)
      return;
   texturesDirty = false;
   bool has[NUM_STAGES];
   for (int i = 0; i < NUM_STAGES; i++)
   {
      auto *t = static_cast<Texture *>(texture[i]);
      GLuint name = t ? t->glTexture : 0;   // system memory textures have none
      has[i] = name != 0;
      gl.ActiveTexture(GL_TEXTURE0 + i);
      gl.BindTexture(GL_TEXTURE_2D, name ? name : whiteTexture);
   }
   gl.Uniform1i(u.hasTex0, has[0]);
   gl.Uniform1i(u.hasTex1, has[1]);
}

void Device::ApplyState()
{
   for (int i = 0; i < NUM_STAGES; i++)
      ApplySampler(i);

   if (transformsDirty)
   {
      gl.UniformMatrix4fv(u.world, 1, GL_FALSE, &world._11);
      gl.UniformMatrix4fv(u.view, 1, GL_FALSE, &view._11);
      gl.UniformMatrix4fv(u.proj, 1, GL_FALSE, &proj._11);
      transformsDirty = false;
   }

   if (!stateDirty)
      return;
   stateDirty = false;

   const DWORD *rs = renderState;
   const DWORD *s0 = stage[0].value, *s1 = stage[1].value;
   gl.Uniform3i(u.colorStage0, s0[D3DTSS_COLOROP], s0[D3DTSS_COLORARG1], s0[D3DTSS_COLORARG2]);
   gl.Uniform3i(u.alphaStage0, s0[D3DTSS_ALPHAOP], s0[D3DTSS_ALPHAARG1], s0[D3DTSS_ALPHAARG2]);
   gl.Uniform3i(u.colorStage1, s1[D3DTSS_COLOROP], s1[D3DTSS_COLORARG1], s1[D3DTSS_COLORARG2]);
   gl.Uniform3i(u.alphaStage1, s1[D3DTSS_ALPHAOP], s1[D3DTSS_ALPHAARG1], s1[D3DTSS_ALPHAARG2]);

   gl.Uniform1i(u.alphaTest, rs[D3DRS_ALPHATESTENABLE] != 0);
   gl.Uniform1i(u.alphaFunc, rs[D3DRS_ALPHAFUNC]);
   gl.Uniform1f(u.alphaRef, (float) (rs[D3DRS_ALPHAREF] & 0xff));

   bool fog = rs[D3DRS_FOGENABLE] && rs[D3DRS_FOGTABLEMODE] == D3DFOG_LINEAR;
   gl.Uniform1i(u.fog, fog);
   DWORD fc = rs[D3DRS_FOGCOLOR];
   gl.Uniform3f(u.fogColor, ((fc >> 16) & 0xff) / 255.0f, ((fc >> 8) & 0xff) / 255.0f, (fc & 0xff) / 255.0f);
   gl.Uniform1f(u.fogStart, AsFloat(rs[D3DRS_FOGSTART]));
   gl.Uniform1f(u.fogEnd, AsFloat(rs[D3DRS_FOGEND]));
   gl.Uniform1f(u.depthBias, AsFloat(rs[D3DRS_DEPTHBIAS]));

   float slope = AsFloat(rs[D3DRS_SLOPESCALEDEPTHBIAS]);
   if (slope != 0.0f)
   {
      gl.Enable(GL_POLYGON_OFFSET_FILL);
      gl.PolygonOffset(slope, 0.0f);
   }
   else
      gl.Disable(GL_POLYGON_OFFSET_FILL);

   // Texture targets have no depth buffer; there GL passes every depth test.
   if (rs[D3DRS_ZENABLE] && depthEnabled)
   {
      gl.Enable(GL_DEPTH_TEST);
      gl.DepthFunc(CompareFunc(rs[D3DRS_ZFUNC]));
   }
   else
      gl.Disable(GL_DEPTH_TEST);
   gl.DepthMask(rs[D3DRS_ZWRITEENABLE] && depthEnabled ? GL_TRUE : GL_FALSE);

   if (rs[D3DRS_ALPHABLENDENABLE])
   {
      gl.Enable(GL_BLEND);
      gl.BlendFunc(BlendFactor(rs[D3DRS_SRCBLEND]), BlendFactor(rs[D3DRS_DESTBLEND]));
      gl.BlendEquation(BlendEquation(rs[D3DRS_BLENDOP]));
   }
   else
      gl.Disable(GL_BLEND);

   DWORD mask = rs[D3DRS_COLORWRITEENABLE];
   gl.ColorMask((mask & D3DCOLORWRITEENABLE_RED) != 0, (mask & D3DCOLORWRITEENABLE_GREEN) != 0,
                (mask & D3DCOLORWRITEENABLE_BLUE) != 0, (mask & D3DCOLORWRITEENABLE_ALPHA) != 0);

   if (rs[D3DRS_STENCILENABLE])
   {
      gl.Enable(GL_STENCIL_TEST);
      gl.StencilFunc(CompareFunc(rs[D3DRS_STENCILFUNC]), rs[D3DRS_STENCILREF], rs[D3DRS_STENCILMASK]);
      gl.StencilOp(StencilOp(rs[D3DRS_STENCILFAIL]), StencilOp(rs[D3DRS_STENCILZFAIL]),
                   StencilOp(rs[D3DRS_STENCILPASS]));
      gl.StencilMask(rs[D3DRS_STENCILWRITEMASK]);
   }
   else
      gl.Disable(GL_STENCIL_TEST);

   // Every target is drawn upside down (see the vertex shader), which reverses
   // the winding Direct3D saw on screen: its clockwise is GL's counterclockwise.
   switch (rs[D3DRS_CULLMODE])
   {
   case D3DCULL_CW:
      gl.Enable(GL_CULL_FACE);
      gl.FrontFace(GL_CW);
      gl.CullFace(GL_BACK);
      break;
   case D3DCULL_CCW:
      gl.Enable(GL_CULL_FACE);
      gl.FrontFace(GL_CCW);
      gl.CullFace(GL_BACK);
      break;
   default: gl.Disable(GL_CULL_FACE); break;
   }

   gl.PolygonMode(GL_FRONT_AND_BACK, rs[D3DRS_FILLMODE] == D3DFILL_WIREFRAME ? GL_LINE
                                     : rs[D3DRS_FILLMODE] == D3DFILL_POINT   ? GL_POINT
                                                                             : GL_FILL);
}

void Device::ApplyAttributes()
{
   if (!attributesDirty)
      return;
   attributesDirty = false;

   bool enabled[4] = {};
   if (declaration != nullptr)
   {
      for (int i = 0; i < declaration->numElements; i++)
      {
         const D3DVERTEXELEMENT9 &e = declaration->elements[i];
         if (e.Stream >= NUM_STREAMS)
            continue;
         const Stream &s = streams[e.Stream];
         if (s.buffer == nullptr || s.buffer->store.glBuffer == 0)
            continue;

         int location;
         if (e.Usage == D3DDECLUSAGE_POSITION && e.UsageIndex == 0)
            location = ATTRIB_POSITION;
         else if (e.Usage == D3DDECLUSAGE_COLOR && e.UsageIndex == 0)
            location = ATTRIB_COLOR;
         else if (e.Usage == D3DDECLUSAGE_TEXCOORD && e.UsageIndex < 2)
            location = ATTRIB_TEX0 + e.UsageIndex;
         else
            continue;

         GLint size;
         GLenum type;
         GLboolean normalized;
         UINT bytes;
         if (!AttribFormat(e.Type, &size, &type, &normalized, &bytes))
            continue;
         gl.BindBuffer(GL_ARRAY_BUFFER, s.buffer->store.glBuffer);
         gl.VertexAttribPointer(location, size, type, normalized, s.stride,
                                reinterpret_cast<const void *>((uintptr_t) (s.offset + e.Offset)));
         gl.EnableVertexAttribArray(location);
         enabled[location] = true;
         attribStream[location] = e.Stream;
         attribEnd[location] = e.Offset + bytes;
      }
   }

   for (int loc = ATTRIB_POSITION; loc <= ATTRIB_TEX1; loc++)
   {
      attribEnabled[loc] = enabled[loc];
      if (!enabled[loc])
         gl.DisableVertexAttribArray(loc);
   }
   gl.Uniform1i(u.hasColor, enabled[ATTRIB_COLOR]);
   gl.Uniform1i(u.hasTexCoord0, enabled[ATTRIB_TEX0]);
   gl.Uniform1i(u.hasTexCoord1, enabled[ATTRIB_TEX1]);

   gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices ? indices->store.glBuffer : 0);
}

void Device::UploadVertices(UINT first, UINT last)
{
   for (int loc = ATTRIB_POSITION; loc <= ATTRIB_TEX1; loc++)
   {
      if (!attribEnabled[loc])
         continue;
      const Stream &s = streams[attribStream[loc]];
      BufferStore &store = s.buffer->store;
      uint64_t low = s.offset + (uint64_t) first * s.stride;
      uint64_t high = s.offset + (uint64_t) last * s.stride + attribEnd[loc];
      store.Ensure(gl, (UINT) std::min<uint64_t>(low, store.length), (UINT) std::min<uint64_t>(high, store.length));
   }
}

/************************************************************************/
// IDirect3DDevice9: state

HRESULT Device::SetTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX *matrix)
{
   if (matrix == nullptr)
      return D3DERR_INVALIDCALL;
   switch ((DWORD) state)   // D3DTS_WORLD is outside the enum
   {
   case D3DTS_WORLD:      world = *matrix; break;
   case D3DTS_VIEW:       view = *matrix; break;
   case D3DTS_PROJECTION: proj = *matrix; break;
   default:               return D3D_OK;   // texture and other world matrices: unused
   }
   transformsDirty = true;
   return D3D_OK;
}

HRESULT Device::GetTransform(D3DTRANSFORMSTATETYPE state, D3DMATRIX *matrix)
{
   if (matrix == nullptr)
      return D3DERR_INVALIDCALL;
   switch ((DWORD) state)   // D3DTS_WORLD is outside the enum
   {
   case D3DTS_WORLD:      *matrix = world; break;
   case D3DTS_VIEW:       *matrix = view; break;
   case D3DTS_PROJECTION: *matrix = proj; break;
   default:               Identity(matrix); break;
   }
   return D3D_OK;
}

HRESULT Device::SetViewport(const D3DVIEWPORT9 *v)
{
   if (v == nullptr || v->X + v->Width > (DWORD) targetWidth || v->Y + v->Height > (DWORD) targetHeight)
      return D3DERR_INVALIDCALL;
   viewport = *v;
   if (Begin())
      ApplyViewport();
   return D3D_OK;
}

HRESULT Device::GetViewport(D3DVIEWPORT9 *v)
{
   if (v == nullptr)
      return D3DERR_INVALIDCALL;
   *v = viewport;
   return D3D_OK;
}

HRESULT Device::SetRenderState(D3DRENDERSTATETYPE state, DWORD value)
{
   if ((unsigned) state >= NUM_RENDER_STATES)
      return D3DERR_INVALIDCALL;
   if (renderState[state] != value)
   {
      renderState[state] = value;
      stateDirty = true;
   }
   return D3D_OK;
}

HRESULT Device::GetRenderState(D3DRENDERSTATETYPE state, DWORD *value)
{
   if ((unsigned) state >= NUM_RENDER_STATES || value == nullptr)
      return D3DERR_INVALIDCALL;
   *value = renderState[state];
   return D3D_OK;
}

HRESULT Device::GetTexture(DWORD i, IDirect3DBaseTexture9 **out)
{
   if (out == nullptr)
      return D3DERR_INVALIDCALL;
   *out = i < NUM_STAGES ? texture[i] : nullptr;
   if (*out != nullptr)
      (*out)->AddRef();
   return D3D_OK;
}

HRESULT Device::SetTexture(DWORD i, IDirect3DBaseTexture9 *t)
{
   if (t != nullptr && t->GetType() != D3DRTYPE_TEXTURE)
      return D3DERR_INVALIDCALL;   // only 2D textures exist here
   if (i >= NUM_STAGES)
      return D3D_OK;   // stages the shader does not combine
   if (texture[i] != t)
   {
      texture[i] = t;
      texturesDirty = true;
   }
   return D3D_OK;
}

HRESULT Device::GetTextureStageState(DWORD i, D3DTEXTURESTAGESTATETYPE type, DWORD *value)
{
   if (i >= 8 || type < 1 || type > 32 || value == nullptr)
      return D3DERR_INVALIDCALL;
   *value = stage[i].value[type];
   return D3D_OK;
}

HRESULT Device::SetTextureStageState(DWORD i, D3DTEXTURESTAGESTATETYPE type, DWORD value)
{
   if (i >= 8 || type < 1 || type > 32)
      return D3DERR_INVALIDCALL;
   if (stage[i].value[type] != value)
   {
      stage[i].value[type] = value;
      if (i < NUM_STAGES)
         stateDirty = true;
   }
   return D3D_OK;
}

namespace {

DWORD *SamplerField(SamplerState &s, D3DSAMPLERSTATETYPE type)
{
   switch (type)
   {
   case D3DSAMP_ADDRESSU:      return &s.addressU;
   case D3DSAMP_ADDRESSV:      return &s.addressV;
   case D3DSAMP_ADDRESSW:      return &s.addressW;
   case D3DSAMP_BORDERCOLOR:   return &s.borderColor;
   case D3DSAMP_MAGFILTER:     return &s.magFilter;
   case D3DSAMP_MINFILTER:     return &s.minFilter;
   case D3DSAMP_MIPFILTER:     return &s.mipFilter;
   case D3DSAMP_MIPMAPLODBIAS: return &s.mipLodBias;
   case D3DSAMP_MAXMIPLEVEL:   return &s.maxMipLevel;
   case D3DSAMP_MAXANISOTROPY: return &s.maxAnisotropy;
   case D3DSAMP_SRGBTEXTURE:   return &s.srgbTexture;
   default:                    return nullptr;
   }
}

}  // namespace

HRESULT Device::GetSamplerState(DWORD i, D3DSAMPLERSTATETYPE type, DWORD *value)
{
   DWORD *field = i < NUM_SAMPLERS ? SamplerField(sampler[i], type) : nullptr;
   if (value == nullptr)
      return D3DERR_INVALIDCALL;
   *value = field ? *field : 0;
   return D3D_OK;
}

HRESULT Device::SetSamplerState(DWORD i, D3DSAMPLERSTATETYPE type, DWORD value)
{
   DWORD *field = i < NUM_SAMPLERS ? SamplerField(sampler[i], type) : nullptr;
   if (field != nullptr && *field != value)
   {
      *field = value;
      sampler[i].dirty = true;
   }
   return D3D_OK;
}

HRESULT Device::ValidateDevice(DWORD *passes)
{
   if (passes == nullptr)
      return D3DERR_INVALIDCALL;
   *passes = 1;
   return D3D_OK;
}

HRESULT Device::SetVertexDeclaration(IDirect3DVertexDeclaration9 *decl)
{
   auto *d = static_cast<VertexDeclaration *>(decl);
   if (declaration != d)
   {
      declaration = d;
      attributesDirty = true;
   }
   return D3D_OK;
}

HRESULT Device::GetVertexDeclaration(IDirect3DVertexDeclaration9 **out)
{
   if (out == nullptr)
      return D3DERR_INVALIDCALL;
   *out = declaration;
   if (declaration != nullptr)
      declaration->AddRef();
   return D3D_OK;
}

HRESULT Device::SetVertexShader(IDirect3DVertexShader9 *shader)
{
   // Fixed function only; no shader objects are ever created.
   return shader == nullptr ? D3D_OK : D3DERR_INVALIDCALL;
}

HRESULT Device::GetVertexShader(IDirect3DVertexShader9 **out)
{
   if (out == nullptr)
      return D3DERR_INVALIDCALL;
   *out = nullptr;
   return D3D_OK;
}

HRESULT Device::SetPixelShader(IDirect3DPixelShader9 *shader)
{
   return shader == nullptr ? D3D_OK : D3DERR_INVALIDCALL;
}

HRESULT Device::GetPixelShader(IDirect3DPixelShader9 **out)
{
   if (out == nullptr)
      return D3DERR_INVALIDCALL;
   *out = nullptr;
   return D3D_OK;
}

HRESULT Device::SetStreamSource(UINT n, IDirect3DVertexBuffer9 *buffer, UINT offset, UINT stride)
{
   if (n >= NUM_STREAMS)
      return D3DERR_INVALIDCALL;
   Stream s = {static_cast<VertexBuffer *>(buffer), offset, stride};
   Stream &cur = streams[n];
   if (cur.buffer != s.buffer || cur.offset != s.offset || cur.stride != s.stride)
   {
      cur = s;
      attributesDirty = true;
   }
   return D3D_OK;
}

HRESULT Device::GetStreamSource(UINT n, IDirect3DVertexBuffer9 **buffer, UINT *offset, UINT *stride)
{
   if (n >= NUM_STREAMS || buffer == nullptr || offset == nullptr || stride == nullptr)
      return D3DERR_INVALIDCALL;
   *buffer = streams[n].buffer;
   if (*buffer != nullptr)
      (*buffer)->AddRef();
   *offset = streams[n].offset;
   *stride = streams[n].stride;
   return D3D_OK;
}

HRESULT Device::SetIndices(IDirect3DIndexBuffer9 *buffer)
{
   auto *b = static_cast<IndexBuffer *>(buffer);
   if (indices != b)
   {
      indices = b;
      attributesDirty = true;
   }
   return D3D_OK;
}

HRESULT Device::GetIndices(IDirect3DIndexBuffer9 **out)
{
   if (out == nullptr)
      return D3DERR_INVALIDCALL;
   *out = indices;
   if (indices != nullptr)
      indices->AddRef();
   return D3D_OK;
}

}  // namespace w32::d3d9
