/*
 * d3d9_test.c:  Direct3D 9 on OpenGL (win32/domain/d3d9/), rendered offscreen and read
 *   back.  The devices render for a window on the headless host, whose OpenGL
 *   surface (EGL: desktop GL 3.3 core, surfaceless or a pbuffer) keeps each
 *   presented frame for the test to read (infra/headless/script.h).  Linux
 *   only: the headless host has no OpenGL on macOS, where it reports a skip.
 */

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d9.h>

#include "infra/headless/script.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <stddef.h>

namespace {

int gFailures = 0;

#define CHECK(cond) \
   do \
   { \
      if (!(cond)) \
      { \
         fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
         gFailures++; \
      } \
   } while (0)

#ifndef __APPLE__

/************************************************************************/
// Frames

// The window the devices render for, on the headless host.
HWND WINDOW = nullptr;
constexpr int SIZE = 64;

// The last presented frame, row 0 at the top, as 0xAARRGGBB.
struct Frame
{
   int width = 0, height = 0;
   std::vector<uint32_t> pixels;

   uint32_t At(int x, int y) const { return pixels[(size_t) y * width + x]; }
};

// What the host has of the window's last presented frame; zeros before the
// first.
w32::headless::Frame Presented()
{
   w32::headless::Frame f = {};
   w32::headless::GetPresentedFrame(WINDOW, &f);
   return f;
}

Frame ReadPresented()
{
   w32::headless::Frame p = Presented();
   Frame f;
   f.width = p.width;
   f.height = p.height;
   if (p.pixels)
      f.pixels.assign(p.pixels, p.pixels + (size_t) p.width * p.height);
   return f;
}

bool Near(uint32_t a, uint32_t b, int tolerance)
{
   for (int shift = 0; shift < 24; shift += 8)   // RGB
      if (std::abs((int) ((a >> shift) & 0xff) - (int) ((b >> shift) & 0xff)) > tolerance)
         return false;
   return true;
}

void ExpectPixel(const Frame &f, int x, int y, uint32_t want, int tolerance, int line)
{
   uint32_t got = f.At(x, y);
   if (!Near(got, want, tolerance))
   {
      fprintf(stderr, "FAIL line %d: pixel (%d, %d) is %08x, want %08x\n", line, x, y, got, want);
      gFailures++;
   }
}

#define EXPECT_PIXEL(f, x, y, want) ExpectPixel(f, x, y, want, 2, __LINE__)

/************************************************************************/
// Geometry, laid out as the client's d3dcache: one stream per element.

constexpr UINT CAPACITY = 50000;   // the client's TEMP_CACHE_MAX

struct XYZ
{
   float x, y, z;
};
struct ST
{
   float s, t;
};

struct Quad
{
   float x0, y0, x1, y1, z;   // clip-space corners: (x0, y0) top left
   DWORD color;
   ST uv0 = {0, 0}, uv1 = {1, 1};
   UINT vbase = 0;           // first vertex
   UINT ibase = 0;           // first index
};

struct Scene
{
   IDirect3DDevice9 *dev = nullptr;
   IDirect3DVertexBuffer9 *xyz = nullptr, *bgra = nullptr, *st[2] = {};
   IDirect3DIndexBuffer9 *ib = nullptr;
   IDirect3DVertexDeclaration9 *decl1 = nullptr, *decl2 = nullptr;

   bool Create(IDirect3D9 *d3d, D3DMULTISAMPLE_TYPE samples);
   void Release();
   // Fills every quad in one D3DLOCK_DISCARD lock of the whole buffers, as the
   // cache does, then draws each.
   void Draw(const std::vector<Quad> &quads, bool twoStages = false);
};

bool Scene::Create(IDirect3D9 *d3d, D3DMULTISAMPLE_TYPE samples)
{
   D3DPRESENT_PARAMETERS pp = {};
   pp.Windowed = TRUE;
   pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
   pp.BackBufferWidth = SIZE;
   pp.BackBufferHeight = SIZE;
   pp.BackBufferFormat = D3DFMT_A8R8G8B8;
   pp.BackBufferCount = 1;
   pp.EnableAutoDepthStencil = TRUE;
   pp.AutoDepthStencilFormat = D3DFMT_D24S8;
   pp.MultiSampleType = samples;
   if (FAILED(d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, WINDOW, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp,
                                &dev)))
      return false;

