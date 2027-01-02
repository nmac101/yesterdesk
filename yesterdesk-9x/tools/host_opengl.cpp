// SPDX-License-Identifier: GPL-2.0-or-later
// Direct3D and Glide on OpenGL 2.1. A card of 2005 runs neither the branches nor
// the size of one shader for every state, so every combination of states a
// program uses gets a short shader of its own (FixedFragment, GlideFragment).
// Vertices are prepared in host_opengl_fixed.h, texels in host_opengl_texture.h.
//
// Pictures are kept with their first row at the bottom, where OpenGL starts, so
// rows, viewports and the winding keep the numbers of Direct3D.
#include "host_nouveau.h"
#include "host_opengl.h"
#include "../src/render_profile.h"
#include "host_surface_pixels.h"
#include "host_opengl_fixed.h"
#include "host_opengl_program.h"
#include "host_opengl_texture.h"
#include <GL/gl.h>
#include <GL/glext.h>
#include <GL/glx.h>
#include <array>
#include "host_opengl_transform.h"
#include "host_opengl_front.h"
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
namespace HostOpenGL
{
namespace
{
// OpenGL itself; the names after the bar carry EXT on a driver without
// GL_ARB_framebuffer_object.
#define GL_CALLS(X) \
    X(void, AlphaFunc, (GLenum, GLfloat)) X(void, BindTexture, (GLenum, GLuint)) X(void, BlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum)) \
    X(void, BlendEquationSeparate, (GLenum, GLenum)) X(void, Clear, (GLbitfield)) \
    X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) X(void, ClearDepth, (GLdouble)) \
    X(void, ClearStencil, (GLint)) X(void, ColorMask, (GLboolean, GLboolean, GLboolean, GLboolean)) \
    X(void, CullFace, (GLenum)) X(void, DeleteTextures, (GLsizei, const GLuint *)) X(void, DepthFunc, (GLenum)) \
    X(void, DepthMask, (GLboolean)) X(void, DepthRange, (GLdouble, GLdouble)) X(void, Disable, (GLenum)) \
    X(void, DrawArrays, (GLenum, GLint, GLsizei)) \
    X(void, DrawRangeElements, (GLenum, GLuint, GLuint, GLsizei, GLenum, const void *)) X(void, Enable, (GLenum)) \
    X(void, Flush, ()) X(void, FrontFace, (GLenum)) X(void, GenTextures, (GLsizei, GLuint *)) \
    X(GLenum, GetError, ()) X(void, GetFloatv, (GLenum, GLfloat *)) X(void, GetIntegerv, (GLenum, GLint *)) \
    X(const GLubyte *, GetString, (GLenum)) X(void, PixelStorei, (GLenum, GLint)) \
    X(void, PolygonMode, (GLenum, GLenum)) X(void, PolygonOffset, (GLfloat, GLfloat)) \
    X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) \
    X(void, Scissor, (GLint, GLint, GLsizei, GLsizei)) X(void, StencilFunc, (GLenum, GLint, GLuint)) \
    X(void, StencilMask, (GLuint)) X(void, StencilOp, (GLenum, GLenum, GLenum)) \
    X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
    X(void, TexImage3D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
    X(void, CompressedTexImage2D, (GLenum, GLint, GLenum, GLsizei, GLsizei, GLint, GLsizei, const void *)) X(void, CompressedTexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLsizei, const void *)) \
    X(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
    X(void, CopyTexSubImage2D, (GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei)) \
    X(void, TexParameteri, (GLenum, GLenum, GLint)) X(void, TexParameterf, (GLenum, GLenum, GLfloat)) \
    X(void, Viewport, (GLint, GLint, GLsizei, GLsizei)) X(void, ActiveTexture, (GLenum)) \
    X(void, BindBuffer, (GLenum, GLuint)) X(void, BufferData, (GLenum, GLsizeiptr, const void *, GLenum)) \
    X(void, BufferSubData, (GLenum, GLintptr, GLsizeiptr, const void *)) \
    X(void, DeleteBuffers, (GLsizei, const GLuint *)) X(void, GenBuffers, (GLsizei, GLuint *)) \
    X(void, AttachShader, (GLuint, GLuint)) X(void, BindAttribLocation, (GLuint, GLuint, const GLchar *)) \
    X(void, CompileShader, (GLuint)) X(GLuint, CreateProgram, ()) X(GLuint, CreateShader, (GLenum)) \
    X(void, DeleteShader, (GLuint)) X(void, DisableVertexAttribArray, (GLuint)) \
    X(void, EnableVertexAttribArray, (GLuint)) X(void, GetProgramiv, (GLuint, GLenum, GLint *)) \
    X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
    X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
    X(GLint, GetUniformLocation, (GLuint, const GLchar *)) X(void, LinkProgram, (GLuint)) \
    X(void, ShaderSource, (GLuint, GLsizei, const GLchar *const *, const GLint *)) \
    X(void, Uniform1i, (GLint, GLint)) X(void, Uniform1f, (GLint, GLfloat)) X(void, Uniform4fv, (GLint, GLsizei, const GLfloat *)) \
    X(void, UseProgram, (GLuint)) \
    X(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *))
#define GL_FRAMEBUFFER_CALLS(X) \
    X(void, BindFramebuffer, (GLenum, GLuint)) X(GLenum, CheckFramebufferStatus, (GLenum)) \
    X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
    X(void, GenFramebuffers, (GLsizei, GLuint *))
struct Calls
{
#define X(result, name, arguments) result(*name) arguments = nullptr;
    GL_CALLS(X) GL_FRAMEBUFFER_CALLS(X)
#undef X
} gl;
struct Glx
{
    decltype(&glXChooseVisual) ChooseVisual;
    decltype(&glXCreateContext) CreateContext;
    decltype(&glXGetCurrentContext) GetCurrentContext;
    decltype(&glXGetCurrentDisplay) GetCurrentDisplay;
    decltype(&glXGetCurrentDrawable) GetCurrentDrawable;
    decltype(&glXMakeCurrent) MakeCurrent;
    decltype(&glXSwapBuffers) SwapBuffers;
    decltype(&glXGetProcAddressARB) GetProcAddress;
} glx;

using Constants = std::vector<Fixed::Vec>;
// What a shader depends on; the rest are constants of it.
struct Key
{
    unsigned v[80] = {};
    bool operator<(const Key &o) const { return memcmp(v, o.v, sizeof v) < 0; }
    bool operator==(const Key &o) const { return !memcmp(v, o.v, sizeof v); }
};
enum { Kind, Stages, AlphaTest, Specular, FogMode, WBuffer, Clip, Colors, Sprite, First }; // of a Key
// How a colour is linear on the screen: by its product with w, or not at all
// where a vertex is behind the eye.
enum { ColorsTimesW, ColorsPerspective };
enum { FixedKind, PackedKind, GlideKind, TransformKind };
enum { VertexProgram = First + 64, PixelShader, Transformed };   // of shaders, from one on
constexpr unsigned PerStage = 8;   // colour op, alpha op, four arguments, texture kind and key, projection

std::string Text(unsigned n) { return std::to_string(n); }
// Where a pixel is in the texture of a stage; within a point sprite the same for all (D3DRS_POINTSPRITEENABLE).
// Not from gl_PointCoord: nouveau puts it into another input on a GeForce 8.
std::string Coordinates(const Key &k, unsigned i)
{
    return k.v[Sprite] ? "#define texcoord" + Text(i) + " (vec4((gl_FragCoord.xy-v_point.xy)*v_point.z+0.5,0.0,1.0))\n" : "varying vec4 texcoord" + Text(i) + ";\n";
}

