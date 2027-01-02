// SPDX-License-Identifier: GPL-2.0-or-later
// The fixed function's vertices on the card: a GLSL 1.20 vertex shader for the
// state of a draw and its constants, by the rules of Fixed::Convert
// (host_opengl_fixed.h), which does the same on the processor.
#pragma once
#include "host_opengl_fixed.h"
#include <string>
#include <vector>
namespace HostOpenGL::Transform
{
using Fixed::Vec;
constexpr unsigned Words = 5;   // of a shader's key
enum : unsigned { Lit = 1, Shines = 2, LocalViewer = 4, Normalize = 8, RangeFog = 16, EyeDepth = 32, Planes = 64,
                  HasDiffuse = 128, HasSpecular = 256, Ready = 1u << 21,
                  Points = 1u << 22, HasSize = 1u << 23, Scaled = 1u << 24, FogShift = 9, BlendShift = 11, SourceShift = 13 };   // sources: 2 bits each of diffuse, specular, ambient, emissive
inline std::string Text(unsigned n) { return std::to_string(n); }

// Nothing when the processor has to do it. `key` gets what the shader depends on.
inline bool Describe(const Gpu::Draw &draw, const Gpu::State &s, const Gpu::VertexLayout &f, unsigned stages, unsigned (&key)[Words])
{
    const auto *r = s.render;
    if (f.clip_space || r[9] == 1) return false;
    // Vertices on the screen already. Small draws of them go faster together, as Submit() sends them.
    if (f.transformed && ((r[136] && r[152]) || Fixed::VertexCount(draw) < 64)) return false;
    const unsigned blend = r[151] <= 3 ? std::min(r[151], std::min(f.weights, 3u)) : 0;
    key[0] = blend << BlendShift | (f.diffuse >= 0 ? HasDiffuse : 0) | (f.specular >= 0 ? HasSpecular : 0) | (r[143] ? Normalize : 0) |
             (s.projection[15] == 0 && s.projection[11] != 0 ? EyeDepth : 0) | (r[136] && r[152] ? Planes : 0);
    if (f.transformed)
        key[0] = Ready | (f.diffuse >= 0 ? HasDiffuse : 0) | (f.specular >= 0 ? HasSpecular : 0) |
                 ((s.projection[15] == 0 && s.projection[11] != 0) || s.w_far > 1 ? EyeDepth : 0);
    else if (r[28] && !r[35] && r[140]) key[0] |= std::min(r[140], 3u) << FogShift | (r[48] ? RangeFog : 0);
    if (draw.primitive == Gpu::PointList) key[0] |= Points | (f.point_size >= 0 ? HasSize : 0) | (r[157] && !f.transformed ? Scaled : 0);
    if (r[137] && !f.transformed)
    {
        key[0] |= Lit | (r[29] ? Shines : 0) | (r[142] ? LocalViewer : 0);
        for (unsigned i = 0; i < 4 && r[141]; ++i)
            if ((r[145 + i] == 1 && f.diffuse >= 0) || (r[145 + i] == 2 && f.specular >= 0)) key[0] |= r[145 + i] << (SourceShift + 2 * i);
        unsigned lights = 0;
        for (const auto &l : s.lights)
        {
            if (!l.enabled || l.type < 1 || l.type > 3) continue;
            if (lights == 8) return false;
            key[1] |= l.type << 2 * lights++;
        }
    }
    for (unsigned i = 0; i < stages; ++i)
    {
        const unsigned index = s.stage[i][11], made = f.transformed ? 0 : index >> 16;
        if (made > 3) return false;
        unsigned how = made << 3 | (f.texture[index & 7] >= 0 ? std::clamp(f.texture_size[index & 7], 1u, 4u) : 0);
        if ((s.stage[i][24] & 255) && !f.transformed)
            for (unsigned j = 0; j < 16; ++j)
                if (s.texture[i][j] != (j % 5 == 0 ? 1.0f : 0.0f)) { how |= 32; break; }
        key[2 + i / 4] |= how << 8 * (i % 4);
    }
    return true;
}
inline void Column(std::vector<Vec> &to, const float *m, unsigned columns)
{
    for (unsigned j = 0; j < columns; ++j) to.push_back({{m[j], m[4 + j], m[8 + j], m[12 + j]}});
}
// In the order in which Shader() reads them. `points` are the smallest and largest point of the card.
inline void Constants(const Gpu::State &s, const unsigned (&key)[Words], unsigned stages, float width, float height, const float (&points)[2], std::vector<Vec> &c)
{
    c.clear();
    const auto point = [&] {
        if (!(key[0] & Points)) return;
        const Fixed::PointStates p(s);
        c.push_back({{p.size, std::clamp(p.low, points[0], points[1]), std::clamp(p.high, points[0], points[1]), height}});
        c.push_back({{p.scale[0], p.scale[1], p.scale[2], 0}});
    };
    c.push_back({{1 / width, 1 / height, s.material.power, 0}});
    c.push_back({{Fixed::Float(s.render[36]), Fixed::Float(s.render[37]), Fixed::Float(s.render[38]), 0}});
    if (key[0] & Ready)
    {
        c.push_back({{s.viewport_x - 0.5f, s.viewport_y - 0.5f, 2 / width, 2 / height}});
        point();
        return;
    }
    const Fixed::Prepared p(s);
    Column(c, s.projection, 4);
    for (unsigned i = 0; i <= (key[0] >> BlendShift & 3); ++i)
    {
        Column(c, p.worldview[i], 4);
        Column(c, p.normals[i], 3);
        if (key[0] & Planes) Column(c, s.world[i], 4);
    }
    if (key[0] & Planes)
        for (unsigned i = 0; i < 6; ++i) c.push_back(s.render[152] & 1u << i ? Fixed::Load(s.clip_plane[i]) : Vec{});
    if (key[0] & Lit)
    {
        for (const float *color : {s.material.diffuse, s.material.specular, s.material.ambient, s.material.emissive}) c.push_back(Fixed::Load(color));
        c.push_back(Fixed::Color(s.render[139]));
        for (unsigned n = 0; n < p.light_count; ++n)
        {
            const auto &l = s.lights[p.light_indices[n]];
            const Vec at = p.light_position[p.light_indices[n]], to = p.light_direction[p.light_indices[n]];
            c.push_back({{at[0], at[1], at[2], l.range > 0 ? l.range : 3e37f}});
            c.push_back({{to[0], to[1], to[2], l.falloff}});
            const float outer = std::cos(l.phi * 0.5f);
            c.push_back({{l.attenuation[0], l.attenuation[1], l.attenuation[2], outer}});
            c.push_back(Fixed::Load(l.diffuse));
            c.push_back(Fixed::Load(l.specular));
            c.push_back({{l.ambient[0], l.ambient[1], l.ambient[2], std::cos(l.theta * 0.5f)}});
        }
    }
    for (unsigned i = 0; i < stages; ++i) if (key[2 + i / 4] >> 8 * (i % 4) & 32) Column(c, s.texture[i], 4);
    point();
}
// The attributes: position, color and secondary as Direct3D packs them, extra
// the blend weights, clip0 the normal. Varyings as the other vertex shaders.
inline std::string Shader(const unsigned (&key)[Words], unsigned stages, unsigned constants, bool colors_times_w)
{
    const unsigned k = key[0], blend = k >> BlendShift & 3;
    unsigned at = 2;
    auto c = [](unsigned i) { return "vk[" + Text(i) + "]"; };
    auto by = [&](const std::string &v, unsigned columns) {   // the vector v times the next matrix
        std::string s = "vec" + Text(columns) + "(";
        for (unsigned i = 0; i < columns; ++i) s += std::string(i ? "," : "") + "dot(" + v + "," + c(at + i) + ")";
        at += columns;
        return s + ")";
    };
    std::string s = "uniform vec4 vk[" + Text(constants) + "];\nattribute vec4 position,color,secondary,extra,clip0" + (key[0] & HasSize ? ",clip1" : "") + ";\ninvariant gl_Position;\n";
    for (unsigned i = 0; i < stages; ++i) s += "attribute vec4 coords" + Text(i) + ";varying vec4 texcoord" + Text(i) + ";\n";
    if (k & Planes) s += "varying vec3 v_clip0,v_clip1;\n";
    s += "vec3 unit(vec3 v){float n=dot(v,v);return n>0.0?v*inversesqrt(n):v;}\n"
         "void main(){vec4 p=vec4(position.xyz,1.0),n=vec4(clip0.xyz,0.0),eye=vec4(0.0),world=vec4(0.0);vec3 normal=vec3(0.0);float w=1.0,left=1.0;\n"
         "vec4 d=" + std::string(k & HasDiffuse ? "color.bgra" : "vec4(1.0)") + ",e=" + (k & HasSpecular ? "secondary.bgra" : "vec4(0.0,0.0,0.0,1.0)") + ",a=d,b=e;\n";
    const unsigned projection = at;
    at += k & Ready ? 1 : 4;
    for (unsigned i = 0; i <= blend && !(k & Ready); ++i)
    {
        static const char part[] = "xyz";
        if (blend) s += i < blend ? std::string("w=extra.") + part[i] + ";left-=w;\n" : "w=left;\n";
        s += "eye+=" + by("p", 4) + "*w;\nnormal+=" + by("n", 3) + "*w;\n";
        if (k & Planes) s += "world+=" + by("p", 4) + "*w;\n";
    }
    if (k & Normalize) s += "normal=unit(normal);\n";
    if (k & Planes)
    {
        s += "v_clip0=vec3(dot(world," + c(at) + "),dot(world," + c(at + 1) + "),dot(world," + c(at + 2) + "));v_clip1=vec3(dot(world," +
             c(at + 3) + "),dot(world," + c(at + 4) + "),dot(world," + c(at + 5) + "));\n";
        at += 6;
    }
    if (k & Lit)
    {
        std::string material[4];
        for (unsigned i = 0; i < 4; ++i)
        {
            const unsigned source = k >> (SourceShift + 2 * i) & 3;
            material[i] = source == 1 ? "a" : source == 2 ? "b" : c(at + i);
        }
        s += "vec3 ambient=" + c(at + 4) + ".rgb,diffuse=vec3(0.0),specular=vec3(0.0),viewer=" +
             (k & LocalViewer ? "unit(-eye.xyz)" : "vec3(0.0,0.0,-1.0)") + ",to;float strength,ndl;\n";
        at += 5;
        for (unsigned lights = key[1]; lights; lights >>= 2, at += 6)
        {
            const unsigned type = lights & 3;
            const std::string where = c(at), dir = c(at + 1), fade = c(at + 2);
            if (type == 3) s += "to=-" + dir + ".xyz;strength=1.0;\n";
            else
            {
                s += "{vec3 delta=" + where + ".xyz-eye.xyz;float far=sqrt(dot(delta,delta)),fall=" + fade + ".x+far*(" + fade + ".y+far*" + fade +
                     ".z);to=far>0.0?delta/far:vec3(0.0,0.0,-1.0);strength=far>" + where + ".w?0.0:fall>0.0?1.0/fall:1.0;\n";
                if (type == 2)
                    s += "float rho=-dot(to," + dir + ".xyz),outer=" + fade + ".w,inner=" + c(at + 5) + ".w;strength*=rho<=outer?0.0:rho<inner?pow((rho-outer)/max(inner-outer,0.000001)," +
                         dir + ".w):1.0;\n";
                s += "}\n";
            }
            s += "ndl=max(dot(normal,to),0.0);ambient+=" + c(at + 5) + ".rgb*strength;diffuse+=" + c(at + 3) + ".rgb*(ndl*strength);\n";
            if (k & Shines)
                s += "if(ndl>0.0)specular+=" + c(at + 4) + ".rgb*(pow(max(dot(normal,unit(to+viewer)),0.0000001),vk[0].z)*strength);\n";
        }
        s += "d=clamp(vec4(" + material[3] + ".rgb+ambient*" + material[2] + ".rgb+diffuse*" + material[0] + ".rgb," + material[0] +
             ".a),0.0,1.0);e=vec4(clamp(specular*" + material[1] + ".rgb,0.0,1.0),1.0);\n";
    }
    if (const unsigned fog = k >> FogShift & 3)
        s += std::string("{float far=") + (k & RangeFog ? "sqrt(dot(eye.xyz,eye.xyz))" : "abs(eye.z)") + ";e.a=clamp(" +
             (fog == 3 ? "(vk[1].y-far)/max(vk[1].y-vk[1].x,0.000001)" : fog == 1 ? "exp(-vk[1].z*far)" : "exp(-vk[1].z*vk[1].z*far*far)") + ",0.0,1.0);}\n";
    const unsigned textures = at;
    at = projection;
    if (k & Ready)
        s += std::string("w=position.w!=0.0?1.0/position.w:1.0;p=vec4(((position.xy-vk[2].xy)*vk[2].zw-1.0)*w,position.z*w,w);v_extra=vec2(") +
             (k & EyeDepth ? "w" : "position.z") + ",w);\n";
    else
        s += "p=" + by("eye", 4) + ";\nv_extra=vec2(" + (k & EyeDepth ? "eye.z" : "p.w!=0.0?p.z/p.w:0.0") + ",p.w);p.x+=p.w*vk[0].x;p.y=p.w*vk[0].y-p.y;\n";
    s += colors_times_w ? "v_diffuse=d*p.w;v_specular=e*p.w;\n" : "v_diffuse=d;v_specular=e;\n";
    at = textures;
    for (unsigned i = 0; i < stages; ++i)
    {
        const unsigned how = key[2 + i / 4] >> 8 * (i % 4), made = how >> 3 & 3;
        const std::string in = "coords" + Text(i);
        // As Rest of Convert: what follows the last coordinate counts as one.
        static const char *const carried[] = {"0.0,0.0,1.0,0.0", ".x,1.0,0.0,0.0", ".xy,1.0,0.0", ".xyz,1.0", ""};
        std::string t = made == 1   ? "vec4(normal,1.0)"
                        : made == 2 ? "vec4(eye.xyz,1.0)"
                        : made == 3 ? "vec4(reflect(unit(eye.xyz),normal),1.0)"
                                    : (how & 7) == 0 ? std::string("vec4(") + carried[0] + ")" : (how & 7) == 4 ? in : "vec4(" + in + carried[how & 7] + ")";
        s += "{vec4 t=" + t + ";texcoord" + Text(i) + "=";
        s += (how & 32 ? by("t", 4) : std::string("t")) + ";}\n";
    }
    if (k & Points)
    {
        const std::string of = c(at + 1);
        s += "{float far=sqrt(dot(eye.xyz,eye.xyz));gl_PointSize=clamp(" + (k & HasSize ? "clip1.x" : c(at) + ".x") +
             (k & Scaled ? "*" + c(at) + ".w*inversesqrt(max(" + of + ".x+far*(" + of + ".y+far*" + of + ".z),1e-12))" : std::string()) + "," + c(at) + ".y," + c(at) + ".z);}\n";
    }
    return s + "gl_Position=vec4(p.xy,2.0*p.z-p.w,p.w);}\n";
}
} // namespace HostOpenGL::Transform