   CHECK(dev->CreateVertexBuffer(CAPACITY * sizeof(XYZ), D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, D3DFVF_XYZ,
                                 D3DPOOL_DEFAULT, &xyz, nullptr) == D3D_OK);
   CHECK(dev->CreateVertexBuffer(CAPACITY * sizeof(DWORD), D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, D3DFVF_DIFFUSE,
                                 D3DPOOL_DEFAULT, &bgra, nullptr) == D3D_OK);
   for (auto &b : st)
      CHECK(dev->CreateVertexBuffer(CAPACITY * sizeof(ST), D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, D3DFVF_TEX1,
                                    D3DPOOL_DEFAULT, &b, nullptr) == D3D_OK);
   CHECK(dev->CreateIndexBuffer(CAPACITY * sizeof(WORD), D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, D3DFMT_INDEX16,
                                D3DPOOL_DEFAULT, &ib, nullptr) == D3D_OK);

   static const D3DVERTEXELEMENT9 tex1[] = {{0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
                                            {1, 0, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0},
                                            {2, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
                                            D3DDECL_END()};
   static const D3DVERTEXELEMENT9 tex2[] = {{0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
                                            {1, 0, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0},
                                            {2, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
                                            {3, 0, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1},
                                            D3DDECL_END()};
   CHECK(dev->CreateVertexDeclaration(tex1, &decl1) == D3D_OK);
   CHECK(dev->CreateVertexDeclaration(tex2, &decl2) == D3D_OK);

   dev->SetRenderState(D3DRS_LIGHTING, FALSE);
   dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
   dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
   dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
   dev->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
   dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
   dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
   dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
   dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
   dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
   dev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
   return true;
}

void Scene::Release()
{
   for (IUnknown *u : std::initializer_list<IUnknown *>{xyz, bgra, st[0], st[1], ib, decl1, decl2})
      if (u)
         u->Release();
}

void Scene::Draw(const std::vector<Quad> &quads, bool twoStages)
{
   XYZ *p;
   DWORD *c;
   ST *t0, *t1;
   WORD *idx;
   CHECK(xyz->Lock(0, CAPACITY * sizeof(XYZ), (void **) &p, D3DLOCK_DISCARD) == D3D_OK);
   CHECK(bgra->Lock(0, CAPACITY * sizeof(DWORD), (void **) &c, D3DLOCK_DISCARD) == D3D_OK);
   CHECK(st[0]->Lock(0, CAPACITY * sizeof(ST), (void **) &t0, D3DLOCK_DISCARD) == D3D_OK);
   CHECK(st[1]->Lock(0, CAPACITY * sizeof(ST), (void **) &t1, D3DLOCK_DISCARD) == D3D_OK);
   CHECK(ib->Lock(0, CAPACITY * sizeof(WORD), (void **) &idx, D3DLOCK_DISCARD) == D3D_OK);
   for (const Quad &q : quads)
   {
      // Strip: top left, bottom left, top right, bottom right.
      XYZ corners[4] = {{q.x0, q.y0, q.z}, {q.x0, q.y1, q.z}, {q.x1, q.y0, q.z}, {q.x1, q.y1, q.z}};
      ST uv[4] = {q.uv0, {q.uv0.s, q.uv1.t}, {q.uv1.s, q.uv0.t}, q.uv1};
      for (int i = 0; i < 4; i++)
      {
         p[q.vbase + i] = corners[i];
         c[q.vbase + i] = q.color;
         t0[q.vbase + i] = uv[i];
         t1[q.vbase + i] = uv[i];
         idx[q.ibase + i] = (WORD) i;   // relative to the base vertex
      }
   }
   xyz->Unlock();
   bgra->Unlock();
   st[0]->Unlock();
   st[1]->Unlock();
   ib->Unlock();

   dev->SetVertexShader(nullptr);
   dev->SetVertexDeclaration(twoStages ? decl2 : decl1);
   dev->SetStreamSource(0, xyz, 0, sizeof(XYZ));
   dev->SetStreamSource(1, bgra, 0, sizeof(DWORD));
   dev->SetStreamSource(2, st[0], 0, sizeof(ST));
   dev->SetStreamSource(3, st[1], 0, sizeof(ST));
   dev->SetIndices(ib);
   for (const Quad &q : quads)
      CHECK(dev->DrawIndexedPrimitive(D3DPT_TRIANGLESTRIP, q.vbase, q.ibase, 4, q.ibase, 2) == D3D_OK);
}

IDirect3DTexture9 *MakeTexture(IDirect3DDevice9 *dev, int w, int h, const std::vector<DWORD> &texels,
                               D3DPOOL pool = D3DPOOL_MANAGED)
{
   IDirect3DTexture9 *t = nullptr;
   CHECK(dev->CreateTexture(w, h, 1, 0, D3DFMT_A8R8G8B8, pool, &t, nullptr) == D3D_OK);
   D3DLOCKED_RECT r;
   CHECK(t->LockRect(0, &r, nullptr, 0) == D3D_OK);
   for (int y = 0; y < h; y++)
      memcpy((BYTE *) r.pBits + (ptrdiff_t) y * r.Pitch, &texels[(size_t) y * w], (size_t) w * 4);
   CHECK(t->UnlockRect(0) == D3D_OK);
   return t;
}

void Present(IDirect3DDevice9 *dev, const RECT *src = nullptr, const RECT *dst = nullptr)
{
   int before = Presented().presents;
   CHECK(dev->Present(src, dst, nullptr, nullptr) == D3D_OK);
   CHECK(Presented().presents == before + 1);
}

/************************************************************************/
// Tests

constexpr DWORD RED = 0xffff0000, GREEN = 0xff00ff00, BLUE = 0xff0000ff, WHITE = 0xffffffff;
constexpr DWORD GRAY = 0xff404040, MAGENTA = 0xffff00ff, YELLOW = 0xffffff00, CYAN = 0xff00ffff;

const Quad FULL = {-1, 1, 1, -1, 0.5f, WHITE};

// A textured quad with alpha test: orientation (row 0 at the top, v = 0 at the
// top of the texture), point sampling, discard.
void TestTexturedAlphaTest(Scene &s)
{
   IDirect3DDevice9 *dev = s.dev;
   IDirect3DTexture9 *tex = MakeTexture(dev, 2, 2, {RED, 0x0000ff00, GREEN, BLUE});
   dev->SetTexture(0, tex);
   dev->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
   dev->SetRenderState(D3DRS_ALPHAREF, 1);
   dev->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);

   CHECK(dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, GRAY, 1.0f, 0) == D3D_OK);
   CHECK(dev->BeginScene() == D3D_OK);
   s.Draw({FULL});
   CHECK(dev->EndScene() == D3D_OK);
   Present(dev);

   CHECK(Presented().width == SIZE && Presented().height == SIZE);
   CHECK(Presented().dest.left == 0 && Presented().dest.top == 0 && Presented().dest.right == SIZE &&
         Presented().dest.bottom == SIZE);
   Frame f = ReadPresented();
   EXPECT_PIXEL(f, 16, 16, RED);
   EXPECT_PIXEL(f, 48, 16, GRAY);   // alpha 0: discarded
   EXPECT_PIXEL(f, 16, 48, GREEN);
   EXPECT_PIXEL(f, 48, 48, BLUE);
   EXPECT_PIXEL(f, 0, 0, RED);
   EXPECT_PIXEL(f, 63, 63, BLUE);

   // Linear W fog: a projection whose w is the view depth, the quad at w = 2,
   // fog from 0 to 4: halfway to white.
   D3DMATRIX proj = {};
   proj._11 = proj._22 = 1.0f;
   proj._33 = 0.5f;
   proj._34 = 1.0f;
   dev->SetTransform(D3DTS_PROJECTION, &proj);
   float start = 0.0f, end = 4.0f;
   dev->SetRenderState(D3DRS_FOGENABLE, TRUE);
   dev->SetRenderState(D3DRS_FOGCOLOR, WHITE);
   dev->SetRenderState(D3DRS_FOGTABLEMODE, D3DFOG_LINEAR);
   dev->SetRenderState(D3DRS_FOGSTART, *(DWORD *) &start);
   dev->SetRenderState(D3DRS_FOGEND, *(DWORD *) &end);
   dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, GRAY, 1.0f, 0);
   dev->BeginScene();
   s.Draw({{-2, 2, 2, -2, 2.0f, WHITE}});
   dev->EndScene();
   Present(dev);
   f = ReadPresented();
   EXPECT_PIXEL(f, 16, 16, 0xffff8080);
   EXPECT_PIXEL(f, 16, 48, 0xff80ff80);
   EXPECT_PIXEL(f, 48, 16, GRAY);   // discarded fragments get no fog

   D3DMATRIX identity = {};
   identity._11 = identity._22 = identity._33 = identity._44 = 1.0f;
   dev->SetTransform(D3DTS_PROJECTION, &identity);
   dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
   dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
   dev->SetTexture(0, nullptr);
   CHECK(tex->Release() == 0);
}

// Depth test, depth bias and cull winding, untextured (an empty stage is white).
void TestDepthAndCulling(Scene &s)
{
   IDirect3DDevice9 *dev = s.dev;
   dev->SetTexture(0, nullptr);
   dev->SetRenderState(D3DRS_ZENABLE, TRUE);
   dev->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
   dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, GRAY, 1.0f, 0);
   dev->BeginScene();
   s.Draw({{-1, 1, 1, -1, 0.5f, RED}});
   s.Draw({{-1, 1, 1, -1, 0.7f, GREEN}});   // behind: hidden
   s.Draw({{-1, 1, 0, -1, 0.3f, BLUE}});    // in front, left half
   // Behind the red at 0.6, but a bias of -0.2 brings it to 0.4: right half.
   float bias = -0.2f;
   dev->SetRenderState(D3DRS_DEPTHBIAS, *(DWORD *) &bias);
   s.Draw({{0, 1, 1, 0, 0.6f, YELLOW}});
   bias = 0.0f;
   dev->SetRenderState(D3DRS_DEPTHBIAS, *(DWORD *) &bias);
   dev->EndScene();
   Present(dev);
   Frame f = ReadPresented();
   EXPECT_PIXEL(f, 16, 32, BLUE);
   EXPECT_PIXEL(f, 48, 48, RED);
   EXPECT_PIXEL(f, 48, 16, YELLOW);