const std::string Header = "#version 120\nvarying vec4 v_diffuse,v_specular;varying vec2 v_extra;\n";
// A shader of Direct3D 8 or 9 with its loops and branches settled.
struct Shader { HostOpenGL::Program::Glsl120 text; std::string body; };
std::vector<std::unique_ptr<Shader>> shaders;   // a Key names them by position, from one on
std::string ProgramVertex(const Key &k, unsigned constants)
{
    const Shader &shader = *shaders[k.v[VertexProgram] - 1];
    const auto &text = shader.text;
    std::string s = Header + "uniform vec4 viewport,points;\n";
    if (constants) s += "uniform vec4 vk[" + Text(constants) + "];\n#define K_LAST " + Text(constants - 1) + "\n";
    s += HostOpenGL::Program::Helpers120;
    for (unsigned i = 0; i < 16; ++i) if (text.inputs & (1u << i)) s += "attribute vec4 v_" + Text(i) + ";\n";
    for (unsigned i = 0; i < k.v[Stages]; ++i) s += "varying vec4 texcoord" + Text(i) + ";\n";
    s += "void main(){\nvec4 oPos=vec4(0.0,0.0,0.0,1.0),oFog=vec4(1.0),oPts=vec4(points.x),oD_0=vec4(1.0),oD_1=vec4(0.0);\n" + shader.body +
         "vec4 p=oPos;v_extra=vec2(p.w!=0.0?p.z/p.w:0.0,p.w);p.x+=p.w*viewport.x;p.y=p.w*viewport.y-p.y;\n"
         "v_diffuse=clamp(oD_0,0.0,1.0);v_specular=clamp(oD_1,0.0,1.0);gl_PointSize=clamp(oPts.x,points.y,points.z);\n";
    if (k.v[FogMode] == 1) s += "v_specular.a=oFog.x;\n";
    for (unsigned i = 0; i < k.v[Stages]; ++i)
        s += "texcoord" + Text(i) + "=" + (text.outputs & (1u << i) ? "oT_" + Text(i) : std::string("vec4(0.0,0.0,0.0,1.0)")) + ";\n";
    return s + "gl_Position=vec4(p.xy,2.0*p.z-p.w,p.w);}\n";
}
std::string VertexShader(const Key &k)
{
    const bool packed = k.v[Kind] == PackedKind, glide = k.v[Kind] == GlideKind;
    const unsigned stages = k.v[Stages];
    std::string s = Header + "attribute vec4 position,color,secondary;attribute vec2 extra;\n";
    for (unsigned i = 0; i < stages; ++i) s += "attribute vec4 coords" + Text(i) + ";varying vec4 texcoord" + Text(i) + ";\n";
    if (k.v[Clip]) s += "attribute vec3 clip0,clip1;varying vec3 v_clip0,v_clip1;\n";
    s += "void main(){vec4 p=position;\n";
    if (packed) s += "p.y=-p.y;vec4 d=color.bgra,e=secondary.bgra;v_extra=vec2(p.w!=0.0?p.z/p.w:0.0,p.w);\n";
    else s += "vec4 d=color,e=secondary;v_extra=vec2(extra.x,p.w);gl_PointSize=extra.y;\n";
    s += k.v[Colors] == ColorsTimesW && !glide ? "v_diffuse=d*p.w;v_specular=e*p.w;\n" : "v_diffuse=d;v_specular=e;\n";
    for (unsigned i = 0; i < stages; ++i) s += "texcoord" + Text(i) + "=coords" + Text(i) + ";\n";
    if (k.v[Clip]) s += "v_clip0=clip0;v_clip1=clip1;\n";
    // Direct3D's depth runs from 0 to w.
    return s + "gl_Position=vec4(p.xy,2.0*p.z-p.w,p.w);}\n";
}
// Constants of the fixed function: factor, fog colour, fog (start, end, density,
// alpha reference), W range, then bump matrix and luminance of each stage.
std::string Argument(unsigned argument)
{
    static const char *const sources[] = {"diffuse", "current", "tex", "c[0]", "specular"};
    std::string e = (argument & 15) < 5 ? sources[argument & 15] : "current";
    if (argument & 32) e = "vec4(" + e + ".a)";
    if (argument & 16) e = "(1.0-" + e + ")";
    return e;
}
// D3DTOP_ of the arguments a and b, as operate() of linux_basic.frag.
const char *Operation(unsigned op)
{
    switch (op)
    {
    case 2: return "a";
    case 3: return "b";
    case 4: return "a*b";
    case 5: return "a*b*2.0";
    case 6: return "a*b*4.0";
    case 7: return "a+b";
    case 8: return "a+b-0.5";
    case 9: return "(a+b-0.5)*2.0";
    case 10: return "a-b";
    case 11: return "a+b-a*b";
    case 12: return "mix(b,a,diffuse.a)";
    case 13: return "mix(b,a,tex.a)";
    case 14: return "mix(b,a,c[0].a)";
    case 15: return "a+b*(1.0-tex.a)";
    case 16: return "mix(b,a,current.a)";
    case 17: return "vec4(current.rgb*tex.a,current.a)";
    case 18: return "vec4(a.rgb+b.rgb*a.a,a.a)";
    case 19: return "vec4(a.rgb*b.rgb+vec3(a.a),a.a)";
    case 20: return "vec4(a.rgb+b.rgb*(1.0-a.a),a.a)";
    case 21: return "vec4((1.0-a.rgb)*b.rgb+vec3(a.a),a.a)";
    case 24: return "vec4(dot(a.rgb*2.0-1.0,b.rgb*2.0-1.0))";
    default: return "current";
    }
}
// Discards the pixel that fails D3DCMP_ `function` of the byte `value`.
std::string Test(unsigned function, const std::string &value, const std::string &reference)
{
    static const char *const passes[] = {"", "<", "==", "<=", ">", "!=", ">="};
    if (function == 1) return "discard;\n";
    if (function < 1 || function > 7) return "";
    return "if(!(floor(clamp(" + value + ",0.0,1.0)*255.0+0.5)" + passes[function - 1] + reference + "))discard;\n";
}
// What follows the colour of a pixel, whether states or a shader made it.
std::string Finish(const Key &k)
{
    std::string s = Test(k.v[AlphaTest], "current.a", "c[2].w");
    if (k.v[Specular]) s += "current.rgb=clamp(current.rgb+specular.rgb,0.0,1.0);\n";
    if (k.v[FogMode])
    {
        static const char *const factors[] = {"specular.a", "exp(-c[2].z*d)", "exp(-c[2].z*c[2].z*d*d)",
                                              "(c[2].y-d)/max(c[2].y-c[2].x,0.000001)"};
        const unsigned mode = k.v[FogMode] - 1;
        s += std::string("{float d=abs(v_extra.x);current.rgb=mix(c[1].rgb,current.rgb,clamp(") + factors[mode > 3 ? 0 : mode] + ",0.0,1.0));}\n";
    }
    s += "gl_FragColor=clamp(current,0.0,1.0);\n";
    if (k.v[WBuffer]) s += "gl_FragDepth=clamp((v_extra.y-c[3].x)/max(c[3].y-c[3].x,0.000001),0.0,1.0);\n";
    return s + "}\n";
}
// Reading the texture of a stage.
std::string Sampling(const Key &k, unsigned stage)
{
    const unsigned *t = k.v + First + stage * PerStage;
    const unsigned kind = t[6] & 255;
    const std::string n = Text(stage), image = "(image" + n + ",", none = "return vec4(0.0,0.0,0.0,1.0);}\n";
    if (!kind) return "vec4 shader_sample_" + n + "(vec4 c,bool p){" + none + "vec4 shader_sample2_" + n + "(vec4 c,int m){" + none;
    const std::string sign = t[6] & 1024 ? "v=(v*255.0-128.0)/127.0;" : t[6] & 512 ? "v.xy=(v.xy*255.0-128.0)/127.0;" : "";
    std::string s = std::string("uniform ") + (kind == 3 ? "sampler3D" : kind == 2 ? "samplerCube" : "sampler2D") + " image" + n + ";\n";
    s += "vec4 shader_sample_" + n + "(vec4 c,bool p){";
    if (kind == 1)
    {
        const std::string q = "c[" + Text(t[7] - 1) + "]";
        s += "vec2 uv=c.xy;" + (t[7] > 0 && t[7] <= 4 ? "if(p&&" + q + "!=0.0)uv/=" + q + ";" : std::string()) + "vec4 v=texture2D" + image + "uv);";
    }
    else s += std::string("vec4 v=") + (kind == 2 ? "textureCube" : "texture3D") + image + "c.xyz);";
    s += sign + "return v;}\nvec4 shader_sample2_" + n + "(vec4 c,int m){";
    // A pixel shader 2.0 has no texldl (2).
    if (kind == 1) s += "vec4 v=m==1?texture2D" + image + "c.xy,c.w):texture2D" + image + "c.xy);" + sign + "return v;}\n";
    else s += "return shader_sample_" + n + "(c,false);}\n";
    return s;
}
std::string ProgramFragment(const Key &k)
{
    const Shader &shader = *shaders[k.v[PixelShader] - 1];
    const auto &text = shader.text;
    std::string s = Header + "uniform vec4 c[" + Text(text.bump ? 20 : 4) + "];\n";
    if (text.constants) s += "uniform vec4 pk[" + Text(text.constants) + "];\n#define K_LAST " + Text(text.constants - 1) + "\n";
    s += HostOpenGL::Program::Helpers120;
    for (unsigned i = 0; i < k.v[Stages]; ++i) s += Coordinates(k, i);
    for (unsigned i = 0; i < 8; ++i)
        if (text.samplers & (1u << i))
        {
            s += Sampling(k, i);
            if (!text.bump) continue;
            const std::string n = Text(i), m = "c[" + Text(4 + 2 * i) + "]", l = "c[" + Text(5 + 2 * i) + "]",
                              moved = "a.x+b.x*" + m + ".x+b.y*" + m + ".z,a.y+b.x*" + m + ".y+b.y*" + m + ".w,";
            s += "vec4 texbem_" + n + "(vec4 a,vec4 b,bool lum){vec4 v=shader_sample_" + n + "(vec4(" + moved + "0.0,1.0),false);"
                 "if(lum)v.rgb*=clamp(b.z*" + l + ".x+" + l + ".y,0.0,1.0);return v;}\n"
                 "vec4 bem_" + n + "(vec4 a,vec4 b){return vec4(" + moved + "a.z,a.w);}\n";
        }
    const char *const scale = k.v[Colors] == ColorsTimesW ? "/v_extra.y" : "";
    s += std::string("void main(){\n") + (k.v[Clip] ? "if(any(lessThan(v_clip0,vec3(0.0)))||any(lessThan(v_clip1,vec3(0.0))))discard;\n" : "") +
         "vec4 v0=v_diffuse" + scale + ",v1=v_specular" + scale + ",specular=v1,current;\n" + shader.body;
    if (k.v[Clip]) s.insert(s.find("void main()"), "varying vec3 v_clip0,v_clip1;\n");
    return s + Finish(k);
}
std::string FixedFragment(const Key &k)
{
    const unsigned stages = k.v[Stages];
    std::string s = Header + "uniform vec4 c[" + Text(4 + 2 * stages) + "];\n";
    for (unsigned i = 0; i < stages; ++i)
    {
        const unsigned kind = k.v[First + i * PerStage + 6] & 255;
        s += Coordinates(k, i);
        if (kind) s += std::string("uniform ") + (kind == 3 ? "sampler3D" : kind == 2 ? "samplerCube" : "sampler2D") + " image" + Text(i) + ";\n";
    }
    if (k.v[Clip]) s += "varying vec3 v_clip0,v_clip1;\n";
    s += "void main(){\n";
    if (k.v[Clip]) s += "if(any(lessThan(v_clip0,vec3(0.0)))||any(lessThan(v_clip1,vec3(0.0))))discard;\n";
    const char *const scale = k.v[Colors] == ColorsTimesW ? "/v_extra.y" : "";
    s += std::string("vec4 diffuse=v_diffuse") + scale + ",specular=v_specular" + scale + ",current=diffuse,tex,a,b,rgb;\n"
         "vec2 bump=vec2(0.0);float lum=1.0;\n";
    for (unsigned i = 0; i < stages; ++i)
    {
        const unsigned *t = k.v + First + i * PerStage;
        const unsigned kind = t[6] & 255;
        const std::string n = Text(i), at = "texcoord" + n;
        s += "tex=vec4(1.0);\n";
        if (kind)
        {
            if (kind == 1)
            {
                s += "{vec2 uv=" + at + ".xy;\n";
                if (t[7] > 0 && t[7] <= 4)
                {
                    const std::string q = at + "[" + Text(t[7] - 1) + "]";
                    s += "if(" + q + "!=0.0)uv/=" + q + ";\n";
                }
                s += "tex=texture2D(image" + n + ",uv+bump);}\n";
            }
            else s += "tex=" + std::string(kind == 2 ? "textureCube" : "texture3D") + "(image" + n + "," + at + ".xyz);\n";
            s += "tex.rgb*=lum;\n";
            if (t[6] & 256) s += "if(tex.a<0.5)discard;\n";
        }
        if (t[0] == 22 || t[0] == 23)
        {
            const std::string m = "c[" + Text(4 + 2 * i) + "]", l = "c[" + Text(5 + 2 * i) + "]";
            s += "{vec2 d=(tex.rg*255.0-128.0)/127.0;bump=vec2(d.x*" + m + ".x+d.y*" + m + ".z,d.x*" + m + ".y+d.y*" + m + ".w);}\n";
            s += t[0] == 23 ? "lum=clamp(tex.b*" + l + ".x+" + l + ".y,0.0,1.0);\n" : std::string("lum=1.0;\n");
            continue;
        }
        s += "bump=vec2(0.0);lum=1.0;a=" + Argument(t[2]) + ";b=" + Argument(t[3]) + ";rgb=" + Operation(t[0]) + ";\n";
        if (t[1] <= 1) s += "current=clamp(vec4(rgb.rgb,current.a),0.0,1.0);\n";
        else s += "a=" + Argument(t[4]) + ";b=" + Argument(t[5]) + ";current=clamp(vec4(rgb.rgb,(" + Operation(t[1]) + ").a),0.0,1.0);\n";
    }
    return s + Finish(k);
}
// GR_COMBINE_FUNCTION_ and _FACTOR_, as in linux_glide.frag.
std::string GlideFunction(unsigned function, const std::string &f, const std::string &local, const std::string &other,
                          const std::string &local_alpha, const char *type)
{
    const std::string la = std::string(type) + "(" + local_alpha + ")";
    switch (function)
    {
    case 1: return local;
    case 2: return la;
    case 3: return f + "*" + other;
    case 4: return f + "*" + other + "+" + local;
    case 5: return f + "*" + other + "+" + la;
    case 6: return f + "*(" + other + "-" + local + ")";
    case 7: return f + "*(" + other + "-" + local + ")+" + local;
    case 8: return f + "*(" + other + "-" + local + ")+" + la;
    case 9: return local + "-" + f + "*" + local;
    case 16: return la + "-" + f + "*" + local;
    default: return std::string(type) + "(0.0)";
    }
}
std::string GlideFactor(unsigned factor, const std::string &local, const std::string &other_alpha,
                        const std::string &local_alpha, const std::string &value4, const std::string &value5, const char *type)
{
    const std::string values[] = {"0.0", local, other_alpha, local_alpha, value4, value5, "0.0", "0.0"};
    const std::string v = std::string(type) + "(" + values[factor & 7] + ")";
    return factor & 8 ? "(1.0-" + v + ")" : v;
}
// Constants of Glide: colour 0, colour 1, fog colour, chroma key with the alpha
// reference, depth bias, then scale, detail and size of each texture unit.
constexpr unsigned GlideConstants = 11;
enum { GlideColor = First, GlideAlpha = First + 4, GlideUnits = First + 8, GlideFlags = First + 24, GlideDepth, GlideFog };
std::string GlideFragment(const Key &k)
{
    std::string s = Header + "uniform vec4 c[" + Text(GlideConstants) + "];uniform sampler2D image0,image1,fog_table;\n"
        "varying vec4 texcoord0,texcoord1;\n"
        // The W buffer value of a pixel: a 4.12 floating point number of 1/w.
        "float wdepth(float oow){if(oow>=1.0)return 0.0;if(oow<=0.0)return 65535.0;float e=floor(-log2(oow));\n"
        "if(e>=16.0)return 65535.0;return min(65535.0,e*4096.0+floor((1.0-oow*exp2(e))*8192.0));}\n"
        "void main(){vec4 iterated=clamp(v_diffuse/255.0,0.0,1.0);float z=clamp(v_extra.x,0.0,65535.0);\n"
        "vec4 upstream=vec4(0.0),texel;float detail,part;\n";
    for (int i = 1; i >= 0; --i)
    {
        const unsigned *t = k.v + GlideUnits + i * 8;   // rgb and alpha function and factor, inverts, textured, mipmapped
        const std::string n = Text(unsigned(i)), scale = "c[" + Text(5 + unsigned(i)) + "]", fine = "c[" + Text(7 + unsigned(i)) + "]",
                          size = "c[" + Text(9 + unsigned(i)) + "]";
        // Without a texture a unit whose inputs are all zero passes on zero.
        s += "texel=vec4(0.0);detail=0.0;part=0.0;\n{float lod=0.0;\n";
        auto needs = [&](unsigned value) { return (t[1] & 7) == value || (t[3] & 7) == value; };
        if (t[5])
        {
            s += "vec2 uv=texcoord" + n + ".z!=0.0?texcoord" + n + ".xy/texcoord" + n + ".z*" + scale + ".xy:vec2(0.0);\n";
            s += "texel=texture2D(image" + n + ",uv" + (t[6] ? "," + scale + ".z+" + scale + ".w" : "") + ");\n";
            if (t[6] && (needs(4) || needs(5)))
                s += "vec2 dx=dFdx(uv)*" + size + ".xy,dy=dFdy(uv)*" + size + ".xy;\n"
                     "lod=0.5*log2(max(max(dot(dx,dx),dot(dy,dy)),0.000001))+" + scale + ".z+" + scale + ".w;\n";
        }
        if (needs(4)) s += "detail=clamp((" + fine + ".x-lod*4.0)*exp2(" + fine + ".y)/255.0,0.0," + fine + ".z);\n";
        if (needs(5)) s += "part=fract(lod);\n";
        const std::string f = GlideFactor(t[1], "texel.rgb", "upstream.a", "texel.a", "detail", "part", "vec3"),
                          fa = GlideFactor(t[3], "texel.a", "upstream.a", "texel.a", "detail", "part", "float");
        s += "upstream=clamp(vec4(" + GlideFunction(t[0], f, "texel.rgb", "upstream.rgb", "texel.a", "vec3") + "," +
             GlideFunction(t[2], fa, "texel.a", "upstream.a", "texel.a", "float") + "),0.0,1.0);\n";
        if (t[4] & 1) s += "upstream.rgb=1.0-upstream.rgb;\n";
        if (t[4] & 2) s += "upstream.a=1.0-upstream.a;\n";
        s += "}\n";
    }
    const unsigned *color = k.v + GlideColor, *alpha = k.v + GlideAlpha, flags = k.v[GlideFlags];
    s += "vec4 tex=upstream;\n";
    s += std::string("vec3 color_local=") + (color[2] == 1 ? "c[0].rgb" : color[2] == 2 ? "(tex.a>=0.5?c[0].rgb:iterated.rgb)" : "iterated.rgb") +
         ",color_other=" + (color[3] == 1 ? "tex.rgb" : color[3] == 2 ? "c[1].rgb" : "iterated.rgb") + ";\n";
    s += std::string("float alpha_local=") + (alpha[2] == 1 ? "c[0].a" : alpha[2] == 2 ? "floor(z/256.0)/255.0" : "iterated.a") +
         ",alpha_other=" + (alpha[3] == 1 ? "tex.a" : alpha[3] == 2 ? "c[1].a" : "iterated.a") + ";\n";
    if (flags & 8) s += "if(mod(floor(alpha_other*255.0+0.5),2.0)<0.5)discard;\n";
    if (flags & 4) s += "if(all(equal(floor(color_other*255.0+0.5),c[3].rgb)))discard;\n";
    s += "vec3 rgb=clamp(" + GlideFunction(color[0], GlideFactor(color[1], "color_local", "alpha_other", "alpha_local", "tex.a", "tex.rgb", "vec3"),
                                            "color_local", "color_other", "alpha_local", "vec3") + ",0.0,1.0);\n";
    s += "float alpha=clamp(" + GlideFunction(alpha[0], GlideFactor(alpha[1], "alpha_local", "alpha_other", "alpha_local", "tex.a", "tex.a", "float"),
                                               "alpha_local", "alpha_other", "alpha_local", "float") + ",0.0,1.0);\n";
    if (flags & 1) s += "rgb=1.0-rgb;\n";
    if (flags & 2) s += "alpha=1.0-alpha;\n";
    s += Test(k.v[AlphaTest], "alpha", "c[3].w");
    const unsigned fog = k.v[GlideFog] & 0xff, depth = k.v[GlideDepth];
    const bool w = depth == 2 || depth == 4;
    if (w || fog == 2) s += "float wd=wdepth(v_specular.x);\n";
    if (fog == 4) s += k.v[GlideFog] & 0x100 ? "rgb=c[2].rgb;\n" : "rgb+=c[2].rgb;\n";
    else if (fog)
    {
        // The table's 64 entries lie in a texture whose filter mixes two of them.
        s += std::string("float f=") + (fog == 1 ? "iterated.a" : fog == 3 ? "floor(z/256.0)/255.0"
             : "texture2D(fog_table,vec2((floor(wd)/1024.0+0.5)/64.0,0.5)).r") + ";\n";
        const std::string add = k.v[GlideFog] & 0x200 ? "vec3(0.0)" : "c[2].rgb";
        s += k.v[GlideFog] & 0x100 ? "rgb=f*" + add + ";\n" : "rgb+=f*(" + add + "-rgb);\n";
    }
    s += "gl_FragColor=vec4(clamp(rgb,0.0,1.0),alpha);\n";
    // Without a depth buffer in use the card need not wait for the pixel's depth.
    if (depth) s += std::string("gl_FragDepth=clamp(") + (w ? "wd" : "z") + "+c[4].x,0.0,65535.0)/65535.0;\n";
    return s + "}\n";
}

