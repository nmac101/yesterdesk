// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../src/gpu_backend.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>
namespace HostOpenGL::Fixed
{
struct Vec
{
    float v[4] = {};
    float &operator[](unsigned i) { return v[i]; }
    float operator[](unsigned i) const { return v[i]; }
};
inline Vec Load(const float *p)
{
    Vec r;
    memcpy(r.v, p, sizeof r.v);
    return r;
}
inline Vec Color(unsigned c)
{
    return {{float((c >> 16) & 255) / 255, float((c >> 8) & 255) / 255, float(c & 255) / 255,
             float(c >> 24) / 255}};
}
inline Vec Add(Vec a, Vec b)
{
    for (unsigned i = 0; i < 4; ++i)
        a[i] += b[i];
    return a;
}
inline Vec Mul(Vec a, float b)
{
    for (float &v : a.v)
        v *= b;
    return a;
}
inline Vec Product(Vec a, Vec b)
{
    for (unsigned i = 0; i < 4; ++i)
        a[i] *= b[i];
    return a;
}
inline float Dot(Vec a, Vec b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vec Normal(Vec a)
{
    float n = std::sqrt(Dot(a, a));
    return n > 0 ? Mul(a, 1 / n) : a;
}
inline Vec Transform(Vec p, const float *m)
{
    Vec r;
    for (unsigned j = 0; j < 4; ++j)
        for (unsigned i = 0; i < 4; ++i)
            r[j] += p[i] * m[i * 4 + j];
    return r;
}
inline void Multiply(const float *a, const float *b, float *r)
{
    for (unsigned i = 0; i < 4; ++i)
        for (unsigned j = 0; j < 4; ++j)
        {
            r[i * 4 + j] = 0;
            for (unsigned k = 0; k < 4; ++k)
                r[i * 4 + j] += a[i * 4 + k] * b[k * 4 + j];
        }
}
inline Vec TransformNormal(Vec n, const float *m)
{
    // Inverse transpose of the world-view 3x3, including nonuniform scales.
    const float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    float det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    if (std::abs(det) < 1e-20f)
        return n;
    return {{(n[0] * (e * i - f * h) + n[1] * (c * h - b * i) + n[2] * (b * f - c * e)) / det,
             (n[0] * (f * g - d * i) + n[1] * (a * i - c * g) + n[2] * (c * d - a * f)) / det,
             (n[0] * (d * h - e * g) + n[1] * (b * g - a * h) + n[2] * (a * e - b * d)) / det, 0}};
}
inline float Float(unsigned bits)
{
    float r;
    memcpy(&r, &bits, 4);
    return r;
}
inline float Fog(unsigned mode, float depth, const Gpu::State &s)
{
    const float start = Float(s.render[36]), end = Float(s.render[37]), density = Float(s.render[38]);
    float f = mode == 3   ? (end - depth) / std::max(end - start, 1e-6f)
              : mode == 1 ? std::exp(-density * depth)
                          : std::exp(-density * density * depth * depth);
    return std::clamp(f, 0.0f, 1.0f);
}
struct Vertex
{
    Vec position, color, specular, tex[8];
    float depth = 0, point_size = 1, clip[6] = {1, 1, 1, 1, 1, 1};
};
struct Prepared
{
    float worldview[4][16] = {}, normals[4][16] = {};
    Vec light_position[Gpu::State::Lights], light_direction[Gpu::State::Lights];
    unsigned light_indices[Gpu::State::Lights] = {}, light_count = 0;
    explicit Prepared(const Gpu::State &s)
    {
        for (unsigned i = 0; i < 4; ++i)
        {
            Multiply(s.world[i], s.view, worldview[i]);
            for (unsigned axis = 0; axis < 3; ++axis)
            {
                Vec basis;
                basis[axis] = 1;
                Vec n = TransformNormal(basis, worldview[i]);
                for (unsigned j = 0; j < 3; ++j)
                    normals[i][axis * 4 + j] = n[j];
            }
        }
        for (unsigned i = 0; i < Gpu::State::Lights; ++i)
        {
            const auto &l = s.lights[i];
            if (!l.enabled || l.type < 1 || l.type > 3)
                continue;
            light_indices[light_count++] = i;
            Vec p = {{l.position[0], l.position[1], l.position[2], 1}}, d;
            memcpy(d.v, l.direction, 12);
            light_position[i] = Transform(p, s.view);
            light_direction[i] = Normal(Transform(d, s.view));
        }
    }
};
inline Vec ReadColor(const unsigned char *p, int offset, Vec fallback)
{
    if (offset < 0)
        return fallback;
    unsigned c;
    memcpy(&c, p + offset, 4);
    return Color(c);
}
inline Vec Source(unsigned source, Vec material, const Gpu::VertexLayout &f, Vec diffuse, Vec specular)
{
    return source == 1 && f.diffuse >= 0 ? diffuse : source == 2 && f.specular >= 0 ? specular : material;
}
// D3DRS_POINTSIZE and its kin. A program that never set one has zero there.
struct PointStates
{
    float size, low, high, scale[3];
    bool scaled;
    explicit PointStates(const Gpu::State &s) : size(s.render[154] ? Float(s.render[154]) : 1), low(Float(s.render[155])),
        high(s.render[166] ? Float(s.render[166]) : 3e37f), scale{Float(s.render[158]), Float(s.render[159]), Float(s.render[160])}, scaled(s.render[157] != 0) {}
};
inline Vertex Convert(const unsigned char *p, const Gpu::VertexLayout &f, const Gpu::State &s, int width,
                      int height, const Prepared *prepared = nullptr, unsigned texture_stages = 8,
                      unsigned texture_transforms = 0xff)
{
    Vertex o;
    Vec position = {{0, 0, 0, 1}}, world, eye, normal;
    memcpy(position.v, p, 12);
    if (f.transformed)
        memcpy(&position[3], p + 12, 4);
    o.color = ReadColor(p, f.diffuse, {{1, 1, 1, 1}});
    o.specular = ReadColor(p, f.specular, {{0, 0, 0, 1}});
    const float vw = float(s.viewport_width ? s.viewport_width : width),
                vh = float(s.viewport_height ? s.viewport_height : height);
    if (f.clip_space)
    {
        o.position = position;
        o.position[1] = -o.position[1];
        o.depth = position[3] ? position[2] / position[3] : 0;
    }
    else if (f.transformed)
    {
        const float w = position[3] ? 1 / position[3] : 1;
        o.position = {{((position[0] - s.viewport_x + 0.5f) * 2 / vw - 1) * w,
                       ((position[1] - s.viewport_y + 0.5f) * 2 / vh - 1) * w, position[2] * w, w}};
        o.depth = ((s.projection[15] == 0 && s.projection[11] != 0) || s.w_far > 1) ? w : position[2];
    }
    else
    {
        Vec n;
        if (f.normal >= 0)
            memcpy(n.v, p + f.normal, 12);
        const unsigned blend = s.render[151] <= 3 ? std::min(s.render[151], std::min(f.weights, 3u)) : 0;
        float left = 1;
        for (unsigned i = 0; i <= blend; ++i)
        {
            float weight = left;
            if (i < blend)
            {
                memcpy(&weight, p + 12 + i * 4, 4);
                left -= weight;
            }
            float wv_storage[16];
            const float *wv = prepared ? prepared->worldview[i] : wv_storage;
            if (!prepared)
                Multiply(s.world[i], s.view, wv_storage);
            world = Add(world, Mul(Transform(position, s.world[i]), weight));
            eye = Add(eye, Mul(Transform(position, wv), weight));
            normal = Add(normal,
                         Mul(prepared ? Transform(n, prepared->normals[i]) : TransformNormal(n, wv), weight));
        }
        if (s.render[143])
            normal = Normal(normal);
        if (s.render[137])
        {
            const bool cv = s.render[141];
            Vec md = cv ? Source(s.render[145], Load(s.material.diffuse), f, o.color, o.specular)
                        : Load(s.material.diffuse);
            Vec ms = cv ? Source(s.render[146], Load(s.material.specular), f, o.color, o.specular)
                        : Load(s.material.specular);
            Vec ma = cv ? Source(s.render[147], Load(s.material.ambient), f, o.color, o.specular)
                        : Load(s.material.ambient);
            Vec me = cv ? Source(s.render[148], Load(s.material.emissive), f, o.color, o.specular)
                        : Load(s.material.emissive);
            Vec ambient = Color(s.render[139]), diffuse, specular;
            Vec viewer = s.render[142] ? Normal(Mul(eye, -1)) : Vec{{0, 0, -1, 0}};
            for (unsigned light = 0; light < (prepared ? prepared->light_count : Gpu::State::Lights); ++light)
            {
                const unsigned i = prepared ? prepared->light_indices[light] : light;
                const auto &l = s.lights[i];
                if (!l.enabled || l.type < 1 || l.type > 3)
                    continue;
                Vec dir;
                memcpy(dir.v, l.direction, 12);
                dir = prepared ? prepared->light_direction[i] : Normal(Transform(dir, s.view));
                Vec to = Mul(dir, -1);
                float strength = 1;
                if (l.type != 3)
                {
                    Vec lp = {{l.position[0], l.position[1], l.position[2], 1}};
                    Vec delta =
                        Add(prepared ? prepared->light_position[i] : Transform(lp, s.view), Mul(eye, -1));
                    float distance = std::sqrt(Dot(delta, delta));
                    if (l.range > 0 && distance > l.range)
                        continue;
                    to = distance > 0 ? Mul(delta, 1 / distance) : Vec{{0, 0, -1, 0}};
                    float attenuation = l.attenuation[0] + l.attenuation[1] * distance +
                                        l.attenuation[2] * distance * distance;
                    strength = attenuation > 0 ? 1 / attenuation : 1;
                    if (l.type == 2)
                    {
                        float rho = Dot(Mul(to, -1), dir), outer = std::cos(l.phi * 0.5f),
                              inner = std::cos(l.theta * 0.5f);
                        if (rho <= outer)
                            continue;
                        if (rho < inner)
                            strength *= std::pow((rho - outer) / std::max(inner - outer, 1e-6f), l.falloff);
                    }
                }
                float ndl = std::max(Dot(normal, to), 0.0f);
                ambient = Add(ambient, Mul(Load(l.ambient), strength));
                diffuse = Add(diffuse, Mul(Load(l.diffuse), ndl * strength));
                if (s.render[29] && ndl > 0)
                    specular = Add(
                        specular,
                        Mul(Load(l.specular),
                            std::pow(std::max(Dot(normal, Normal(Add(to, viewer))), 0.0f), s.material.power) *
                                strength));
            }
            o.color = Add(me, Add(Product(ambient, ma), Product(diffuse, md)));
            o.color[3] = md[3];
            o.specular = Product(specular, ms);
            o.specular[3] = 1;
            for (float &c : o.color.v)
                c = std::clamp(c, 0.0f, 1.0f);
            for (float &c : o.specular.v)
                c = std::clamp(c, 0.0f, 1.0f);
        }
        if (s.render[28] && !s.render[35] && s.render[140])
            o.specular[3] = Fog(s.render[140], s.render[48] ? std::sqrt(Dot(eye, eye)) : std::abs(eye[2]), s);
        o.position = Transform(eye, s.projection);
        o.depth = s.projection[15] == 0 && s.projection[11] != 0 ? eye[2]
                  : o.position[3]                                ? o.position[2] / o.position[3]
                                                                 : 0;
        o.position[0] += o.position[3] / vw;
        o.position[1] = -o.position[1] + o.position[3] / vh;
        if (s.render[136])
            for (unsigned i = 0; i < 6; ++i)
                if (s.render[152] & (1u << i))
                {
                    o.clip[i] = 0;
                    for (unsigned j = 0; j < 4; ++j)
                        o.clip[i] += world[j] * s.clip_plane[i][j];
                }
    }
    const PointStates points(s);
    o.point_size = points.size;
    if (f.point_size >= 0)
        memcpy(&o.point_size, p + f.point_size, 4);
    if (points.scaled && !f.transformed && !f.clip_space)
    {
        const float far = std::sqrt(eye[0] * eye[0] + eye[1] * eye[1] + eye[2] * eye[2]);
        o.point_size *= vh / std::sqrt(std::max(points.scale[0] + far * (points.scale[1] + far * points.scale[2]), 1e-12f));
    }
    o.point_size = std::min(std::max(o.point_size, points.low), points.high);
    for (unsigned stage = 0; stage < texture_stages; ++stage)
    {
        unsigned index = s.stage[stage][11];
        // The value after the last coordinate a vertex carries counts as one:
        // a matrix moves u and v by its third row.
        static constexpr Vec Rest[4] = {{{0, 1, 0, 0}}, {{0, 0, 1, 0}}, {{0, 0, 0, 1}}, {{0, 0, 0, 0}}};
        Vec t = Rest[1];
        if (!f.transformed && (index >> 16) == 1)
            t = normal;
        else if (!f.transformed && (index >> 16) == 2)
            t = eye;
        else if (!f.transformed && (index >> 16) == 3)
        {
            Vec e = Normal(eye);
            t = Add(e, Mul(normal, -2 * Dot(e, normal)));
        }
        else if (f.texture[index & 7] >= 0)
        {
            const unsigned carried = std::clamp(f.texture_size[index & 7], 1u, 4u);
            t = Rest[carried - 1];
            memcpy(t.v, p + f.texture[index & 7], carried * 4);
        }
        if (!f.transformed && index >> 16)
            t[3] = 1;   // a generated one has three
        if ((s.stage[stage][24] & 255) && (texture_transforms & (1u << stage)))
            t = Transform(t, s.texture[stage]);
        o.tex[stage] = t;
    }
    return o;
}

struct ShaderVertex
{
    Vec inputs[16];
};
struct GlideUniforms
{
    unsigned color[4] = {}, alpha[4] = {}, tmu_rgb[2][4] = {}, tmu_alpha[2][4] = {};
    Vec tex_scale[2], detail[2], constant_color, constant_other, fog_color;
    unsigned flags[4] = {}, tests[4] = {};
    int depth[4] = {};
    float fog_table[64] = {};
};
static_assert(sizeof(GlideUniforms) == 512);
inline void Glide(const Gpu::GlideState &g, int width, int height, const bool *textured, Gpu::State &state,
                  GlideUniforms &u)
{
        state.viewport_width = width;
        state.viewport_height = height;
        state.render[7] = g.depth_mode != 0;
        state.render[14] = g.depth_mask;
        state.render[23] = (g.depth_function & 7) + 1;
        state.render[22] = 1;
        state.render[168] = (g.rgb_mask ? 7 : 0) | (g.alpha_mask ? 8 : 0);
        state.render[174] = 1;
        memcpy(state.scissor, g.clip, sizeof state.scissor);
        auto blend = [](unsigned v, bool destination)
        {
            // GR_BLEND_ to D3DBLEND_, with separate color/alpha factors.
            static const unsigned factors[] = {1, 5, 9, 7, 2, 6, 10, 8};
            if (v == 2)
                return destination ? 3u : 9u;
            if (v == 6)
                return destination ? 4u : 10u;
            if (v == 15)
                return destination ? 3u : 11u;
            return v < 8 ? factors[v] : 1u;
        };
        state.render[27] =
            !(g.rgb_source == 4 && g.rgb_destination == 0 && g.alpha_source == 4 && g.alpha_destination == 0);
        state.render[19] = blend(g.rgb_source, false);
        state.render[20] = blend(g.rgb_destination, true);
        state.render[206] = 1;
        state.render[207] = blend(g.alpha_source, false);
        state.render[208] = blend(g.alpha_destination, true);
        const unsigned color[] = {g.color_function, g.color_factor, g.color_local, g.color_other};
        const unsigned alpha[] = {g.alpha_function, g.alpha_factor, g.alpha_local, g.alpha_other};
        memcpy(u.color, color, sizeof color);
        memcpy(u.alpha, alpha, sizeof alpha);
        for (unsigned i = 0; i < 2; ++i)
        {
            const auto &t = g.tmu[i];
            u.tmu_rgb[i][0] = t.rgb_function;
            u.tmu_rgb[i][1] = t.rgb_factor;
            u.tmu_rgb[i][2] = unsigned(t.rgb_invert) | (unsigned(t.alpha_invert) << 1);
            u.tmu_rgb[i][3] = t.textured && textured[i];
            u.tmu_alpha[i][0] = t.alpha_function;
            u.tmu_alpha[i][1] = t.alpha_factor;
            u.tmu_alpha[i][3] = t.mipmap != 0;
            const float w = float(std::max(t.width, 1)), h = float(std::max(t.height, 1));
            u.tex_scale[i] = {{(w >= h ? 1 : h / w) / 256, (h >= w ? 1 : w / h) / 256, t.lod_bias,
                               g.scale > 1 ? std::log2(g.scale) : 0}};
            u.detail[i] = {{float(t.detail_bias), float(t.detail_scale), t.detail_max, 0}};
            state.stage[i][13] = t.clamp_s ? 3 : 1;
            state.stage[i][14] = t.clamp_t ? 3 : 1;
            state.stage[i][16] = t.mag_bilinear ? 2 : 1;
            state.stage[i][17] = t.min_bilinear ? 2 : 1;
            state.stage[i][18] = t.mipmap ? 2 : 1;
        }
        u.constant_color = Color(g.constant_color);
        u.constant_other = Color(g.constant_split ? g.constant_other : g.constant_color);
        u.fog_color = Color(g.fog_color);
        u.flags[0] = g.color_invert;
        u.flags[1] = g.alpha_invert;
        u.flags[2] = unsigned(g.chroma_key) | (unsigned(g.alpha_bit_test) << 1);
        u.flags[3] = g.chroma_value & 0xffffff;
        u.tests[0] = g.alpha_test & 7;
        u.tests[1] = g.alpha_reference & 255;
        u.tests[2] = g.fog_mode;
        u.tests[3] = g.depth_mode;
        u.depth[0] = g.depth_bias;
        for (unsigned i = 0; i < 64; ++i)
            u.fog_table[i] = float(g.fog_table[i]);
}
// How many vertices a draw names, none for one outside its buffer.
inline unsigned VertexCount(const Gpu::Draw &draw)
{
        unsigned count = draw.index_count;
        if (!draw.indices)
        {
            if (!draw.primitive_count || draw.first_vertex >= draw.vertex_count)
                return 0;
            uint64_t requested = draw.primitive_count;
            switch (draw.primitive)
            {
            case Gpu::PointList: break;
            case Gpu::LineList: requested *= 2; break;
            case Gpu::LineStrip: requested += 1; break;
            case Gpu::TriangleList: requested *= 3; break;
            case Gpu::TriangleStrip:
            case Gpu::TriangleFan: requested += 2; break;
            default: return 0;
            }
            // DP2 draws share a vertex buffer and each names only its own primitives.
            count = unsigned(std::min<uint64_t>(requested, draw.vertex_count - draw.first_vertex));
        }
        return count;
}
// A draw of the OpenGL front end whose vertices the GPU can read as they are.
inline bool Packed(const Gpu::Draw &draw, const Gpu::State &state, unsigned count)
{
        const bool packed = draw.fvf == (0x4002 | 0x40 | 0x80 | 0x200 | (2u << 16) | (2u << 18)) &&
                            draw.stride == 56 && draw.vertex_count <= 1000000 && draw.vertex_count <= count * 4 &&
                            !state.vertex_shader.tokens && !state.pixel_shader.tokens && state.render[9] != 1 &&
                            state.render[7] != 2 && !state.render[136] &&
                            state.stage[2][1] <= 1 && state.stage[0][11] == 0 &&
                            (state.stage[1][1] <= 1 || state.stage[1][11] == 1);
        if (!packed)
            return false;
            for (unsigned unit = 0; unit < 2; ++unit)
                if (state.stage[unit][24] & 255)
                    for (unsigned i = 0; i < 16; ++i)
                        if (state.texture[unit][i] != (i % 5 == 0 ? 1.0f : 0.0f)) return false;
        return true;
}
// The vertices of a draw as the shaders of a backend take them.
struct Assembler
{
    std::vector<ShaderVertex> shader_vertices;
    std::vector<Vertex> converted, flat_vertices;
    std::vector<unsigned> vertex_remap, index_data;
    // True when flat shading took the primitives apart into a list.
    bool Build(const Gpu::Draw &draw, const Gpu::State &state, unsigned count, int width, int height,
               float min_point, float max_point)
    {
        const auto f = Gpu::VertexLayout::Of(draw.fvf);
        const bool programmable_vertex = state.vertex_shader.tokens != nullptr;
        converted.clear();
        converted.reserve(count);
        shader_vertices.clear();
        if (programmable_vertex)
            shader_vertices.reserve(count);
        index_data.clear();
        const bool indexed = draw.indices && (programmable_vertex || state.render[9] != 1);
        if (draw.vertex_count > 1000000)
            return false;
        if (indexed)
        {
            vertex_remap.assign(draw.vertex_count, ~0u);
            index_data.reserve(count);
        }
        std::unique_ptr<Prepared> prepared;
        if (!programmable_vertex && !f.transformed && !f.clip_space)
            prepared = std::make_unique<Prepared>(state);
        unsigned texture_stages = 8, texture_transforms = 0;
        if (!state.pixel_shader.tokens)
        {
            texture_stages = 0;
            while (texture_stages < 8 && state.stage[texture_stages][1] > 1) ++texture_stages;
        }
        // Vertices that come transformed carry their texture coordinates as
        // they are, whatever matrix the stage still has set (the Touhou games
        // draw their sprites so, right after a scene of their own).
        for (unsigned stage = 0; stage < texture_stages && (!f.transformed || f.clip_space); ++stage)
            if (state.stage[stage][24] & 255)
                for (unsigned i = 0; i < 16; ++i)
                    if (state.texture[stage][i] != (i % 5 == 0 ? 1.0f : 0.0f))
                    { texture_transforms |= 1u << stage; break; }
        for (unsigned i = 0; i < count; ++i)
        {
            const uint64_t raw_index =
                draw.indices ? uint64_t(draw.indices[i]) + draw.base_vertex : uint64_t(i) + draw.first_vertex;
            if (raw_index >= draw.vertex_count)
            {
                converted.clear();
                return false;
            }
            const unsigned index = unsigned(raw_index);
            if (indexed)
            {
                if (vertex_remap[index] != ~0u)
                {
                    index_data.push_back(vertex_remap[index]);
                    continue;
                }
                vertex_remap[index] = unsigned(converted.size());
                index_data.push_back(unsigned(converted.size()));
            }
            if (programmable_vertex)
            {
                ShaderVertex v;
                for (auto &r : v.inputs)
                    r = {{0, 0, 0, 1}};
                memcpy(v.inputs, draw.vertices + size_t(index) * draw.stride, draw.stride);
                shader_vertices.push_back(v);
                converted.emplace_back();
                continue;
            }
            auto v = Convert(draw.vertices + size_t(index) * draw.stride, f, state, width, height,
                                    prepared.get(), texture_stages, texture_transforms);
            v.point_size = std::clamp(v.point_size, min_point, max_point);
            converted.push_back(v);
        }
        if (state.render[9] == 1 && !programmable_vertex)
        {
            flat_vertices.clear();
            auto emit = [&](unsigned first, unsigned second, unsigned third, bool triangle)
            {
                const unsigned indices[] = {first, second, third};
                for (unsigned j = 0; j < (triangle ? 3u : 2u); ++j)
                {
                    auto v = converted[indices[j]];
                    v.color = converted[first].color;
                    v.specular = converted[first].specular;
                    flat_vertices.push_back(v);
                }
            };
            if (draw.primitive == Gpu::TriangleList)
                for (unsigned i = 0; i + 2 < count; i += 3)
                    emit(i, i + 1, i + 2, true);
            else if (draw.primitive == Gpu::TriangleFan)
                for (unsigned i = 1; i + 1 < count; ++i)
                    emit(0, i, i + 1, true);
            else if (draw.primitive == Gpu::TriangleStrip)
                for (unsigned i = 0; i + 2 < count; ++i)
                {
                    const size_t start = flat_vertices.size();
                    emit(i, i + 1, i + 2, true);
                    if (i & 1)
                        std::swap(flat_vertices[start + 1], flat_vertices[start + 2]);
                }
            else if (draw.primitive == Gpu::LineList)
                for (unsigned i = 0; i + 1 < count; i += 2)
                    emit(i, i + 1, 0, false);
            else if (draw.primitive == Gpu::LineStrip)
                for (unsigned i = 0; i + 1 < count; ++i)
                    emit(i, i + 1, 0, false);
            if (draw.primitive != Gpu::PointList)
            {
                converted.swap(flat_vertices);
                return true;
            }
        }
        return false;
    }
    void BuildGlide(const Gpu::GlideVertex *vertices, unsigned count, float scale, int width, int height,
                    float min_point, float max_point)
    {
        converted.clear();
        converted.reserve(count);
        for (unsigned i = 0; i < count; ++i)
        {
            const auto &v = vertices[i];
            Vertex out;
            out.position = {{v.x * scale * 2 / width - 1, v.y * scale * 2 / height - 1, .5f, 1}};
            out.color = {{v.r, v.g, v.b, v.a}};
            out.specular[0] = v.oow;
            out.depth = v.ooz;
            out.point_size = std::clamp(scale, min_point, max_point);
            out.tex[0] = {{v.s0, v.t0, v.q0, 1}};
            out.tex[1] = {{v.s1, v.t1, v.q1, 1}};
            converted.push_back(out);
        }
    }
};
} // namespace HostOpenGL::Fixed