   // The quads' first triangle runs top left, bottom left, top right:
   // counterclockwise on screen.  D3DCULL_CCW culls it, D3DCULL_CW keeps it.
   dev->SetRenderState(D3DRS_ZENABLE, FALSE);
   dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, GRAY, 1.0f, 0);
   dev->BeginScene();
   dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
   s.Draw({{-1, 1, 0, -1, 0.5f, RED}});
   dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_CW);
   s.Draw({{0, 1, 1, -1, 0.5f, GREEN}});
   dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
   dev->EndScene();
   Present(dev);
   f = ReadPresented();
   EXPECT_PIXEL(f, 16, 32, GRAY);
   EXPECT_PIXEL(f, 48, 32, GREEN);
   dev->SetRenderState(D3DRS_ZENABLE, TRUE);
}

// Draws read only what they need from buffers locked whole with DISCARD: quads
// spread over a 50000-vertex buffer, drawn one by one (uploads grow), base
// vertices, a second discard, and a lock without discard changing one quad.
void TestBufferUploads(Scene &s)
{
   IDirect3DDevice9 *dev = s.dev;
   dev->SetTexture(0, nullptr);
   std::vector<Quad> quads;
   for (int k = 0; k < 32; k++)
   {
      float x0 = -1 + k * (2.0f / 32), x1 = x0 + 2.0f / 32;
      DWORD color = 0xff000000 | (DWORD) (k * 8) << 16 | 0x40;
      quads.push_back({x0, 1, x1, -1, 0.5f, color, {0, 0}, {1, 1}, (UINT) (k * 1500), (UINT) (k * 1500)});
   }
   dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, GRAY, 1.0f, 0);
   dev->BeginScene();
   s.Draw(quads);
   dev->EndScene();
   Present(dev);
   Frame f = ReadPresented();
   for (int k = 0; k < 32; k++)
      EXPECT_PIXEL(f, 2 * k + 1, 32, 0xff000040 | (DWORD) (k * 8) << 16);

   dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, GRAY, 1.0f, 0);
   dev->BeginScene();
   s.Draw({{-1, 1, 1, -1, 0.5f, YELLOW, {0, 0}, {1, 1}, 40000, 30000}});
   // A new discard: the same vertex range now holds other data.
   s.Draw({{-1, 1, 0, -1, 0.4f, CYAN, {0, 0}, {1, 1}, 40000, 30000}});
   dev->EndScene();
   Present(dev);
   f = ReadPresented();
   EXPECT_PIXEL(f, 16, 32, CYAN);
   EXPECT_PIXEL(f, 48, 32, YELLOW);

   // Without discard: rewrite the colors of the quad last drawn, draw again.
   DWORD *c;
   CHECK(s.bgra->Lock(40000 * sizeof(DWORD), 4 * sizeof(DWORD), (void **) &c, 0) == D3D_OK);
   for (int i = 0; i < 4; i++)
      c[i] = MAGENTA;
   s.bgra->Unlock();
   dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, GRAY, 1.0f, 0);
   dev->BeginScene();
   CHECK(dev->DrawIndexedPrimitive(D3DPT_TRIANGLESTRIP, 40000, 30000, 4, 30000, 2) == D3D_OK);
   dev->EndScene();
   Present(dev);
   f = ReadPresented();
   EXPECT_PIXEL(f, 16, 32, MAGENTA);
   EXPECT_PIXEL(f, 48, 32, GRAY);
}

