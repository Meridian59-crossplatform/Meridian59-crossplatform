/*
 * shaders.cpp:  The device's one shader program, which emulates the
 *   fixed-function pipeline the client uses: its GLSL sources, compiled and
 *   linked, and its uniforms located.
 */

#include "domain/win32.h"
#include "domain/d3d9/d3d9_impl.h"

#include <cstdio>

namespace w32::d3d9 {

namespace {

const char *VERTEX_SHADER = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec4 aColor;
layout(location = 2) in vec2 aTex0;
layout(location = 3) in vec2 aTex1;

uniform mat4 uWorld;
uniform mat4 uView;
uniform mat4 uProj;
uniform float uDepthBias;
// Elements the vertex declaration lacks read as opaque white and (0, 0).
uniform bool uHasColor;
uniform bool uHasTexCoord0;
uniform bool uHasTexCoord1;

out vec4 vColor;
out vec2 vTex0;
out vec2 vTex1;
out float vFogDepth;

void main()
{
   // Direct3D row vectors: v * World * View * Proj, with the matrices uploaded as stored.
   vec4 clip = uProj * (uView * (uWorld * vec4(aPosition, 1.0)));
   vFogDepth = clip.w;
   clip.z = 2.0 * (clip.z + uDepthBias * clip.w) - clip.w;   // 0..w depth to -w..w
   clip.y = -clip.y;                                          // row 0 at the top
   gl_Position = clip;
   vColor = uHasColor ? aColor : vec4(1.0);
   vTex0 = uHasTexCoord0 ? aTex0 : vec2(0.0);
   vTex1 = uHasTexCoord1 ? aTex1 : vec2(0.0);
}
)";

const char *FRAGMENT_SHADER = R"(#version 330 core
in vec4 vColor;
in vec2 vTex0;
in vec2 vTex1;
in float vFogDepth;

uniform sampler2D uTex0;
uniform sampler2D uTex1;
uniform bool uHasTex0;
uniform bool uHasTex1;
// Per stage: op, arg1, arg2, for color and for alpha
uniform ivec3 uColorStage0;
uniform ivec3 uAlphaStage0;
uniform ivec3 uColorStage1;
uniform ivec3 uAlphaStage1;

uniform bool uAlphaTest;
uniform int uAlphaFunc;
uniform float uAlphaRef;

uniform bool uFog;
uniform vec3 uFogColor;
uniform float uFogStart;
uniform float uFogEnd;

out vec4 fragColor;

const int OP_DISABLE = 1, OP_SELECTARG1 = 2, OP_SELECTARG2 = 3, OP_MODULATE = 4,
          OP_MODULATE2X = 5, OP_MODULATE4X = 6, OP_ADD = 7;
const int ARG_DIFFUSE = 0, ARG_CURRENT = 1, ARG_TEXTURE = 2;

vec4 arg(int a, vec4 diffuse, vec4 current, vec4 tex)
{
   if (a == ARG_TEXTURE) return tex;
   if (a == ARG_CURRENT) return current;
   return diffuse;
}

vec4 combine(int op, vec4 a1, vec4 a2)
{
   if (op == OP_SELECTARG1) return a1;
   if (op == OP_SELECTARG2) return a2;
   if (op == OP_MODULATE) return a1 * a2;
   if (op == OP_MODULATE2X) return clamp(a1 * a2 * 2.0, 0.0, 1.0);
   if (op == OP_MODULATE4X) return clamp(a1 * a2 * 4.0, 0.0, 1.0);
   if (op == OP_ADD) return clamp(a1 + a2, 0.0, 1.0);
   return a1;
}

bool compare(int func, float a, float ref)
{
   if (func == 1) return false;
   if (func == 2) return a < ref;
   if (func == 3) return a == ref;
   if (func == 4) return a <= ref;
   if (func == 5) return a > ref;
   if (func == 6) return a != ref;
   if (func == 7) return a >= ref;
   return true;
}

void main()
{
   // An empty stage samples opaque white.
   vec4 tex0 = uHasTex0 ? texture(uTex0, vTex0) : vec4(1.0);
   vec4 tex1 = uHasTex1 ? texture(uTex1, vTex1) : vec4(1.0);
   vec4 current = vColor;

   if (uColorStage0.x != OP_DISABLE)
   {
      vec3 c = combine(uColorStage0.x, arg(uColorStage0.y, vColor, current, tex0),
                                       arg(uColorStage0.z, vColor, current, tex0)).rgb;
      float a = current.a;
      if (uAlphaStage0.x != OP_DISABLE)
         a = combine(uAlphaStage0.x, arg(uAlphaStage0.y, vColor, current, tex0),
                                     arg(uAlphaStage0.z, vColor, current, tex0)).a;
      current = vec4(c, a);

      if (uColorStage1.x != OP_DISABLE)
      {
         vec3 c1 = combine(uColorStage1.x, arg(uColorStage1.y, vColor, current, tex1),
                                           arg(uColorStage1.z, vColor, current, tex1)).rgb;
         float a1 = current.a;
         if (uAlphaStage1.x != OP_DISABLE)
            a1 = combine(uAlphaStage1.x, arg(uAlphaStage1.y, vColor, current, tex1),
                                         arg(uAlphaStage1.z, vColor, current, tex1)).a;
         current = vec4(c1, a1);
      }
   }

   if (uAlphaTest && !compare(uAlphaFunc, floor(current.a * 255.0 + 0.5), uAlphaRef))
      discard;

   if (uFog)
   {
      float f = clamp((uFogEnd - vFogDepth) / (uFogEnd - uFogStart), 0.0, 1.0);
      current.rgb = mix(uFogColor, current.rgb, f);
   }

   fragColor = current;
}
)";