class OpenGL final : public Gpu::Backend, Fixed::Assembler, Texture::FullPictures
{
  public:
    static constexpr unsigned Pictures = 16;   // a flip chain of three and the textures a frame draws into: one that has to leave goes through memory
    // Where the texels of a picture are for now (Prepare).
    struct Moved { const unsigned char *bits, *at; };

  private:
    struct Color
    {
        GLuint texture = 0;
        Gpu::Surface surface;
        int width = 0, height = 0;
        bool invalid = true, dirty = false, dither = false, told = false;   // told: the textures of these bytes know they are old
        int drawn[4] = {};   // left, top, right and bottom of what the bytes lack while dirty
        unsigned long long used = 0;
        void Draw(int left, int top, int right, int bottom)
        {
            if (left >= right || top >= bottom) return;
            if (!dirty) { drawn[0] = left; drawn[1] = top; drawn[2] = right; drawn[3] = bottom; }
            drawn[0] = std::min(drawn[0], left);
            drawn[1] = std::min(drawn[1], top);
            drawn[2] = std::max(drawn[2], right);
            drawn[3] = std::max(drawn[3], bottom);
            dirty = true;
            told = false;
        }
    } colors[Pictures], *target = nullptr;
    // Depth and stencil of a target's size. A buffer of an OpenGL context
    // exists nowhere else (gpu_only_depth) and stays until it is forgotten.
    struct Depth
    {
        GLuint texture = 0;
        Gpu::Surface surface;
        int width = 0, height = 0;
        bool invalid = true, dirty = false;
        unsigned long long used = 0;
    };
    std::vector<std::unique_ptr<Depth>> depths;
    Depth *depth = nullptr;
    struct Image
    {
        GLuint texture = 0;
        GLenum kind = 0;
        GLint format = 0;
        Gpu::Surface surface;
        bool current = false;
        std::array<unsigned, 9> sampler = {{~0u}};
    };
    struct ImageKey
    {
        unsigned owner, handle;
        const unsigned char *bits;
        bool operator==(const ImageKey &o) const { return owner == o.owner && handle == o.handle && bits == o.bits; }
    };
    struct ImageHash
    {
        size_t operator()(const ImageKey &k) const
        { return std::hash<const void *>{}(k.bits) ^ (size_t(k.owner) * size_t(0x9e3779b9u)) ^ k.handle; }
    };
    std::unordered_map<ImageKey, Image, ImageHash> images;
    Constants transform;   // of a draw that the card transforms
    unsigned lowest = 0, highest = 0;
    std::atomic<bool> card_vertices{true};
    struct Uniform { GLint at = -1; Constants set; };
    struct Program { GLuint id = 0; Uniform fixed, vertex, pixel, viewport, points, sprite; };
    // What the driver was given (Shader::key), and its variants by the
    // integer and boolean constants it branches on.
    struct Given { HostOpenGL::Program::Glsl120 text; bool taken = false; std::map<std::vector<int>, unsigned> variants; };
    std::map<unsigned long long, std::shared_ptr<Given>> given[2];
    std::map<std::vector<unsigned>, std::shared_ptr<Given>> translated;   // by their tokens: games make the same one again
    unsigned vertex_constants = 0;   // the card's room for them
    Constants scratch_constants;
    std::map<Key, Program> programs;
    Key last_key;
    Program *last_program = nullptr;
    Display *display = nullptr;
    Window window = 0, shown = 0;   // shown: over the host's window while the card shows the picture itself
    int shown_width = 0, shown_height = 0;
    bool mapped = false;
    GLuint present_program = 0;
    GLint present_levels = -1, present_power = -1;
    XVisualInfo visual = {};
    GLXContext context = nullptr;
    GLuint framebuffer = 0, copy_framebuffer = 0, attached_color = 0, attached_depth = 0, fog_texture = 0;
    unsigned char fog_table[64] = {};
    Gpu::Surface bound[8], bound_faces[8][6];
    const Moved *moved = nullptr;
    unsigned moved_count = 0;
    bool textured[8] = {}, active = false, compressed = false, swizzled = false;
    int width = 0, height = 0;
    float points[2] = {1, 1}, anisotropy = 1;
    unsigned enabled_attributes = 0;
    std::array<int, 40> raster = {};
    bool raster_known = false;
    unsigned long long clock = 0;
    std::vector<unsigned char> scratch;
    std::vector<unsigned> packed_depth;
    std::vector<float> stream;
    char name[320] = {};

    // SDL and GTK may draw the desktop with a context of their own, and SDL
    // remembers which one it left current.
    struct Current
    {
        GLXContext before = glx.GetCurrentContext();
        Display *display = nullptr;
        GLXDrawable drawable = 0;
        const OpenGL &ours;
        const Nouveau::Gather gather;
        explicit Current(const OpenGL &o) : ours(o)
        {
            if (before == o.context) return;
            if (before) { display = glx.GetCurrentDisplay(); drawable = glx.GetCurrentDrawable(); }
            glx.MakeCurrent(o.display, o.shown ? o.shown : o.window, o.context);
        }
        ~Current() { if (display) glx.MakeCurrent(display, drawable, before); }
    };
    Window MakeWindow(Window parent)
    {
        XSetWindowAttributes attributes = {};
        attributes.colormap = XCreateColormap(display, RootWindow(display, visual.screen), visual.visual, AllocNone);
        attributes.override_redirect = True;
        return XCreateWindow(display, parent, 0, 0, 1, 1, 0, visual.depth, InputOutput, visual.visual,
                             CWColormap | CWOverrideRedirect | CWBorderPixel, &attributes);
    }
    static GLenum Compare(unsigned op) { return op >= 1 && op <= 8 ? GL_NEVER + op - 1 : GL_ALWAYS; }
    static GLenum Stencil(unsigned op)
    {
        static const GLenum ops[] = {GL_KEEP, GL_KEEP, GL_ZERO, GL_REPLACE, GL_INCR, GL_DECR, GL_INVERT, GL_INCR_WRAP, GL_DECR_WRAP};
        return op < 9 ? ops[op] : GL_KEEP;
    }
    static GLenum Blend(unsigned op)
    {
        static const GLenum ops[] = {GL_ONE, GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA,
                                     GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_DST_COLOR,
                                     GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA_SATURATE, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA};
        return op < 14 ? ops[op] : GL_ONE;
    }
    static GLenum BlendOperation(unsigned op)
    {
        static const GLenum ops[] = {GL_FUNC_ADD, GL_FUNC_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT, GL_MIN, GL_MAX};
        return op >= 1 && op <= 5 ? ops[op - 1] : GL_FUNC_ADD;
    }
    static void Switch(GLenum what, bool on) { on ? gl.Enable(what) : gl.Disable(what); }