// Two texture stages: stage 1 modulates with a second texture.
void TestTwoStages(Scene &s)
{
   IDirect3DDevice9 *dev = s.dev;
   IDirect3DTexture9 *t0 = MakeTexture(dev, 1, 1, {0xffff8040});
   IDirect3DTexture9 *t1 = MakeTexture(dev, 1, 1, {0xff8080ff});
   dev->SetTexture(0, t0);
   dev->SetTexture(1, t1);
   dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_MODULATE);
   dev->SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_TEXTURE);
   dev->SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_CURRENT);
   dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, GRAY, 1.0f, 0);
   dev->BeginScene();
   s.Draw({FULL}, true);
   dev->EndScene();
   Present(dev);
   Frame f = ReadPresented();
   EXPECT_PIXEL(f, 32, 32, 0xff804040);

   dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_MODULATE2X);
   dev->BeginScene();
   s.Draw({FULL}, true);
   dev->EndScene();
   Present(dev);
   f = ReadPresented();
   EXPECT_PIXEL(f, 32, 32, 0xffff8080);

   dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
   dev->SetTexture(0, nullptr);
   dev->SetTexture(1, nullptr);
   t0->Release();
   t1->Release();
}

// Render to a texture, sample it, StretchRect, and Present a part of the frame
// to a destination rectangle.
void TestRenderTargets(Scene &s)
{
   IDirect3DDevice9 *dev = s.dev;
   IDirect3DTexture9 *rt = nullptr, *copy = nullptr;
   CHECK(dev->CreateTexture(32, 32, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &rt, nullptr) ==
         D3D_OK);
   CHECK(dev->CreateTexture(64, 64, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &copy, nullptr) ==
         D3D_OK);
   D3DLOCKED_RECT locked;
   CHECK(rt->LockRect(0, &locked, nullptr, 0) == D3DERR_INVALIDCALL);

   IDirect3DSurface9 *back = nullptr, *depth = nullptr, *rtSurface = nullptr, *copySurface = nullptr;
   CHECK(dev->GetRenderTarget(0, &back) == D3D_OK);
   CHECK(dev->GetDepthStencilSurface(&depth) == D3D_OK);
   CHECK(rt->GetSurfaceLevel(0, &rtSurface) == D3D_OK);
   CHECK(copy->GetSurfaceLevel(0, &copySurface) == D3D_OK);
   D3DSURFACE_DESC desc;
   CHECK(back->GetDesc(&desc) == D3D_OK && desc.Width == SIZE && desc.Height == SIZE);

   dev->SetTexture(0, nullptr);
   dev->BeginScene();
   CHECK(dev->SetRenderTarget(0, rtSurface) == D3D_OK);
   D3DVIEWPORT9 vp;
   CHECK(dev->GetViewport(&vp) == D3D_OK && vp.Width == 32 && vp.Height == 32);
   dev->Clear(0, nullptr, D3DCLEAR_TARGET, MAGENTA, 1.0f, 0);
   s.Draw({{-1, 1, 1, 0, 0.5f, RED}});   // the top half
   CHECK(dev->SetRenderTarget(0, back) == D3D_OK);
   CHECK(dev->SetDepthStencilSurface(depth) == D3D_OK);
   dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, GRAY, 1.0f, 0);
   dev->SetTexture(0, rt);
   s.Draw({FULL});
   dev->EndScene();
   Present(dev);
   Frame f = ReadPresented();
   EXPECT_PIXEL(f, 32, 8, RED);
   EXPECT_PIXEL(f, 32, 56, MAGENTA);

   // Part of the frame, the top rows red, to a rectangle of the window.
   RECT src = {0, 24, 64, 40}, dst = {10, 20, 74, 36};
   Present(dev, &src, &dst);
   CHECK(Presented().width == 64 && Presented().height == 16);
   CHECK(Presented().dest.left == 10 && Presented().dest.top == 20 && Presented().dest.right == 74 &&
         Presented().dest.bottom == 36);
   f = ReadPresented();
   EXPECT_PIXEL(f, 5, 2, RED);
   EXPECT_PIXEL(f, 5, 13, MAGENTA);

   // The back buffer's top left quarter into a texture, drawn back flipped
   // nowhere: the lower half of the screen shows the quarter stretched.
   RECT quarter = {0, 0, 32, 32};
   CHECK(dev->StretchRect(back, &quarter, copySurface, &quarter, D3DTEXF_NONE) == D3D_OK);
   dev->SetTexture(0, copy);
   dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, GRAY, 1.0f, 0);
   dev->BeginScene();
   s.Draw({{-1, 1, 1, -1, 0.5f, WHITE, {0, 0}, {0.5f, 0.5f}}});
   dev->EndScene();
   Present(dev);
   f = ReadPresented();
   EXPECT_PIXEL(f, 32, 32, RED);   // all of the quarter is red

   dev->SetTexture(0, nullptr);
   back->Release();
   depth->Release();
   rtSurface->Release();
   copySurface->Release();
   CHECK(rt->Release() == 0);
   CHECK(copy->Release() == 0);
}