GLuint CompileShader(const GL &gl, GLenum kind, const char *source)
{
   GLuint shader = gl.CreateShader(kind);
   gl.ShaderSource(shader, 1, &source, nullptr);
   gl.CompileShader(shader);
   GLint ok = 0;
   gl.GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
   if (!ok)
   {
      char log[2048];
      gl.GetShaderInfoLog(shader, sizeof(log), nullptr, log);
      fprintf(stderr, "d3d9: shader compile failed: %s\n", log);
   }
   return shader;
}

}  // namespace

bool Device::CreateProgram()
{
   GLuint vs = CompileShader(gl, GL_VERTEX_SHADER, VERTEX_SHADER);
   GLuint fs = CompileShader(gl, GL_FRAGMENT_SHADER, FRAGMENT_SHADER);
   program = gl.CreateProgram();
   gl.AttachShader(program, vs);
   gl.AttachShader(program, fs);
   gl.LinkProgram(program);
   gl.DeleteShader(vs);
   gl.DeleteShader(fs);
   GLint linked = 0;
   gl.GetProgramiv(program, GL_LINK_STATUS, &linked);
   if (!linked)
   {
      char log[2048];
      gl.GetProgramInfoLog(program, sizeof(log), nullptr, log);
      fprintf(stderr, "d3d9: program link failed: %s\n", log);
      return false;
   }

   auto loc = [&](const char *name) { return gl.GetUniformLocation(program, name); };
   u.world = loc("uWorld");
   u.view = loc("uView");
   u.proj = loc("uProj");
   u.depthBias = loc("uDepthBias");
   u.tex0 = loc("uTex0");
   u.tex1 = loc("uTex1");
   u.hasTex0 = loc("uHasTex0");
   u.hasTex1 = loc("uHasTex1");
   u.colorStage0 = loc("uColorStage0");
   u.alphaStage0 = loc("uAlphaStage0");
   u.colorStage1 = loc("uColorStage1");
   u.alphaStage1 = loc("uAlphaStage1");
   u.alphaTest = loc("uAlphaTest");
   u.alphaFunc = loc("uAlphaFunc");
   u.alphaRef = loc("uAlphaRef");
   u.fog = loc("uFog");
   u.fogColor = loc("uFogColor");
   u.fogStart = loc("uFogStart");
   u.fogEnd = loc("uFogEnd");
   u.hasColor = loc("uHasColor");
   u.hasTexCoord0 = loc("uHasTexCoord0");
   u.hasTexCoord1 = loc("uHasTexCoord1");
   gl.UseProgram(program);
   gl.Uniform1i(u.tex0, 0);
   gl.Uniform1i(u.tex1, 1);
   return true;
}

}  // namespace w32::d3d9