    GLuint MakeTexture(int w, int h, GLint internal, GLenum format, GLenum type)
    {
        GLuint t = 0;
        gl.GenTextures(1, &t);
        gl.ActiveTexture(GL_TEXTURE0);
        gl.BindTexture(GL_TEXTURE_2D, t);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        while (gl.GetError()) {}
        gl.TexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, format, type, nullptr);
        if (!gl.GetError()) return t;
        gl.DeleteTextures(1, &t);
        return 0;
    }
    // What a texture held is gone from the framebuffer as well.
    void DropTexture(GLuint &t)
    {
        if (!t) return;
        if (t == attached_color) Attach(0, attached_depth);
        if (t == attached_depth) Attach(attached_color, 0);
        gl.DeleteTextures(1, &t);
        t = 0;
    }
    void Attach(GLuint c, GLuint z)
    {
        if (c != attached_color)
            gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, attached_color = c, 0);
        if (z != attached_depth)
        {
            gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, z, 0);
            gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_TEXTURE_2D, attached_depth = z, 0);
        }
    }
    void Download(Color &c)
    {
        if (!c.dirty || !c.surface.bits) return;
        RenderProfile::Scope profile(RenderProfile::GpuReadback);
        Tell(c.surface.bits);
        const GLuint color = attached_color, z = attached_depth;
        Attach(c.texture, c.texture == color ? z : 0);
        const bool dithers = Dithers(c.surface, c.dither);
        // Dithered pictures are kept whole. Of the others only what was drawn
        // is read: 3D Pipes shows its picture after every few pixels.
        if (dithers) c.Draw(0, 0, c.width, c.height);
        const int left = c.drawn[0], top = c.drawn[1], across = c.drawn[2] - left, down = c.drawn[3] - top;
        scratch.resize(size_t(across) * down * 4);
        gl.ReadPixels(left, top, across, down, GL_RGBA, GL_UNSIGNED_BYTE, scratch.data());
        Attach(color, z);
        if (dithers)
        {
            HostSurfacePixels::FromBgraDithered(c.surface, reinterpret_cast<unsigned *>(scratch.data()), true);
            KeepFull(c.surface, scratch.data());
        }
        else
        {
            DropFull(c.surface.bits);
            Gpu::Surface part = c.surface;
            part.bits += size_t(top) * part.pitch + size_t(left) * (part.bit_count / 8);
            part.width = across;
            part.height = down;
            Texture::Encode(scratch.data(), part);
        }
        c.dirty = false;
    }
    void Download(Depth &z)
    {
        if (!z.dirty || !z.surface.bits || z.surface.gpu_only_depth) return;
        const GLuint color = attached_color, before = attached_depth;
        Attach(z.texture == before ? color : 0, z.texture);
        packed_depth.resize(size_t(z.width) * z.height);
        gl.ReadPixels(0, 0, z.width, z.height, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, packed_depth.data());
        Attach(color, before);
        const auto &s = z.surface;
        const unsigned bits = s.z_bits ? s.z_bits : s.bit_count, bytes = (s.bit_count + 7) / 8;
        const uint64_t mask = bits == 32 ? 0xffffffffull : (1ull << bits) - 1;
        for (int y = 0; y < z.height; ++y)
            for (int x = 0; x < z.width; ++x)
            {
                const unsigned v = packed_depth[size_t(y) * z.width + x];
                unsigned value = unsigned(((v >> 8) * mask + 0x7fffff) / 0xffffff);
                if (s.stencil_bits) value |= (v & 255) << bits;
                memcpy(s.bits + size_t(y) * s.pitch + size_t(x) * bytes, &value, bytes);
            }
        z.dirty = false;
    }
    bool SelectColor(const Gpu::Surface &s)
    {
        Color *to = nullptr;
        for (auto &c : colors)
        {
            const bool same = c.surface.bits == s.bits && c.surface.owner == s.owner && c.surface.handle == s.handle;
            if (same && c.width == s.width && c.height == s.height) to = &c;
            else if (c.surface.bits == s.bits) { Download(c); c.invalid = true; }
        }
        if (!to) to = std::min_element(std::begin(colors), std::end(colors), [](const Color &a, const Color &b) { return a.used < b.used; });
        auto &c = *to;
        const auto &o = c.surface;
        const bool keep = !c.invalid && o.bits == s.bits && o.owner == s.owner && o.handle == s.handle &&
                          c.width == s.width && c.height == s.height && o.generation == s.generation &&
                          o.bit_count == s.bit_count && o.pitch == s.pitch && o.r_mask == s.r_mask &&
                          o.g_mask == s.g_mask && o.b_mask == s.b_mask && o.a_mask == s.a_mask;
        if (!keep)
        {
            Download(c);
            if (c.width != s.width || c.height != s.height || !c.texture)
            {
                DropTexture(c.texture);
                c.width = c.height = 0;
                c.invalid = true;
                c.texture = MakeTexture(s.width, s.height, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
                if (!c.texture) return false;
                c.width = s.width;
                c.height = s.height;
            }
            if (!Texture::Decode(s, scratch)) return false;
            c.dither = RestoreFull(s, scratch);
            gl.ActiveTexture(GL_TEXTURE0);
            gl.BindTexture(GL_TEXTURE_2D, c.texture);
            gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, s.width, s.height, GL_RGBA, GL_UNSIGNED_BYTE, scratch.data());
        }
        c.surface = s;
        c.invalid = false;
        c.used = ++clock;
        target = &c;
        return true;
    }
    bool SelectDepth(const Gpu::Surface &s)
    {
        Depth *to = nullptr, *oldest = nullptr;
        unsigned count = 0;
        for (auto &p : depths)
        {
            auto &z = *p;
            const bool same = z.surface.bits == s.bits && (!s.gpu_only_depth || (z.surface.owner == s.owner && z.surface.handle == s.handle));
            if (same && z.width == width && z.height == height) to = &z;
            // The same memory seen through a target of another size.
            else if (same && !s.gpu_only_depth) { Download(z); z.invalid = true; }
            if (z.surface.gpu_only_depth && z.surface.bits) continue;
            ++count;
            if (!oldest || z.used < oldest->used) oldest = &z;
        }
        if (!to && count >= 8) Download(*(to = oldest));
        if (!to) { depths.push_back(std::make_unique<Depth>()); to = depths.back().get(); }
        auto &z = *to;
        const bool keep = !z.invalid && z.surface.bits == s.bits && z.surface.generation == s.generation && z.width == width && z.height == height;
        if (!keep)
        {
            Download(z);
            if (z.width != width || z.height != height || !z.texture)
            {
                DropTexture(z.texture);
                z.width = z.height = 0;
                z.invalid = true;
                z.texture = MakeTexture(width, height, GL_DEPTH24_STENCIL8, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8);
                if (!z.texture) return false;
                z.width = width;
                z.height = height;
            }
            packed_depth.assign(size_t(width) * height, 0xffffff00u);
            if (!s.gpu_only_depth)
            {
                const unsigned bits = s.z_bits ? s.z_bits : s.bit_count, bytes = (s.bit_count + 7) / 8;
                const uint64_t mask = bits == 32 ? 0xffffffffull : (1ull << bits) - 1;
                for (int y = 0; y < height; ++y)
                    for (int x = 0; x < width; ++x)
                    {
                        unsigned value = 0;
                        memcpy(&value, s.bits + size_t(y) * s.pitch + size_t(x) * bytes, bytes);
                        packed_depth[size_t(y) * width + x] = unsigned(((value & mask) * 0xffffff + mask / 2) / mask) << 8 |
                                                              (s.stencil_bits ? (value >> bits) & 255 : 0);
                    }
            }
            gl.ActiveTexture(GL_TEXTURE0);
            gl.BindTexture(GL_TEXTURE_2D, z.texture);
            gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, packed_depth.data());
        }
        z.surface = s;
        z.invalid = false;
        z.used = ++clock;
        depth = &z;
        return true;
    }

    // The layout OpenGL takes a texture in without a conversion here.
    struct Layout { GLint internal; GLenum format, type; };
    static bool Direct(const Gpu::Surface &s, Layout &l)
    {
        if (s.indexed || s.bump || s.color_key || s.fourcc || s.slices || s.pitch % std::max(1u, s.bit_count / 8)) return false;
        static const struct { unsigned bits, r, g, b, a; Layout layout; } known[] = {
            {16, 0xf800, 0x7e0, 0x1f, 0, {GL_RGB5, GL_RGB, GL_UNSIGNED_SHORT_5_6_5}},
            {16, 0x7c00, 0x3e0, 0x1f, 0, {GL_RGB5, GL_BGRA, GL_UNSIGNED_SHORT_1_5_5_5_REV}},
            {16, 0x7c00, 0x3e0, 0x1f, 0x8000, {GL_RGB5_A1, GL_BGRA, GL_UNSIGNED_SHORT_1_5_5_5_REV}},
            {16, 0xf00, 0xf0, 0xf, 0xf000, {GL_RGBA4, GL_BGRA, GL_UNSIGNED_SHORT_4_4_4_4_REV}},
            {32, 0xff0000, 0xff00, 0xff, 0, {GL_RGB8, GL_BGRA, GL_UNSIGNED_BYTE}},
            {32, 0xff0000, 0xff00, 0xff, 0xff000000, {GL_RGBA8, GL_BGRA, GL_UNSIGNED_BYTE}}};
        for (const auto &k : known)
            if (s.bit_count == k.bits && s.r_mask == k.r && s.g_mask == k.g && s.b_mask == k.b && s.a_mask == k.a)
            { l = k.layout; return true; }
        return false;
    }
    Image *TextureImage(const Gpu::Surface &given, unsigned stage)
    {
        const bool volume = given.slices > 0;
        if (given.width <= 0 || given.height <= 0 || given.width > 4096 || given.height > 4096 || given.slices < 0 ||
            given.level_count > Gpu::Surface::MaxLevels || (volume && given.faces))
            return nullptr;
        auto &e = images[{given.owner, given.handle, given.bits}];
        const auto &o = e.surface;
        if (e.current && o.generation == given.generation && o.width == given.width && o.height == given.height &&
            o.slices == given.slices && o.level_count == given.level_count && bool(o.faces) == bool(given.faces) &&
            o.color_key == given.color_key && o.key_low == given.key_low && o.key_high == given.key_high)
            return &e;
        RenderProfile::Scope profile(RenderProfile::GpuTextures);
        const GLenum kind = volume ? GL_TEXTURE_3D : given.faces ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;
        Layout layout = {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE};
        const bool direct = Direct(given, layout);
        const unsigned version = given.fourcc >> 24;
        const bool blocks = compressed && !volume && !given.color_key && (given.fourcc & 0xffffff) == 0x545844 && version >= '1' && version <= '5';
        if (blocks) layout.internal = version == '1' ? GL_COMPRESSED_RGBA_S3TC_DXT1_EXT : version <= '3' ? GL_COMPRESSED_RGBA_S3TC_DXT3_EXT : GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
        const bool fresh = !e.texture || e.kind != kind || e.format != layout.internal || o.width != given.width ||
                           o.height != given.height || o.slices != given.slices || o.level_count != given.level_count;
        gl.ActiveTexture(GL_TEXTURE0 + stage);   // the other stages may have theirs bound already
        if (fresh)
        {
            DropTexture(e.texture);
            gl.GenTextures(1, &e.texture);
            e.sampler = {{~0u}};
            e.kind = kind;
            e.format = layout.internal;
        }
        gl.BindTexture(kind, e.texture);
        if (fresh) gl.TexParameteri(kind, GL_TEXTURE_MAX_LEVEL, GLint(given.level_count));
        e.current = false;
        for (unsigned face = 0; face < (given.faces ? 6u : 1u); ++face)
            for (unsigned level = 0; level <= given.level_count; ++level)
            {
                Gpu::Surface s = given.faces ? given.faces[face] : given;
                if (s.level_count < given.level_count) return nullptr;
                if (level)
                {
                    const auto &l = s.levels[level - 1];
                    s.bits = l.bits; s.width = l.width; s.height = l.height; s.pitch = l.pitch; s.slices = l.slices;
                }
                if (!s.bits || s.width != std::max(given.width >> level, 1) || s.height != std::max(given.height >> level, 1) ||
                    (volume && s.slices != std::max(given.slices >> level, 1)))
                    return nullptr;
                const GLenum to = given.faces ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + face : kind;
                if (Color *drawn = Drawn(s.bits))
                {
                    if (direct && !volume && drawn->width == s.width && drawn->height == s.height)
                    {
                        if (fresh) gl.TexImage2D(to, GLint(level), layout.internal, s.width, s.height, 0, layout.format, layout.type, nullptr);
                        if (!copy_framebuffer) gl.GenFramebuffers(1, &copy_framebuffer);
                        gl.BindFramebuffer(GL_FRAMEBUFFER, copy_framebuffer);
                        gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, drawn->texture, 0);
                        gl.CopyTexSubImage2D(to, GLint(level), 0, 0, 0, 0, s.width, s.height);
                        gl.BindFramebuffer(GL_FRAMEBUFFER, framebuffer);
                        continue;
                    }
                    Download(*drawn);
                }
                for (unsigned i = 0; i < moved_count; ++i) if (moved[i].bits == s.bits) { s.bits = const_cast<unsigned char *>(moved[i].at); break; }
                if (blocks)
                {
                    const int row = (s.width + 3) / 4 * (version == '1' ? 8 : 16), rows = (s.height + 3) / 4;
                    if (s.pitch < row) return nullptr;
                    scratch.resize(size_t(row) * rows);
                    for (int y = 0; y < rows; ++y) memcpy(scratch.data() + size_t(y) * row, s.bits + size_t(y) * s.pitch, row);
                    if (fresh) gl.CompressedTexImage2D(to, GLint(level), GLenum(layout.internal), s.width, s.height, 0, row * rows, scratch.data());
                    else gl.CompressedTexSubImage2D(to, GLint(level), 0, 0, s.width, s.height, GLenum(layout.internal), row * rows, scratch.data());
                    continue;
                }
                const void *texels = s.bits;
                if (direct)
                {
                    const int bytes = int(s.bit_count / 8);
                    if (s.pitch < s.width * bytes || s.pitch % bytes) return nullptr;
                    gl.PixelStorei(GL_UNPACK_ROW_LENGTH, s.pitch / bytes);
                }
                else
                {
                    if (!Texture::DecodeVolume(s, scratch)) return nullptr;
                    texels = scratch.data();
                }
                if (volume) gl.TexImage3D(to, GLint(level), layout.internal, s.width, s.height, s.slices, 0, layout.format, layout.type, texels);
                else if (fresh) gl.TexImage2D(to, GLint(level), layout.internal, s.width, s.height, 0, layout.format, layout.type, texels);
                else gl.TexSubImage2D(to, GLint(level), 0, 0, s.width, s.height, layout.format, layout.type, texels);
                gl.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            }
        e.surface = given;
        e.current = true;
        return &e;
    }
    void Sampler(Image &e, const unsigned *s)
    {
        const std::array<unsigned, 9> key = {{s[13] ? s[13] : s[12], s[14] ? s[14] : s[12], s[16], s[17], s[18], s[21],
                                              s[25] ? s[25] : s[12], s[19], s[20]}};
        if (e.sampler == key) return;
        e.sampler = key;
        auto address = [](unsigned a) {
            return a == 2 ? GL_MIRRORED_REPEAT : a == 3 ? GL_CLAMP_TO_EDGE : a == 4 ? GL_CLAMP_TO_BORDER : GL_REPEAT;
        };
        gl.TexParameteri(e.kind, GL_TEXTURE_WRAP_S, address(key[0]));
        gl.TexParameteri(e.kind, GL_TEXTURE_WRAP_T, address(key[1]));
        if (e.kind == GL_TEXTURE_3D) gl.TexParameteri(e.kind, GL_TEXTURE_WRAP_R, address(key[6]));
        const bool smooth = key[3] >= 2;
        gl.TexParameteri(e.kind, GL_TEXTURE_MAG_FILTER, key[2] >= 2 ? GL_LINEAR : GL_NEAREST);
        gl.TexParameteri(e.kind, GL_TEXTURE_MIN_FILTER, key[4] < 2    ? (smooth ? GL_LINEAR : GL_NEAREST)
                                                        : key[4] == 3 ? (smooth ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR)
                                                                      : (smooth ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST));
        gl.TexParameterf(e.kind, GL_TEXTURE_LOD_BIAS, std::clamp(Fixed::Float(key[7]), -15.0f, 15.0f));
        gl.TexParameterf(e.kind, GL_TEXTURE_MIN_LOD, key[8] ? std::min(float(key[8]), 12.0f) : -1000.0f);
        if (anisotropy > 1)
            gl.TexParameterf(e.kind, GL_TEXTURE_MAX_ANISOTROPY_EXT,
                             key[3] == 3 || key[2] == 5 ? std::clamp(float(key[5]), 1.0f, anisotropy) : 1.0f);
    }
    bool BindImage(unsigned stage, bool key, const unsigned *sampler)
    {
        Image *e;
        if (!key && bound[stage].color_key)
        {
            Gpu::Surface s = bound[stage];
            s.color_key = false;
            e = TextureImage(s, stage);
        }
        else e = TextureImage(bound[stage], stage);
        if (!e) return false;
        gl.ActiveTexture(GL_TEXTURE0 + stage);
        gl.BindTexture(e->kind, e->texture);
        Sampler(*e, sampler);
        return true;
    }
    // A program of a vertex and a fragment shader, none when the card refuses it.
    static GLuint Link(const std::string (&sources)[2], bool registers)
    {
        const GLuint id = gl.CreateProgram();
        GLuint parts[2];
        for (unsigned i = 0; i < 2; ++i)
        {
            parts[i] = gl.CreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
            const char *text = sources[i].c_str();
            gl.ShaderSource(parts[i], 1, &text, nullptr);
            gl.CompileShader(parts[i]);
            gl.AttachShader(id, parts[i]);
        }
        static const char *const attributes[] = {"position", "color", "secondary", "extra", "clip0", "clip1", "coords0", "coords1",
                                                 "coords2", "coords3", "coords4", "coords5", "coords6", "coords7"};
        for (unsigned i = 0; i < 14; ++i) gl.BindAttribLocation(id, i, attributes[i]);
        for (unsigned i = 0; i < 16 && registers; ++i) gl.BindAttribLocation(id, i, ("v_" + Text(i)).c_str());
        gl.LinkProgram(id);
        GLint linked = 0;
        gl.GetProgramiv(id, GL_LINK_STATUS, &linked);
        if (!linked)
        {
            char log[1024] = {};
            unsigned wrong = 1;
            gl.GetShaderInfoLog(parts[1], sizeof log, nullptr, log);
            if (!*log) gl.GetShaderInfoLog(parts[wrong = 0], sizeof log, nullptr, log);
            if (!*log) gl.GetProgramInfoLog(id, sizeof log, nullptr, log);
            fprintf(stderr, "NEO98 OPENGL shader: %s\n%s\n", log, sources[wrong].c_str());
        }
        for (GLuint part : parts) gl.DeleteShader(part);
        return linked ? id : 0;
    }
    Program *Use(const Key &key)
    {
        if (last_program && key == last_key) return last_program->id ? last_program : nullptr;
        auto found = programs.find(key);
        if (found == programs.end())
        {
            found = programs.emplace(key, Program{}).first;
            std::string sources[] = {
                key.v[Kind] == TransformKind ? Header + Transform::Shader(reinterpret_cast<const unsigned (&)[Transform::Words]>(key.v[Transformed]), key.v[Stages], unsigned(transform.size()), key.v[Colors] == ColorsTimesW)
                : key.v[VertexProgram] ? ProgramVertex(key, VertexConstants(shaders[key.v[VertexProgram] - 1]->text)) : VertexShader(key),
                key.v[Kind] == GlideKind ? GlideFragment(key) : key.v[PixelShader] ? ProgramFragment(key) : FixedFragment(key)};
            if (key.v[Sprite])
            {
                for (auto &one : sources) one.insert(Header.size(), "varying vec3 v_point;\n");
                sources[0].insert(Header.size(), "uniform vec4 sprite;\n");
                sources[0].insert(sources[0].rfind('}'), "v_point=vec3((gl_Position.xy/gl_Position.w*0.5+0.5)*sprite.zw+sprite.xy,1.0/gl_PointSize);\n");
            }
            const GLuint id = Link(sources, key.v[VertexProgram] != 0);
            if (id)
            {
                found->second.id = id;
                gl.UseProgram(id);
                found->second.fixed.at = gl.GetUniformLocation(id, "c");
                found->second.vertex.at = gl.GetUniformLocation(id, "vk");
                found->second.pixel.at = gl.GetUniformLocation(id, "pk");
                found->second.viewport.at = gl.GetUniformLocation(id, "viewport");
                found->second.points.at = gl.GetUniformLocation(id, "points");
                found->second.sprite.at = gl.GetUniformLocation(id, "sprite");
                for (unsigned i = 0; i < 8; ++i)
                    if (const GLint at = gl.GetUniformLocation(id, ("image" + Text(i)).c_str()); at >= 0) gl.Uniform1i(at, GLint(i));
                if (const GLint at = gl.GetUniformLocation(id, "fog_table"); at >= 0) gl.Uniform1i(at, 2);
            }
        }
        last_key = key;
        last_program = &found->second;
        if (!last_program->id) return nullptr;
        gl.UseProgram(last_program->id);
        return last_program;
    }
    unsigned VertexConstants(const HostOpenGL::Program::Glsl120 &t) const { return t.relative ? std::min(t.constants, vertex_constants) : t.constants; }
    // The Key's number of a shader, none when it cannot be drawn with.
    unsigned Find(const Gpu::Shader &shader, bool pixel, const int (*integers)[4], const unsigned *booleans)
    {
        auto &entry = given[pixel][shader.key];
        if (!entry)
        {
            if (shader.count < 2 || shader.count > 65536) return 0;
            auto &same = translated[std::vector<unsigned>(shader.tokens, shader.tokens + shader.count)];
            if (!same)
            {
                same = std::make_shared<Given>();
                std::string error;
                same->taken = HostOpenGL::Program::Translate120(shader.tokens, shader.count, pixel, same->text, error);
                if (!same->taken) fprintf(stderr, "NEO98 OPENGL D3D shader: %s\n", error.c_str());
            }
            entry = same;
        }
        if (!entry->taken) return 0;
        std::vector<int> settled;
        if (entry->text.flow)
        {
            settled.assign(&integers[0][0], &integers[0][0] + 64);
            for (unsigned i = 0; i < 16; ++i) settled.push_back(booleans[i] != 0);
        }
        unsigned &id = entry->variants[settled];
        if (!id)
        {
            shaders.push_back(std::make_unique<Shader>(Shader{entry->text, HostOpenGL::Program::Flow120(entry->text.body, integers, booleans)}));
            id = unsigned(shaders.size());
        }
        return id;
    }
    void SetConstants(Uniform &to, const Shader &shader, const float (*values)[4], unsigned count)
    {
        if (!count) return;
        scratch_constants.resize(count);
        memcpy(scratch_constants.data(), values, count * sizeof(Fixed::Vec));
        for (const auto &d : shader.text.defines) if (d.first < count) memcpy(scratch_constants[d.first].v, d.second.data(), sizeof(Fixed::Vec));
        Set(to, scratch_constants);
    }
    static void Set(Uniform &p, const Constants &c)
    {
        if (p.set.size() == c.size() && !memcmp(p.set.data(), c.data(), c.size() * sizeof c[0])) return;
        p.set = c;
        if (p.at >= 0) gl.Uniform4fv(p.at, GLsizei(c.size()), c[0].v);
    }
    std::unordered_map<unsigned, GLuint> buffers;   // the front's copies of the program's vertex buffers (Gpu::Draw::card)
    // Whether the card transforms and lights the vertices of a draw; then with
    // the shader's part of the key, its constants and the range of the indices.
    bool OnCard(const Gpu::Draw &draw, const Gpu::State &state, unsigned count, Key &key)
    {
        if (!card_vertices) return false;
        const auto f = Gpu::VertexLayout::Of(draw.fvf);
        unsigned stages = 0;
        if (state.pixel_shader.tokens) stages = 8;
        else while (stages < 8 && state.stage[stages][1] > 1) ++stages;
        auto &words = reinterpret_cast<unsigned (&)[Transform::Words]>(key.v[Transformed]);
        if (!Transform::Describe(draw, state, f, stages, words)) return false;
        if (draw.indices)
        {
            lowest = draw.lowest_index, highest = draw.highest_index;
            // The driver copies all that lies between them; Build() refuses what lies outside.
            if (uint64_t(highest) + draw.base_vertex >= draw.vertex_count || highest - lowest > 256 + 4 * count) return false;
        }
        Transform::Constants(state, words, stages, float(state.viewport_width ? state.viewport_width : width),
                             float(state.viewport_height ? state.viewport_height : height), points, transform);
        return transform.size() <= vertex_constants;
    }
    // The function of the card's own alpha test that tells the same pixels as
    // Test() does in a shader, 0 when none does. A GeForce 8 is a seventh
    // faster with it where the pixels are hidden. Only there: llvmpipe rounds the
    // reference to one of the 256 values.
    bool nouveau = false;
    GLenum CardTest(const Gpu::State &state) const
    {
        if (!nouveau) return 0;
        const unsigned function = state.render[25], reference = state.render[24] & 255;
        if (function == 7) return reference ? GL_GEQUAL : 0;
        if (function == 5) return reference < 255 ? GL_GEQUAL : 0;
        if (function == 2) return reference ? GL_LESS : 0;
        if (function == 4) return reference < 255 ? GL_LESS : 0;
        return 0;
    }
    void Raster(const Gpu::State &state, bool is_points, bool alpha_test = false)
    {
        const auto *r = state.render;
        const int vw = state.viewport_width ? state.viewport_width : width, vh = state.viewport_height ? state.viewport_height : height;
        int left = std::clamp(state.viewport_x, 0, width), top = std::clamp(state.viewport_y, 0, height),
            right = std::clamp(state.viewport_x + vw, left, width), bottom = std::clamp(state.viewport_y + vh, top, height);
        if (r[174])
        {
            left = std::clamp(state.scissor[0], left, right);
            top = std::clamp(state.scissor[1], top, bottom);
            right = std::clamp(state.scissor[2], left, right);
            bottom = std::clamp(state.scissor[3], top, bottom);
        }
        int z[2];
        memcpy(z, &state.z_min, 4);
        memcpy(z + 1, &state.z_max, 4);
        const unsigned source = r[206] ? r[207] : r[19], destination = r[206] ? r[208] : r[20];
        const GLenum test = alpha_test && state.render[15] ? CardTest(state) : 0;
        const std::array<int, 40> now = {{state.viewport_x, state.viewport_y, vw, vh, left, top, right, bottom, z[0], z[1],
            int(r[8]), int(r[22]), int(r[47]), int(r[168] & 15), r[27] != 0, int(r[19]), int(r[20]), int(source), int(destination),
            int(r[171]), int(r[206] ? r[209] : r[171]), depth && r[7], depth && r[14], int(r[23]),
            depth && depth->surface.stencil_bits && r[52], int(r[53]), int(r[54]), int(r[55]), int(r[56]), int(r[57] & 255),
            int(r[58]), int(r[59]), is_points, is_points && r[156], int(test), test ? int(r[24] & 255) : 0, test ? int(r[25]) : 0}};
        if (raster_known && now == raster) return;
        raster = now;
        raster_known = true;
        gl.Viewport(state.viewport_x, state.viewport_y, vw, vh);
        gl.Scissor(left, top, right - left, bottom - top);
        gl.DepthRange(state.z_min, state.z_max);
        gl.PolygonMode(GL_FRONT_AND_BACK, r[8] == 1 ? GL_POINT : r[8] == 2 ? GL_LINE : GL_FILL);
        Switch(GL_CULL_FACE, r[22] == 2 || r[22] == 3);
        gl.CullFace(r[22] == 2 ? GL_FRONT : GL_BACK);
        for (GLenum offset : {GL_POLYGON_OFFSET_FILL, GL_POLYGON_OFFSET_LINE, GL_POLYGON_OFFSET_POINT}) Switch(offset, r[47] != 0);
        gl.PolygonOffset(0, -float(int(r[47])));
        gl.ColorMask(r[168] & 1, (r[168] >> 1) & 1, (r[168] >> 2) & 1, (r[168] >> 3) & 1);
        Switch(GL_BLEND, r[27] != 0);
        // BOTHSRCALPHA and BOTHINVSRCALPHA name both factors.
        auto both = [&](unsigned other) { return r[19] == 12 ? GLenum(GL_ONE_MINUS_SRC_ALPHA) : r[19] == 13 ? GLenum(GL_SRC_ALPHA) : Blend(other); };
        gl.BlendFuncSeparate(Blend(r[19]), both(r[20]), Blend(source), both(destination));
        gl.BlendEquationSeparate(BlendOperation(r[171]), BlendOperation(r[206] ? r[209] : r[171]));
        Switch(GL_DEPTH_TEST, depth && r[7]);
        gl.DepthFunc(Compare(r[23]));
        gl.DepthMask(r[14] != 0);
        Switch(GL_STENCIL_TEST, depth && depth->surface.stencil_bits && r[52]);
        gl.StencilFunc(Compare(r[56]), int(r[57] & 255), r[58]);
        gl.StencilOp(Stencil(r[53]), Stencil(r[54]), Stencil(r[55]));
        gl.StencilMask(r[59]);
        Switch(GL_ALPHA_TEST, test != 0);
        // Halfway to the next of the 256 values, as Test() rounds.
        if (test) gl.AlphaFunc(test, (float(r[24] & 255) + (r[25] == 5 || r[25] == 4 ? 0.5f : -0.5f)) / 255);
        Switch(GL_VERTEX_PROGRAM_POINT_SIZE, is_points);
        Switch(GL_POINT_SPRITE, is_points && r[156]);
    }
    void Attributes(unsigned wanted)
    {
        for (unsigned i = 0; i < 16; ++i)
            if ((wanted ^ enabled_attributes) & (1u << i))
                wanted & (1u << i) ? gl.EnableVertexAttribArray(i) : gl.DisableVertexAttribArray(i);
        enabled_attributes = wanted;
    }
    // Where the attributes point into the buffer of a Gpu::Draw::stream, and
    // for how many stages: 0 when they point elsewhere.
    GLuint stream_buffer = 0, large_buffer = 0;
    bool streamed = false;   // this Begin's is on the card
    size_t stream_at = 0;
    unsigned stream_stages = 0;
    // The assembled vertices, without what the shader does not read.
    void Submit(GLenum primitive, const Gpu::State &state, unsigned stages, bool clip, bool alpha_test)
    {
        stream_stages = 0;
        const unsigned floats = 14 + (clip ? 6 : 0) + 4 * stages;
        stream.resize(converted.size() * floats);
        float *to = stream.data();
        for (const auto &v : converted)
        {
            memcpy(to, v.position.v, 48);
            to[12] = v.depth;
            to[13] = v.point_size;
            to += 14;
            if (clip) { memcpy(to, v.clip, 24); to += 6; }
            memcpy(to, v.tex, 16 * stages);
            to += 4 * stages;
        }
        unsigned wanted = 0, at = 0;
        auto attribute = [&](unsigned index, int size) {
            gl.VertexAttribPointer(index, size, GL_FLOAT, GL_FALSE, GLsizei(floats * 4), stream.data() + at);
            wanted |= 1u << index;
            at += unsigned(size);
        };
        attribute(0, 4); attribute(1, 4); attribute(2, 4); attribute(3, 2);
        if (clip) { attribute(4, 3); attribute(5, 3); }
        for (unsigned i = 0; i < stages; ++i) attribute(6 + i, 4);
        Attributes(wanted);
        Raster(state, primitive == GL_POINTS, alpha_test);
        if (index_data.empty()) gl.DrawArrays(primitive, 0, GLsizei(converted.size()));
        else gl.DrawRangeElements(primitive, 0, GLuint(converted.size() - 1), GLsizei(index_data.size()), GL_UNSIGNED_INT, index_data.data());
        Drawn(state, converted.data(), converted.size(), sizeof converted[0], 1, primitive == GL_POINTS);
    }
    // Which pixels a draw may have changed: around its vertices (x, y, z, w
    // first in each, y times `up`), within the scissor.
    void Drawn(const Gpu::State &state, const void *vertices, size_t count, size_t stride, float up, bool whole)
    {
        float low[2] = {1e9f, 1e9f}, high[2] = {-1e9f, -1e9f};
        whole |= count > 4096;   // no longer worth the look
        for (size_t i = 0; i < count && !whole; ++i)
        {
            const float *p = reinterpret_cast<const float *>(static_cast<const char *>(vertices) + i * stride);
            const float at[2] = {p[0] / p[3], up * p[1] / p[3]};
            whole = !(p[3] > 0 && std::fabs(at[0]) < 1e6f && std::fabs(at[1]) < 1e6f);
            for (unsigned j = 0; j < 2; ++j) { low[j] = std::min(low[j], at[j]); high[j] = std::max(high[j], at[j]); }
        }
        int box[4] = {raster[4], raster[5], raster[6], raster[7]};
        for (unsigned j = 0; j < 2 && !whole; ++j)
        {
            // Two pixels more, for lines and rounding.
            const float start = float(raster[j]), half = float(raster[2 + j]) / 2;
            box[j] = int(std::max(float(box[j]), std::floor(start + (low[j] + 1) * half) - 2));
            box[2 + j] = int(std::min(float(box[2 + j]), std::ceil(start + (high[j] + 1) * half) + 2));
        }
        target->Draw(box[0], box[1], box[2], box[3]);
        if (depth) depth->dirty = true;
        if (state.render[26]) target->dither = true;
    }

  public:
    bool Open()
    {
        void *library = dlopen("libGL.so.1", RTLD_NOW | RTLD_GLOBAL);
        if (!library) return false;
#define GLX_CALL(name) if (!(glx.name = reinterpret_cast<decltype(glx.name)>(dlsym(library, "glX" #name)))) return false;
        GLX_CALL(ChooseVisual) GLX_CALL(CreateContext) GLX_CALL(GetCurrentContext) GLX_CALL(GetCurrentDisplay)
        GLX_CALL(GetCurrentDrawable) GLX_CALL(MakeCurrent) GLX_CALL(SwapBuffers)
#undef GLX_CALL
        glx.GetProcAddress = reinterpret_cast<decltype(glx.GetProcAddress)>(dlsym(library, "glXGetProcAddressARB"));
        display = glx.GetProcAddress ? XOpenDisplay(nullptr) : nullptr;
        if (!display) return false;
        int wanted[] = {GLX_RGBA, GLX_DOUBLEBUFFER, GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, GLX_BLUE_SIZE, 8, None}, any[] = {GLX_RGBA, None};
        XVisualInfo *found = glx.ChooseVisual(display, DefaultScreen(display), wanted);
        const bool shows = found;
        if (!found) found = glx.ChooseVisual(display, DefaultScreen(display), any);
        if (!found) return false;
        visual = *found;
        XFree(found);
        // Never shown: a context needs a window to be current.
        window = MakeWindow(RootWindow(display, visual.screen));
        context = glx.CreateContext(display, &visual, nullptr, True);
        if (!shows) visual.visual = nullptr;
        XSync(display, False);
        if (!context) return false;
        const Current current(*this);
        if (glx.GetCurrentContext() != context) return false;
        auto find = [&](const char *call) {
            void *p = dlsym(library, call);
            return p ? p : reinterpret_cast<void *>(glx.GetProcAddress(reinterpret_cast<const GLubyte *>(call)));
        };
#define X(result, call, arguments) if (!(gl.call = reinterpret_cast<decltype(gl.call)>(find("gl" #call)))) return false;
        GL_CALLS(X)
#undef X
        const auto *version = reinterpret_cast<const char *>(gl.GetString(GL_VERSION)), *extensions = reinterpret_cast<const char *>(gl.GetString(GL_EXTENSIONS)),
                   *renderer = reinterpret_cast<const char *>(gl.GetString(GL_RENDERER));
        auto has = [&](const char *extension) { return extensions && strstr(extensions, extension); };
        if (!version || atof(version) < 2.1 || !has("GL_EXT_packed_depth_stencil") ||
            (!has("GL_ARB_framebuffer_object") && !has("GL_EXT_framebuffer_object")))
        {
            fprintf(stderr, "NEO98 OPENGL %s of %s is not enough: 2.1 with framebuffer objects is needed\n", version ? version : "?", renderer ? renderer : "?");
            return false;
        }
        const std::string suffix = has("GL_ARB_framebuffer_object") ? "" : "EXT";
#define X(result, call, arguments) if (!(gl.call = reinterpret_cast<decltype(gl.call)>(find(("gl" #call + suffix).c_str())))) return false;
        GL_FRAMEBUFFER_CALLS(X)
#undef X
        compressed = has("GL_EXT_texture_compression_s3tc");
        swizzled = has("GL_EXT_vertex_array_bgra") || has("GL_ARB_vertex_array_bgra");
        if (has("GL_EXT_texture_filter_anisotropic")) gl.GetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &anisotropy);
        gl.GetFloatv(GL_ALIASED_POINT_SIZE_RANGE, points);
        GLint components = 0;
        gl.GetIntegerv(GL_MAX_VERTEX_UNIFORM_COMPONENTS, &components);
        vertex_constants = unsigned(std::max(components / 4 - 2, 0));
        points[0] = std::max(points[0], 1.0f);
        points[1] = std::max(points[1], points[0]);
        gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
        gl.PixelStorei(GL_PACK_ALIGNMENT, 1);
        gl.Disable(GL_DITHER);
        gl.Enable(GL_SCISSOR_TEST);
        gl.FrontFace(GL_CCW);
        gl.GenFramebuffers(1, &framebuffer);
        gl.BindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        const char *gathers = getenv("NEO98_GPU_GATHER");
        nouveau = renderer && !strncmp(renderer, "NV", 2) && isxdigit(renderer[2]);
        Nouveau::Asked().on = nouveau && (!gathers || *gathers != '0');
        snprintf(name, sizeof name, "OpenGL: %s", renderer ? renderer : "?");
        printf("NEO98 OPENGL %s, version %s\n", renderer ? renderer : "?", version);
        return true;
    }
    // The card shows full-screen pictures itself, in a window over `parent`,
    // which keeps the mouse and the keyboard: this one asks for no events.
    bool Attach(Window parent)
    {
        if (!visual.visual) return false;
        if (!present_program)
        {
            const Current current(*this);
            // A 16-bit picture that was not dithered shows the steps of its pixels.
            const std::string sources[] = {
                "#version 120\nattribute vec4 position;varying vec2 at;\n"
                "void main(){at=position.zw;gl_Position=vec4(position.xy,0.0,1.0);}\n",
                "#version 120\nuniform sampler2D image0;uniform float levels,power;varying vec2 at;\n"
                "void main(){vec3 c=floor(texture2D(image0,at).rgb*levels+0.5)/levels;\n"
                "gl_FragColor=vec4(power==1.0?c:pow(c,vec3(power)),1.0);}\n"};
            present_program = Link(sources, false);
            if (!present_program) return false;
            present_levels = gl.GetUniformLocation(present_program, "levels");
            present_power = gl.GetUniformLocation(present_program, "power");
            last_program = nullptr;
        }
        shown = MakeWindow(parent);
        const Current current(*this);
        if (glx.GetCurrentDrawable() != shown && !glx.MakeCurrent(display, shown, context)) return false;
        // A new picture comes with the monitor's next one, not in the middle of it.
        for (const char *call : {"glXSwapIntervalMESA", "glXSwapIntervalSGI"})
            if (auto interval = reinterpret_cast<int (*)(int)>(glx.GetProcAddress(reinterpret_cast<const GLubyte *>(call)))) { interval(1); break; }
        return true;
    }
    void Detach()
    {
        if (!shown) return;
        const Window gone = shown;
        shown = 0;
        mapped = false;
        if (glx.GetCurrentContext() == context) glx.MakeCurrent(display, window, context);
        XDestroyWindow(display, gone);
        XSync(display, False);
    }
    // The picture at `bits` over the whole window (Front::Present).
    void Present(const unsigned char *bits, int w, int h, bool whole, float gamma)
    {
        Color *c = nullptr;
        for (auto &one : colors) if (bits && !one.invalid && one.surface.bits == bits) c = &one;
        if (!shown || !c) return;
        const Current current(*this);
        const Nouveau::Gather now(false);   // the screen reads it next
        const bool resized = w != shown_width || h != shown_height;
        if (resized) XResizeWindow(display, shown, unsigned(shown_width = w), unsigned(shown_height = h));
        if (!mapped) XMapRaised(display, shown);
        mapped = true;
        // Mesa learns a window's new size at a swap, and this may be the only picture for a while.
        if (resized) { XSync(display, False); glx.SwapBuffers(display, shown); }
        double by = std::min(double(w) / c->width, double(h) / c->height);
        if (whole && by > 1) by = int(by);
        const int across = int(c->width * by + 0.5), down = int(c->height * by + 0.5);
        gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
        for (GLenum off : {GL_ALPHA_TEST, GL_BLEND, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_CULL_FACE, GL_VERTEX_PROGRAM_POINT_SIZE, GL_POINT_SPRITE}) gl.Disable(off);
        gl.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        gl.PolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        gl.Scissor(0, 0, w, h);
        if (across != w || down != h) { gl.ClearColor(0, 0, 0, 1); gl.Clear(GL_COLOR_BUFFER_BIT); }
        gl.Viewport((w - across) / 2, (h - down) / 2, across, down);
        gl.UseProgram(present_program);
        // As the readback does: a picture of 565 has 63 steps of green, but the screen itself is 555.
        gl.Uniform1f(present_levels, c->surface.bit_count == 16 && !Dithers(c->surface, c->dither) ? 31.0f : 255.0f);
        gl.Uniform1f(present_power, 1 / gamma);
        gl.ActiveTexture(GL_TEXTURE0);
        gl.BindTexture(GL_TEXTURE_2D, c->texture);
        const GLint filter = across == c->width && down == c->height ? GL_NEAREST : GL_LINEAR;
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        // The first row of a picture lies at the bottom.
        static const float corners[] = {-1, -1, 0, 1, 1, -1, 1, 1, -1, 1, 0, 0, 1, 1, 1, 0};
        gl.VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, corners);
        Attributes(1);
        gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glx.SwapBuffers(display, shown);
        gl.BindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        last_program = nullptr;
        raster_known = false;
    }
    // The host's own window is what the monitor shows again.
    void Hide()
    {
        if (!mapped) return;
        XUnmapWindow(display, shown);
        XFlush(display);
        mapped = false;
    }
    const char *Name() const override { return name; }
    unsigned Limit(Capability kind, unsigned value) const override
    {
        if (kind == Capability::Filter && anisotropy <= 1) return value & ~(0x400u | 0x4000000u);
        if (kind == Capability::Anisotropy) return std::min(value, unsigned(anisotropy));
        if (kind == Capability::PointSize) return unsigned(points[1]);
        return value;
    }
    bool CompressedTextures() const override { return true; }
    bool SignedByteTextures() const override { return true; }
    bool TransformAndLight() const override { return true; }
    bool DriverModel8() const override { static const bool on = !getenv("NEO98_D3D_DX7_DRIVER"); return on; }
    bool DriverModel9() const override { static const bool on = DriverModel8() && !getenv("NEO98_D3D_DX8_DRIVER"); return on; }
    bool PixelShaders() const override { return true; }
    // Shaders 1.1 count on 96 constants; the position needs one more.
    bool VertexShaders() const override { return vertex_constants >= 96; }
    bool Compiles(const unsigned *tokens, unsigned count, bool pixel, unsigned kind)
    {
        const Current current(*this);
        static unsigned long long number = 1ull << 63;
        const int integers[16][4] = {{2, 0, 1, 0}, {2, 0, 1, 0}, {2, 0, 1, 0}, {2, 0, 1, 0}};
        const unsigned booleans[16] = {1};
        Key key;
        key.v[pixel ? PixelShader : VertexProgram] = Find({tokens, count, number++}, pixel, integers, booleans);
        if (!key.v[pixel ? PixelShader : VertexProgram]) return false;
        key.v[Stages] = 8;
        key.v[Colors] = ColorsPerspective;
        for (unsigned i = 0; i < 8 && pixel; ++i) key.v[First + i * PerStage + 6] = kind;
        return Use(key) != nullptr;
    }
    bool Glide() const override { static const bool on = !getenv("NEO98_NO_GLIDE"); return on; }
    bool Begin(const Gpu::Surface &surface, const Gpu::Surface *z) override
    {
        if (active || !Texture::Drawable(surface, z)) return false;
        const Current current(*this);
        if (!SelectColor(surface)) return false;
        width = surface.width;
        height = surface.height;
        depth = nullptr;
        if (z && !SelectDepth(*z)) return false;
        const GLuint wanted = depth ? depth->texture : 0;
        if (attached_color != target->texture || attached_depth != wanted)
        {
            Attach(target->texture, wanted);
            if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
        }
        raster_known = streamed = false;
        stream_stages = 0;
        std::fill(std::begin(textured), std::end(textured), false);
        return active = true;
    }
    void Clear(unsigned flags, unsigned c, float z, unsigned stencil, const int *rects, unsigned count, const Gpu::State &state) override
    {
        if (!active) return;
        const Current current(*this);
        const GLbitfield bits = (flags & 1 ? GL_COLOR_BUFFER_BIT : 0) | (depth && flags & 2 ? GL_DEPTH_BUFFER_BIT : 0) |
                                (depth && flags & 4 ? GL_STENCIL_BUFFER_BIT : 0);
        if (!bits) return;
        const auto color = Fixed::Color(c);
        gl.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        gl.DepthMask(GL_TRUE);
        gl.StencilMask(255);
        gl.ClearColor(color[0], color[1], color[2], color[3]);
        // The nearest of 24 bits, whether the driver rounds or cuts.
        gl.ClearDepth(std::min(1.0, (std::floor(double(std::clamp(z, 0.0f, 1.0f)) * 0xffffff + 0.5) + 0.25) / 0xffffff));
        gl.ClearStencil(GLint(stencil & 255));
        for (unsigned i = 0; i < (count ? count : 1); ++i)
        {
            const bool given = count && rects;
            int x = given ? rects[i * 4] : state.viewport_x, y = given ? rects[i * 4 + 1] : state.viewport_y;
            int right = given ? rects[i * 4 + 2] : x + (state.viewport_width ? state.viewport_width : width),
                bottom = given ? rects[i * 4 + 3] : y + (state.viewport_height ? state.viewport_height : height);
            x = std::clamp(x, 0, width);
            y = std::clamp(y, 0, height);
            right = std::clamp(right, x, width);
            bottom = std::clamp(bottom, y, height);
            if ((flags & 1) && !x && !y && right == width && bottom == height) target->dither = false;
            if (x >= right || y >= bottom) continue;
            gl.Scissor(x, y, right - x, bottom - y);
            gl.Clear(bits);
            if (flags & 1) target->Draw(x, y, right, bottom);
        }
        raster_known = false;
        if (depth && flags & 6) depth->dirty = true;
    }
    void SetTexture(unsigned stage, const Gpu::Surface *s) override
    {
        if (stage >= 8) return;
        textured[stage] = s != nullptr;
        if (!s) return;
        bound[stage] = *s;
        if (s->faces) std::copy(s->faces, s->faces + 6, bound_faces[stage]), bound[stage].faces = bound_faces[stage];
        // The textures of a picture that was drawn since take it anew.
        for (unsigned face = 0; face < (s->faces ? 6u : 1u); ++face)
        {
            const auto &image = s->faces ? s->faces[face] : *s;
            Tell(image.bits);
            for (unsigned level = 0; level < std::min(image.level_count, Gpu::Surface::MaxLevels); ++level) Tell(image.levels[level].bits);
        }
    }
    // Takes the texture of a stage in now, while its texels are where `at` says.
    void Prepare(unsigned stage, const Moved *at, unsigned count)
    {
        if (!textured[stage]) return;
        const Current current(*this);
        moved = at;
        moved_count = count;
        TextureImage(bound[stage], stage);
        moved_count = 0;
    }
    // Whether the card may do the vertices of a draw itself.
    bool CardVertices(const Gpu::Draw &draw, const Gpu::State &state) const
    {
        unsigned stages = 0, words[Transform::Words];
        if (state.pixel_shader.tokens) stages = 8;
        else while (stages < 8 && state.stage[stages][1] > 1) ++stages;
        return card_vertices && Transform::Describe(draw, state, Gpu::VertexLayout::Of(draw.fvf), stages, words);
    }
    void MakeBuffer(unsigned card, size_t bytes)
    {
        const Current current(*this);
        gl.GenBuffers(1, &buffers[card]);
        gl.BindBuffer(GL_ARRAY_BUFFER, buffers[card]);
        gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(bytes), nullptr, GL_STATIC_DRAW);
        gl.BindBuffer(GL_ARRAY_BUFFER, 0);
    }
    void WriteBuffer(unsigned card, size_t at, const unsigned char *data, size_t bytes)
    {
        const Current current(*this);
        gl.BindBuffer(GL_ARRAY_BUFFER, buffers[card]);
        gl.BufferSubData(GL_ARRAY_BUFFER, GLintptr(at), GLsizeiptr(bytes), data);
        gl.BindBuffer(GL_ARRAY_BUFFER, 0);
    }
    void DropBuffer(unsigned card)
    {
        const Current current(*this);
        gl.DeleteBuffers(1, &buffers[card]);
        buffers.erase(card);
    }
    // Up to UBYTE4N; OpenGL 2.1 scales the normalized shorts in another way.
    bool ReadsInputs(unsigned type) const override { return type <= 8 && (type != 4 || swizzled); }
    void Draw(const Gpu::Draw &draw, const Gpu::State &state) override
    {
        RenderProfile::Scope profile(RenderProfile::GpuDraw);
        const bool programmed = state.vertex_shader.tokens != nullptr, shaded = state.pixel_shader.tokens != nullptr;
        if (!active || !draw.vertices ||
            (programmed ? !draw.shader_inputs || draw.stride < 16 || draw.stride > 256 || draw.stride % 16
                        : draw.stride < Gpu::VertexLayout::Of(draw.fvf).stride)) return;
        const unsigned count = Fixed::VertexCount(draw);
        if (!count || count > 1000000 || draw.primitive < Gpu::PointList || draw.primitive > Gpu::TriangleFan) return;
        static const GLenum primitives[] = {GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP, GL_TRIANGLE_FAN};
        GLenum primitive = primitives[draw.primitive - 1];
        const Current current(*this);
        // Of the vertices only those between the lowest and the highest may be looked at.
        lowest = draw.lowest_index, highest = draw.highest_index;
        const bool packed = Fixed::Packed(draw, state, count);
        Key key;
        const bool on_card = !packed && !programmed && OnCard(draw, state, count, key);
        bool behind = programmed || (on_card && !Gpu::VertexLayout::Of(draw.fvf).transformed);   // unknown
        const unsigned char *const vertices = draw.vertices + size_t(draw.indices ? size_t(lowest) + draw.base_vertex : draw.first_vertex) * draw.stride;
        const unsigned used = draw.indices ? highest - lowest + 1 : count;
        if (packed || programmed)
        {
            if (draw.indices && uint64_t(highest) + draw.base_vertex >= draw.vertex_count) return;
            for (unsigned i = 0; i < used && !behind; ++i)
                behind = reinterpret_cast<const float *>(vertices + size_t(i) * draw.stride)[3] <= 0;
        }
        else if (!on_card)
        {
            if (Build(draw, state, count, width, height, points[0], points[1]))
                primitive = draw.primitive <= Gpu::LineStrip ? GL_LINES : GL_TRIANGLES;
            if (converted.empty()) return;
            for (const auto &v : converted) behind |= v.position[3] <= 0;
        }
        unsigned stages = 0;
        if (programmed && !(key.v[VertexProgram] = Find(state.vertex_shader, false, state.vs_integers, state.vs_booleans))) return;
        if (shaded) key.v[PixelShader] = Find(state.pixel_shader, true, state.ps_integers, state.ps_booleans);
        if (shaded && !key.v[PixelShader]) return;
        const Shader *const shader = shaded ? shaders[key.v[PixelShader] - 1].get() : nullptr;
        while (stages < 8 && (shaded ? shader->text.coords >> stages != 0 : state.stage[stages][1] > 1)) ++stages;
        key.v[Kind] = packed ? PackedKind : on_card ? TransformKind : FixedKind;
        key.v[Stages] = stages;
        key.v[AlphaTest] = state.render[15] && !CardTest(state) ? state.render[25] : 0;
        key.v[Specular] = state.render[29] != 0;
        key.v[FogMode] = state.render[28] ? 1 + std::min(state.render[35], 4u) : 0;
        key.v[WBuffer] = depth && state.render[7] == 2;
        key.v[Clip] = !packed && !programmed && state.render[136] && state.render[152];
        key.v[Colors] = behind ? ColorsPerspective : ColorsTimesW;
        key.v[Sprite] = primitive == GL_POINTS && state.render[156];
        const unsigned images = shaded ? 8 : stages;
        Constants c(4 + 2 * (shaded ? shader->text.bump ? 8 : 0 : stages));
        c[0] = Fixed::Color(state.render[60]);
        c[1] = Fixed::Color(state.render[34]);
        c[2] = {{Fixed::Float(state.render[36]), Fixed::Float(state.render[37]), Fixed::Float(state.render[38]), float(state.render[24] & 255)}};
        c[3] = {{state.w_near, state.w_far > state.w_near ? state.w_far : state.w_near + 1, 0, 0}};
        for (unsigned i = 0; i < images; ++i)
        {
            const auto *s = state.stage[i];
            if (shaded)
            {
                if (!(shader->text.samplers & (1u << i))) continue;
                // Bump maps hold signed bytes: two of them (512), or all (1024).
                key.v[First + i * PerStage + 6] = !textured[i] ? 0 : (bound[i].slices > 0 ? 3u : bound[i].faces ? 2u : 1u) |
                    (!bound[i].bump ? 0 : bound[i].SignedBytes() ? 1024u : 512u);
                key.v[First + i * PerStage + 7] = (s[24] & 256) ? s[24] & 255 : 0;
                if (shader->text.bump)
                {
                    for (unsigned j = 0; j < 4; ++j) c[4 + 2 * i][j] = Fixed::Float(s[7 + j]);
                    c[5 + 2 * i] = {{Fixed::Float(s[22]), Fixed::Float(s[23]), 0, 0}};
                }
                if (textured[i] && !BindImage(i, state.render[41] != 0, s)) return;
                continue;
            }
            const Gpu::StageOperation color(state, i, false, textured[i]), alpha(state, i, true, textured[i]);
            const bool keyed = textured[i] && bound[i].color_key && state.render[41];
            const unsigned values[PerStage] = {color.op, alpha.op, color.arg1, color.arg2, alpha.arg1, alpha.arg2,
                textured[i] ? (bound[i].slices > 0 ? 3u : bound[i].faces ? 2u : 1u) | (keyed ? 256u : 0) : 0, (s[24] & 256) ? s[24] & 255 : 0};
            memcpy(key.v + First + i * PerStage, values, sizeof values);
            for (unsigned j = 0; j < 4; ++j) c[4 + 2 * i][j] = Fixed::Float(s[7 + j]);
            c[5 + 2 * i] = {{Fixed::Float(s[22]), Fixed::Float(s[23]), 0, 0}};
            if (textured[i] && !BindImage(i, state.render[41] != 0, s)) return;
        }
        Program *program = Use(key);
        if (!program && on_card)
        {
            card_vertices = false;   // too long for it: the processor does them from now on
            return Draw(draw, state);
        }
        if (!program && shaded)
        {
            // Too long for the card: the stages' own states are better than a hole.
            Gpu::State plain = state;
            plain.pixel_shader = {};
            Draw(draw, plain);
        }
        if (!program) return;
        Set(program->fixed, c);
        if (key.v[Sprite])
            Set(program->sprite, {{{float(state.viewport_x), float(state.viewport_y), float(state.viewport_width ? state.viewport_width : width),
                                    float(state.viewport_height ? state.viewport_height : height)}}});
        if (shaded) SetConstants(program->pixel, *shader, state.ps_constants, shader->text.constants);
        if (programmed)
        {
            const Shader &vertex = *shaders[key.v[VertexProgram] - 1];
            SetConstants(program->vertex, vertex, state.vs_constants, VertexConstants(vertex.text));
            Set(program->viewport, {{{1.0f / float(state.viewport_width ? state.viewport_width : width),
                                      1.0f / float(state.viewport_height ? state.viewport_height : height), 0, 0}}});
            const Fixed::PointStates p(state);
            Set(program->points, {{{p.size, std::clamp(p.low, points[0], points[1]), std::clamp(p.high, points[0], points[1]), 0}}});
        }
        if (on_card) Set(program->vertex, transform);
        if (!packed && !programmed && !on_card) { Submit(primitive, state, stages, key.v[Clip], true); return; }
        const unsigned char *first = draw.vertices + size_t(draw.indices ? draw.base_vertex : 0) * draw.stride;
        // The registers a vertex lacks keep OpenGL's (0, 0, 0, 1). Those of a
        // shader are read where the program put them.
        // shortcut: flat shading (D3DRS_SHADEMODE) of shaded vertices is smooth, as OpenGL 2.1 takes the colour of the last one; when a game shows it.
        bool in_buffer = false;
        unsigned start = draw.first_vertex;
        // Many vertices go to a buffer of their own first: nouveau reads those of
        // a draw from memory at half the speed. Few are faster without.
        const auto large = [&](const unsigned char *base, size_t stride, size_t extent) {
            const size_t skip = (draw.indices ? lowest : start) * stride, size = (used - 1) * stride + extent;
            if (size < 6144 || skip > 3 * size) return false;
            if (!large_buffer) gl.GenBuffers(1, &large_buffer);
            gl.BindBuffer(GL_ARRAY_BUFFER, large_buffer);
            gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(skip + size), skip ? nullptr : base, GL_STATIC_DRAW);
            if (skip) gl.BufferSubData(GL_ARRAY_BUFFER, GLintptr(skip), GLsizeiptr(size), base + skip);
            return true;
        };
        if (programmed || on_card) stream_stages = 0;
        if (programmed)
        {
            unsigned wanted = 0;
            // The registers that come from one place in memory.
            const unsigned char *base = nullptr, *end = nullptr;
            bool alike = draw.input_count != 0;
            for (unsigned i = 0; i < draw.input_count; ++i)
            {
                const auto &in = draw.inputs[i];
                alike &= !in.card && in.stride == draw.inputs[0].stride;
                base = i ? std::min(base, in.data) : in.data;
                end = i ? std::max(end, in.data + in.bytes) : in.data + in.bytes;
            }
            if (alike) base += size_t(draw.indices ? draw.base_vertex : 0) * draw.inputs[0].stride, end += size_t(draw.indices ? draw.base_vertex : 0) * draw.inputs[0].stride;
            alike = alike && size_t(end - base) <= draw.inputs[0].stride && large(base, draw.inputs[0].stride, size_t(end - base));
            if (!draw.inputs && large(first, draw.stride, draw.stride)) in_buffer = true, first = nullptr;
            for (unsigned i = 0; i < draw.input_count; ++i)
            {
                static const struct { GLint size; GLenum type; bool whole; } types[] = {{1, GL_FLOAT, false}, {2, GL_FLOAT, false}, {3, GL_FLOAT, false}, {4, GL_FLOAT, false},
                    {GL_BGRA, GL_UNSIGNED_BYTE, true}, {4, GL_UNSIGNED_BYTE, false}, {2, GL_SHORT, false}, {4, GL_SHORT, false}, {4, GL_UNSIGNED_BYTE, true}};
                const auto &in = draw.inputs[i];
                const auto &t = types[in.type];
                const unsigned char *data = in.data + size_t(draw.indices ? draw.base_vertex : 0) * in.stride;
                if (!alike) gl.BindBuffer(GL_ARRAY_BUFFER, in.card ? buffers[in.card] : 0);
                in_buffer = alike || in.card;
                if (in_buffer) data = reinterpret_cast<const unsigned char *>(data - (alike ? base : in.buffer));
                gl.VertexAttribPointer(in.reg, t.size, t.type, t.whole, GLsizei(in.stride), data);
                wanted |= 1u << in.reg;
            }
            for (unsigned i = 0; !draw.inputs && i < draw.stride / 16; ++i)
            {
                gl.VertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, GLsizei(draw.stride), first + 16 * i);
                wanted |= 1u << i;
            }
            Attributes(wanted);
        }
        else if (on_card)
        {
            const auto f = Gpu::VertexLayout::Of(draw.fvf);
            unsigned wanted = 0;
            in_buffer = draw.card != 0;
            if (in_buffer) gl.BindBuffer(GL_ARRAY_BUFFER, buffers[draw.card]);
            if (in_buffer) first = reinterpret_cast<const unsigned char *>(first - draw.buffer);
            else if (large(first, draw.stride, f.stride)) in_buffer = true, first = nullptr;
            auto attribute = [&](unsigned index, int at, unsigned size, GLenum type) {
                if (at < 0) return;
                gl.VertexAttribPointer(index, GLint(size), type, type == GL_UNSIGNED_BYTE, GLsizei(draw.stride), first + at);
                wanted |= 1u << index;
            };
            attribute(0, 0, f.transformed ? 4 : 3, GL_FLOAT);
            attribute(1, f.diffuse, 4, GL_UNSIGNED_BYTE);
            attribute(2, f.specular, 4, GL_UNSIGNED_BYTE);
            attribute(3, f.weights ? 12 : -1, std::min(f.weights, 4u), GL_FLOAT);
            attribute(4, f.normal, 3, GL_FLOAT);
            attribute(5, primitive == GL_POINTS ? f.point_size : -1, 1, GL_FLOAT);
            for (unsigned i = 0; i < stages; ++i)
                attribute(6 + i, f.texture[state.stage[i][11] & 7], std::clamp(f.texture_size[state.stage[i][11] & 7], 1u, 4u), GL_FLOAT);
            Attributes(wanted);
        }
        else
        {
            // One buffer and the same pointers for a whole queue of draws: the
            // driver checks and copies the vertices of each of them otherwise.
            const auto point = [&](const unsigned char *at, unsigned coords) {
                gl.VertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, GLsizei(draw.stride), at);
                gl.VertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, GLsizei(draw.stride), at + 16);
                gl.VertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, GLsizei(draw.stride), at + 20);
                for (unsigned i = 0; i < coords; ++i) gl.VertexAttribPointer(6 + i, 4, GL_FLOAT, GL_FALSE, GLsizei(draw.stride), at + 24 + 16 * i);
            };
            if (draw.stream)
            {
                if (!stream_buffer) gl.GenBuffers(1, &stream_buffer);
                if (!streamed)
                {
                    gl.BindBuffer(GL_ARRAY_BUFFER, stream_buffer);
                    gl.BufferData(GL_ARRAY_BUFFER, GLsizeiptr(draw.stream_bytes), draw.stream, GL_STATIC_DRAW);
                    streamed = in_buffer = true;
                }
                // An index counts from the draw's own first vertex.
                const size_t offset = size_t(first - draw.stream), at = draw.indices ? offset : 0;
                if (!draw.indices) start += unsigned(offset / draw.stride);
                if (!stream_stages || stream_at != at)
                {
                    if (!in_buffer) gl.BindBuffer(GL_ARRAY_BUFFER, stream_buffer);
                    in_buffer = true;
                    point(reinterpret_cast<const unsigned char *>(at), stream_stages = 2);
                    stream_at = at;
                }
            }
            else { stream_stages = 0; point(first, stages); }
            Attributes(7u | ((1u << stages) - 1) << 6);
        }
        Raster(state, primitive == GL_POINTS, true);
        if (draw.indices)
            gl.DrawRangeElements(primitive, lowest, highest, GLsizei(draw.index_count), GL_UNSIGNED_SHORT, draw.indices);
        else gl.DrawArrays(primitive, GLint(start), GLsizei(count));
        if (in_buffer) gl.BindBuffer(GL_ARRAY_BUFFER, 0);
        Drawn(state, vertices, used, draw.stride, -1, programmed || on_card);
    }
    void DrawGlide(unsigned primitive, const Gpu::GlideVertex *vertices, unsigned count, const Gpu::GlideState &g) override
    {
        if (!active || !Glide() || !vertices || !count || count > 1000000) return;
        const GLenum kind = primitive == Gpu::PointList ? GL_POINTS : primitive == Gpu::LineList ? GL_LINES : GL_TRIANGLES;
        if (kind == GL_TRIANGLES && primitive != Gpu::TriangleList) return;
        const Current current(*this);
        Gpu::State state;
        Fixed::GlideUniforms u;
        Fixed::Glide(g, width, height, textured, state, u);
        BuildGlide(vertices, count, g.scale, width, height, points[0], points[1]);
        index_data.clear();
        Key key;
        key.v[Kind] = GlideKind;
        key.v[Stages] = 2;
        key.v[AlphaTest] = u.tests[0] + 1;   // GR_CMP_ to D3DCMP_
        memcpy(key.v + GlideColor, u.color, sizeof u.color);
        memcpy(key.v + GlideAlpha, u.alpha, sizeof u.alpha);
        Constants c(GlideConstants);
        for (unsigned i = 0; i < 2; ++i)
        {
            const unsigned unit[8] = {u.tmu_rgb[i][0], u.tmu_rgb[i][1], u.tmu_alpha[i][0], u.tmu_alpha[i][1], u.tmu_rgb[i][2],
                                      u.tmu_rgb[i][3], u.tmu_alpha[i][3], 0};
            memcpy(key.v + GlideUnits + i * 8, unit, sizeof unit);
            c[5 + i] = u.tex_scale[i];
            c[7 + i] = u.detail[i];
            c[9 + i] = {{float(bound[i].width), float(bound[i].height), 0, 0}};
            if (unit[5] && !BindImage(i, false, state.stage[i])) return;
        }
        key.v[GlideFlags] = (u.flags[0] ? 1 : 0) | (u.flags[1] ? 2 : 0) | (u.flags[2] & 1 ? 4 : 0) | (u.flags[2] & 2 ? 8 : 0);
        key.v[GlideDepth] = u.tests[3];
        key.v[GlideFog] = u.tests[2];
        c[0] = u.constant_color;
        c[1] = u.constant_other;
        c[2] = u.fog_color;
        c[3] = {{float((u.flags[3] >> 16) & 255), float((u.flags[3] >> 8) & 255), float(u.flags[3] & 255), float(u.tests[1])}};
        c[4][0] = float(u.depth[0]);
        if ((u.tests[2] & 0xff) == 2)
        {
            gl.ActiveTexture(GL_TEXTURE2);
            const bool fresh = !fog_texture;
            if (fresh) gl.GenTextures(1, &fog_texture);
            gl.BindTexture(GL_TEXTURE_2D, fog_texture);
            if (fresh || memcmp(fog_table, g.fog_table, sizeof fog_table))
            {
                memcpy(fog_table, g.fog_table, sizeof fog_table);
                gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                gl.TexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, 64, 1, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, fog_table);
            }
        }
        Program *program = Use(key);
        if (!program) return;
        Set(program->fixed, c);
        Submit(kind, state, 2, false, false);
    }
    void End() override { active = false; }
    void Flush() override { const Current current(*this); const Nouveau::Gather now(false); gl.Flush(); }
    void Sync(const Gpu::Surface &surface, bool will_write) override
    {
        if (!surface.bits) return;
        const Current current(*this);
        for (auto &c : colors)
            if (c.surface.bits == surface.bits) { Download(c); c.invalid |= will_write; }
        for (auto &z : depths)
            if (z->surface.bits == surface.bits) { Download(*z); z->invalid |= will_write; }
        if (will_write)
            for (auto &i : images) if (i.first.bits == surface.bits) i.second.current = false;
    }
    bool CopyColor(const Gpu::Surface &from, const Gpu::Surface &to) override
    {
        const Current current(*this);
        const auto held = [&]() -> Color * {
            for (auto &c : colors)
                if (!c.invalid && c.surface.bits == from.bits && c.width == to.width && c.height == to.height &&
                    c.surface.bit_count == 32 && to.bit_count == 32) return &c;
            return nullptr;
        };
        if (from.bits == to.bits || !held() || !SelectColor(to)) return false;
        Color *const source = held(), &c = *target;
        if (!source) return false;   // its place went to the other one
        const GLuint color = attached_color, z = attached_depth;
        Attach(source->texture, source->texture == color ? z : 0);
        gl.ActiveTexture(GL_TEXTURE0);
        gl.BindTexture(GL_TEXTURE_2D, c.texture);
        gl.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, c.width, c.height);
        Attach(color, z);
        c.Draw(0, 0, c.width, c.height);
        return true;
    }
    void CpuAccess(const unsigned char *bits, bool write) override
    {
        Gpu::Surface surface;
        surface.bits = const_cast<unsigned char *>(bits);
        Sync(surface, write);
    }
    bool FullColor(const unsigned char *bits, int w, int h, int pitch, const unsigned *&full, const unsigned short *&written) const override
    { return Full(bits, w, h, pitch, full, written); }
    void SyncDepth(const Gpu::Surface &s) override
    {
        const Current current(*this);
        for (auto &z : depths)
            if (s.bits && z->surface.bits == s.bits) { Download(*z); z->invalid = true; }
    }
    void FillDepth(const Gpu::Surface &s, const int *rect, float value) override
    {
        SyncDepth(s);
        Texture::FillDepth(s, rect, value);
    }
    void Forget(unsigned owner, unsigned handle) override
    {
        Drop([&](const Gpu::Surface &s) { return s.owner == owner && s.handle == handle; });
    }
    void Release(const unsigned char *bits, unsigned long bytes) override
    {
        auto inside = [&](const unsigned char *p) { return uintptr_t(p) >= uintptr_t(bits) && uintptr_t(p) - uintptr_t(bits) < bytes; };
        for (auto &f : full_pictures) if (inside(f.bits)) f.bits = nullptr;
        Drop([&](const Gpu::Surface &s) { return inside(s.bits); });
    }

  private:
    // The picture on the card whose bytes are older than it.
    Color *Drawn(const unsigned char *bits)
    {
        for (auto &c : colors) if (bits && c.dirty && c.surface.bits == bits) return &c;
        return nullptr;
    }
    // A texture's own bits are its first picture's; its faces and levels have others.
    void Tell(const unsigned char *bits)
    {
        Color *c = Drawn(bits);
        if (!c || c->told) return;
        c->told = true;
        const auto holds = [&](const Gpu::Surface &s) {
            for (unsigned i = 0; i < std::min(s.level_count, Gpu::Surface::MaxLevels); ++i) if (s.levels[i].bits == bits) return true;
            return s.bits == bits;
        };
        for (auto &i : images)
        {
            const auto &s = i.second.surface;
            if (i.first.bits == bits || s.faces || holds(s)) i.second.current = false;
        }
    }
    template <class Gone> void Drop(Gone &&gone)
    {
        const Current current(*this);
        active = false;
        for (auto &c : colors)
            if (gone(c.surface)) { c.dirty = false; c.invalid = true; c.surface.bits = nullptr; c.used = 0; }
        for (auto &z : depths)
            if (gone(z->surface)) { z->dirty = false; z->invalid = true; z->surface = {}; z->used = 0; }
        for (auto i = images.begin(); i != images.end();)
            if (gone(i->second.surface)) { DropTexture(i->second.texture); i = images.erase(i); }
            else ++i;
    }
};
} // namespace
static Front<OpenGL> *Backend()
{
    // Never destroyed: the driver's own library may be gone by then.
    static Front<OpenGL> *backend = [] {
        auto *front = new Front<OpenGL>(*new OpenGL);
        return front->Open() ? front : nullptr;
    }();
    // The driver's own way out must not meet work that is still going on.
    static const bool settles = backend && !std::atexit([] { Backend()->Settle(); });
    (void)settles;
    return backend;
}
Gpu::Backend *Install() { return Backend(); }
bool AttachX11(unsigned long window) { return Backend() && Backend()->Attach(window); }
void Detach() { if (Backend()) Backend()->Detach(); }
bool CanPresent(const unsigned char *bits) { return Backend() && Backend()->CanScanout(bits); }
bool Present(const unsigned char *bits, int width, int height, bool whole, bool again) { return Backend() && Backend()->Present(bits, width, height, whole, again); }
void SetGamma(float gamma) { if (Backend()) Backend()->screen_gamma = gamma; }
void ReadScanout(const unsigned char *bits) { if (Backend()) Backend()->ReadScanout(bits); }
void Hide() { if (Backend()) Backend()->Hide(); }
bool Compiles(const unsigned *tokens, unsigned count, bool pixel, unsigned kind) { return Backend() && Backend()->Compiles(tokens, count, pixel, kind); }
} // namespace HostOpenGL