// System memory texture (A1R5G5B5) copied to a default one with UpdateTexture;
// a managed texture locked twice keeps what was written.
void TestTextureUploads(Scene &s)
{
   IDirect3DDevice9 *dev = s.dev;
   IDirect3DTexture9 *sys = nullptr, *final = nullptr;
   CHECK(dev->CreateTexture(2, 1, 1, 0, D3DFMT_A1R5G5B5, D3DPOOL_SYSTEMMEM, &sys, nullptr) == D3D_OK);
   D3DLOCKED_RECT r;
   CHECK(sys->LockRect(0, &r, nullptr, 0) == D3D_OK);
   CHECK(r.Pitch == 4);
   ((WORD *) r.pBits)[0] = 0xfc00;   // opaque red
   ((WORD *) r.pBits)[1] = 0x03e0;   // transparent green
   CHECK(sys->UnlockRect(0) == D3D_OK);
   CHECK(dev->CreateTexture(2, 1, 1, 0, D3DFMT_A1R5G5B5, D3DPOOL_DEFAULT, &final, nullptr) == D3D_OK);
   CHECK(final->AddDirtyRect(nullptr) == D3D_OK);
   CHECK(dev->UpdateTexture(sys, final) == D3D_OK);
   CHECK(sys->Release() == 0);

   dev->SetTexture(0, final);
   dev->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
   dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, GRAY, 1.0f, 0);
   dev->BeginScene();
   s.Draw({FULL});
   dev->EndScene();
   Present(dev);
   Frame f = ReadPresented();
   EXPECT_PIXEL(f, 16, 32, RED);
   EXPECT_PIXEL(f, 48, 32, GRAY);
   dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
   dev->SetTexture(0, nullptr);
   final->Release();

   IDirect3DTexture9 *managed = MakeTexture(dev, 4, 4, std::vector<DWORD>(16, CYAN));
   CHECK(managed->LockRect(0, &r, nullptr, D3DLOCK_READONLY) == D3D_OK);
   CHECK(((DWORD *) r.pBits)[5] == CYAN);
   managed->UnlockRect(0);
   RECT part = {1, 1, 3, 3};
   CHECK(managed->LockRect(0, &r, &part, 0) == D3D_OK);
   ((DWORD *) r.pBits)[0] = YELLOW;   // texel (1, 1)
   managed->UnlockRect(0);
   CHECK(managed->LockRect(0, &r, nullptr, D3DLOCK_READONLY) == D3D_OK);
   CHECK(((DWORD *) r.pBits)[5] == YELLOW && ((DWORD *) r.pBits)[6] == CYAN);
   managed->UnlockRect(0);
   D3DSURFACE_DESC desc;
   CHECK(managed->GetLevelDesc(0, &desc) == D3D_OK && desc.Width == 4 && desc.Format == D3DFMT_A8R8G8B8 &&
         desc.Pool == D3DPOOL_MANAGED);
   managed->Release();
}

// d3d9.h only declares its IIDs.
const GUID kIID_IUnknown = {0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
const GUID kIID_IDirect3DTexture9 = {0x85c31227, 0x3de5, 0x4f00, {0x9b, 0x3a, 0xf1, 0x1a, 0xc3, 0x8c, 0x18, 0xb5}};
const GUID kIID_IDirect3DDevice9 = {0xd0223b96, 0xbf7a, 0x43fd, {0x92, 0xbd, 0xa4, 0x3b, 0x0d, 0x82, 0xb9, 0xeb}};

// COM behaviour: reference counts, QueryInterface, the unimplemented rest.
void TestCom(Scene &s)
{
   IDirect3DDevice9 *dev = s.dev;
   IDirect3DTexture9 *tex = MakeTexture(dev, 1, 1, {WHITE});
   IDirect3DSurface9 *level = nullptr;
   CHECK(tex->GetSurfaceLevel(0, &level) == D3D_OK);
   CHECK(tex->AddRef() == 3);   // its own, the surface's, this one
   CHECK(tex->Release() == 2);
   IDirect3DTexture9 *container = nullptr;
   CHECK(level->GetContainer(kIID_IDirect3DTexture9, (void **) &container) == D3D_OK && container == tex);
   container->Release();
   IUnknown *unknown = nullptr;
   CHECK(tex->QueryInterface(kIID_IUnknown, (void **) &unknown) == S_OK && unknown != nullptr);
   if (unknown != nullptr)
      unknown->Release();
   CHECK(tex->QueryInterface(kIID_IDirect3DDevice9, (void **) &unknown) == E_NOINTERFACE);
   IDirect3DDevice9 *owner = nullptr;
   CHECK(tex->GetDevice(&owner) == D3D_OK && owner == dev);
   owner->Release();
   CHECK(level->Release() == 1);
   CHECK(tex->Release() == 0);

   IDirect3DCubeTexture9 *cube = nullptr;
   CHECK(dev->CreateCubeTexture(16, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &cube, nullptr) == D3DERR_INVALIDCALL);
   CHECK(dev->SetFVF(D3DFVF_XYZ) == D3DERR_INVALIDCALL);
   CHECK(dev->Reset(nullptr) == D3DERR_INVALIDCALL);
   CHECK(dev->TestCooperativeLevel() == D3D_OK);
   D3DCAPS9 caps;
   CHECK(dev->GetDeviceCaps(&caps) == D3D_OK);
   CHECK(caps.MaxTextureBlendStages >= 2 && caps.MaxSimultaneousTextures >= 2 && caps.MaxStreams > 0);
   CHECK((caps.RasterCaps & (D3DPRASTERCAPS_FOGTABLE | D3DPRASTERCAPS_ZFOG)) ==
         (D3DPRASTERCAPS_FOGTABLE | D3DPRASTERCAPS_ZFOG));
   CHECK(caps.MaxTextureWidth >= 2048);
   DWORD value = 0;
   CHECK(dev->GetRenderState(D3DRS_CULLMODE, &value) == D3D_OK && value == D3DCULL_NONE);
}

// A device created with 4 samples renders and resolves on Present.
void TestMultisample(IDirect3D9 *d3d)
{
   Scene s;
   CHECK(s.Create(d3d, D3DMULTISAMPLE_4_SAMPLES));
   if (s.dev == nullptr)
      return;
   s.dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, GRAY, 1.0f, 0);
   s.dev->BeginScene();
   s.Draw({{-1, 1, 0, -1, 0.5f, GREEN}});
   s.dev->EndScene();
   Present(s.dev);
   Frame f = ReadPresented();
   EXPECT_PIXEL(f, 16, 32, GREEN);
   EXPECT_PIXEL(f, 48, 32, GRAY);
   s.Release();
   CHECK(s.dev->Release() == 0);
}

// The device's window destroyed, and its surface with it: the device is lost
// from then on, draws nothing, and asks for a reset (the client then creates a
// new device).
void TestLost(IDirect3D9 *d3d)
{
   Scene s;
   CHECK(s.Create(d3d, D3DMULTISAMPLE_NONE));
   if (s.dev == nullptr)
      return;
   CHECK(s.dev->TestCooperativeLevel() == D3D_OK);
   DestroyWindow(WINDOW);
   CHECK(s.dev->TestCooperativeLevel() == D3DERR_DEVICENOTRESET);
   CHECK(s.dev->Clear(0, nullptr, D3DCLEAR_TARGET, GRAY, 1.0f, 0) == D3D_OK);
   CHECK(s.dev->Present(nullptr, nullptr, nullptr, nullptr) == D3DERR_DEVICELOST);
   s.Release();
   CHECK(s.dev->Release() == 0);
}

#endif  // !__APPLE__

}  // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int)
{
#ifdef __APPLE__
   printf("d3d9: skipped (the headless host has no OpenGL on macOS)\n");
   return 0;
#else
   if (!w32::headless::Running())
   {
      printf("d3d9: skipped (needs the headless host)\n");
      return 0;
   }
   WNDCLASSA wc = {};
   wc.lpfnWndProc = DefWindowProcA;
   wc.hInstance = GetModuleHandleA(nullptr);
   wc.lpszClassName = "D3D9Test";
   RegisterClassA(&wc);
   WINDOW = CreateWindowExA(0, "D3D9Test", "", WS_POPUP, 0, 0, 128, 128, nullptr, nullptr, wc.hInstance, nullptr);
   CHECK(WINDOW != nullptr);

   IDirect3D9 *d3d = Direct3DCreate9(D3D_SDK_VERSION);
   CHECK(d3d != nullptr);
   if (d3d == nullptr)
      return 1;
   CHECK(d3d->CheckDeviceType(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, D3DFMT_A8R8G8B8, TRUE) == D3D_OK);
   DWORD quality = 0;
   CHECK(d3d->CheckDeviceMultiSampleType(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_A8R8G8B8, TRUE,
                                         D3DMULTISAMPLE_16_SAMPLES, &quality) == D3D_OK &&
         quality >= 1);

   Scene s;
   CHECK(s.Create(d3d, D3DMULTISAMPLE_NONE));
   if (s.dev == nullptr)
      return 1;
   D3DADAPTER_IDENTIFIER9 id;
   CHECK(d3d->GetAdapterIdentifier(D3DADAPTER_DEFAULT, 0, &id) == D3D_OK && id.Description[0] != 0);

   TestTexturedAlphaTest(s);
   TestDepthAndCulling(s);
   TestBufferUploads(s);
   TestTwoStages(s);
   TestRenderTargets(s);
   TestTextureUploads(s);
   TestCom(s);

   // A resource outliving its device keeps working as an object.
   IDirect3DTexture9 *survivor = MakeTexture(s.dev, 1, 1, {WHITE});
   s.Release();
   CHECK(s.dev->Release() == 0);
   IDirect3DDevice9 *gone = nullptr;
   CHECK(survivor->GetDevice(&gone) == D3DERR_INVALIDCALL);
   CHECK(survivor->Release() == 0);

   TestMultisample(d3d);
   TestLost(d3d);
   CHECK(d3d->Release() == 0);

   if (gFailures)
   {
      printf("d3d9: %d failures\n", gFailures);
      return 1;
   }
   printf("d3d9: all passed\n");
   return 0;
#endif
}
