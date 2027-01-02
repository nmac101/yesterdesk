// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/direct3d_state.h"
#include "../src/gpu_backend.h"
#include "host_gpu.h"
#include "host_opengl_texture.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <random>
#include <vector>
static void Test16(unsigned green_bits)
{
    // Every packed value, including RGB555's unused high bit and padded rows.
    std::vector<unsigned short> values(256 * 257, 0xa5a5);
    for (unsigned y = 0; y < 256; ++y)
        for (unsigned x = 0; x < 256; ++x)
            values[y * 257 + x] = y * 256 + x;
    Gpu::Surface surface;
    surface.bits = reinterpret_cast<unsigned char *>(values.data());
    surface.width = surface.height = 256;
    surface.pitch = 257 * 2;
    surface.bit_count = 16;
    surface.r_mask = green_bits == 6 ? 0xf800 : 0x7c00;
    surface.g_mask = green_bits == 6 ? 0x7e0 : 0x3e0;
    surface.b_mask = 0x1f;
    std::vector<unsigned char> decoded;
    assert(HostOpenGL::Texture::Decode(surface, decoded));
    for (unsigned v = 0; v < 65536; ++v)
    {
        assert(decoded[v * 4] == HostOpenGL::Texture::Channel(v, surface.r_mask));
        assert(decoded[v * 4 + 1] == HostOpenGL::Texture::Channel(v, surface.g_mask));
        assert(decoded[v * 4 + 2] == HostOpenGL::Texture::Channel(v, surface.b_mask));
        assert(decoded[v * 4 + 3] == 255);
    }
    // All 256 channel intensities, with different red/green/blue values.
    for (unsigned v = 0; v < 65536; ++v)
    {
        decoded[v * 4] = v & 255;
        decoded[v * 4 + 1] = v >> 8;
        decoded[v * 4 + 2] = (v * 17) & 255;
    }
    if (green_bits == 6)
        HostOpenGL::Texture::Encode16<6>(decoded.data(), surface);
    else
        HostOpenGL::Texture::Encode16<5>(decoded.data(), surface);
    for (unsigned y = 0; y < 256; ++y)
    {
        for (unsigned x = 0; x < 256; ++x)
        {
            const unsigned v = y * 256 + x;
            const auto *p = decoded.data() + v * 4;
            const unsigned expected = (((unsigned(p[0]) * 31 + 127) / 255) << (5 + green_bits)) |
                                      (((unsigned(p[1]) * ((1u << green_bits) - 1) + 127) / 255) << 5) |
                                      ((unsigned(p[2]) * 31 + 127) / 255);
            assert(values[y * 257 + x] == expected);
        }
        assert(values[y * 257 + 256] == 0xa5a5);
    }
}
// D3DFMT_Q8W8V8U8: four signed bytes u, v, w and q, each biased to 128 for
// zero in the texture the GPU samples; -128 is -1 like -127.
static void TestSignedBytesDecode()
{
    const unsigned texel = 0x807f0081u; // q -128, w 127, v 0, u -127
    Gpu::Surface surface;
    surface.bits = reinterpret_cast<unsigned char *>(const_cast<unsigned *>(&texel));
    surface.width = surface.height = 1;
    surface.pitch = 4;
    surface.bit_count = 32;
    surface.r_mask = 0xff;
    surface.g_mask = 0xff00;
    surface.b_mask = 0xff0000;
    surface.a_mask = 0xff000000u;
    surface.bump = true;
    assert(surface.SignedBytes());
    std::vector<unsigned char> decoded;
    assert(HostOpenGL::Texture::Decode(surface, decoded));
    assert(decoded[0] == 1 && decoded[1] == 128 && decoded[2] == 255 && decoded[3] == 1);
    puts("OPENGL SIGNED BYTES DECODE PASS: u, v, w and q of Q8W8V8U8 biased");
}
// Pixel shader 1.0 runs like 1.1, and a Q8W8V8U8 texture reaches a shader
// with all four channels signed, as on the Mac.
static void TestSignedBytesShader(Gpu::Backend &gpu)
{
    assert(gpu.SignedByteTextures());
    if (!gpu.PixelShaders())
    {
        puts("OPENGL SIGNED BYTES SHADER SKIP: no pixel shaders");
        return;
    }
    struct Textured
    {
        float x, y, z, rhw;
        unsigned color;
        float u, v;
    };
    const Textured triangle[] = {{4, 4, 0, 1, 0xffffffff, .5f, .5f},
                                 {60, 4, 0, 1, 0xffffffff, .5f, .5f},
                                 {4, 60, 0, 1, 0xffffffff, .5f, .5f}};
    std::vector<unsigned> pixels(64 * 64);
    Gpu::Surface surface;
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = 64;
    surface.pitch = 256;
    surface.bit_count = 32;
    surface.r_mask = 0xff0000;
    surface.g_mask = 0xff00;
    surface.b_mask = 0xff;
    // u +1, v -1, w -1, q +1.
    std::vector<unsigned> texels(4, 0x7f81817fu);
    Gpu::Surface texture = surface;
    texture.bits = reinterpret_cast<unsigned char *>(texels.data());
    texture.width = texture.height = 2;
    texture.pitch = 8;
    texture.r_mask = 0xff;
    texture.g_mask = 0xff00;
    texture.b_mask = 0xff0000;
    texture.a_mask = 0xff000000u;
    texture.bump = true;
    texture.owner = 1;
    texture.handle = 9;
    texture.generation = 1;
    Gpu::State state;
    state.viewport_width = state.viewport_height = 64;
    state.render[22] = 1;
    Gpu::Draw draw;
    draw.primitive = Gpu::TriangleList;
    draw.fvf = 0x144;
    draw.stride = sizeof(Textured);
    draw.vertices = reinterpret_cast<const unsigned char *>(triangle);
    draw.vertex_count = 3;
    draw.primitive_count = 1;
    auto run = [&](bool textured) {
        assert(gpu.Begin(surface, nullptr));
        gpu.Clear(1, 0xff000000, 1, 0, nullptr, 0, state);
        if (textured) gpu.SetTexture(0, &texture);
        gpu.Draw(draw, state);
        gpu.End();
        gpu.Sync(surface, false);
        return pixels[16 * 64 + 16] & 0xffffff;
    };
    // ps.1.0: mov r0, c0.
    const unsigned version_1_0[] = {0xffff0100u, 1, 0x800f0000u, 0xa0e40000u, 0xffff};
    state.pixel_shader = {version_1_0, 5, 101};
    state.ps_constants[0][1] = state.ps_constants[0][3] = 1;
    assert(run(false) == 0x00ff00);
    // ps.1.1: tex t0; mov r0, t0. Red is u; green and blue are v and w,
    // -1 and clamped to 0, where unsigned bytes would give a half or a
    // little more.
    const unsigned sample[] = {0xffff0101u, 0x42, 0xb00f0000u, 1, 0x800f0000u, 0xb0e40000u, 0xffff};
    state.pixel_shader = {sample, 7, 102};
    const unsigned color = run(true);
    if (color != 0xff0000) fprintf(stderr, "Q8W8V8U8 through ps.1.1: %06x\n", color);
    assert(color == 0xff0000);
    gpu.Release(surface.bits, pixels.size() * 4);
    gpu.Release(texture.bits, texels.size() * 4);
    puts("OPENGL SIGNED BYTES SHADER PASS: ps.1.0, and u, v, w of Q8W8V8U8 signed in ps.1.1");
}
static void TestBatches(Gpu::Backend &gpu)
{
    std::vector<unsigned> pixels(64, 0), other(64, 0);
    std::vector<unsigned short> depths(64, 0xffff);
    Gpu::Surface color;
    color.bits = reinterpret_cast<unsigned char *>(pixels.data());
    color.width = color.height = 8;
    color.pitch = 32;
    color.bit_count = 32;
    color.r_mask = 0xff0000;
    color.g_mask = 0xff00;
    color.b_mask = 0xff;
    Gpu::Surface depth = color;
    depth.bits = reinterpret_cast<unsigned char *>(depths.data());
    depth.pitch = 16;
    depth.bit_count = depth.z_bits = 16;
    depth.depth = true;
    Gpu::State state;
    state.viewport_width = state.viewport_height = 8;
    assert(gpu.Begin(color, &depth));
    gpu.Clear(3, 0xff0000ff, .5f, 0, nullptr, 0, state);
    gpu.End();
    // Consecutive logical batches retain both attachments and pending work.
    for (int x = 0; x < 7; ++x)
    {
        assert(gpu.Begin(color, &depth));
        const int rect[] = {x, 0, x + 1, 1};
        gpu.Clear(1, 0xffff0000, 1, 0, rect, 1, state);
        gpu.End();
    }
    Gpu::Surface next = color;
    next.bits = reinterpret_cast<unsigned char *>(other.data());
    assert(gpu.Begin(next, &depth));
    gpu.Clear(1, 0xff00ff00, 1, 0, nullptr, 0, state);
    gpu.End();
    // Return to the resident front buffer without replacing its pixels.
    assert(gpu.Begin(color, &depth));
    const int bottom[] = {7, 7, 8, 8};
    gpu.Clear(1, 0xffffff00, 1, 0, bottom, 1, state);
    gpu.End();
    gpu.Sync(color, false);
    gpu.Sync(next, false);
    gpu.Sync(depth, false);
    for (unsigned x = 0; x < 7; ++x)
        assert(pixels[x] == 0xff0000);
    assert(pixels[7] == 0xff && pixels[63] == 0xffff00);
    assert(other[0] == 0xff00 && other[63] == 0xff00);
    assert(depths[0] == 0x8000 && depths[63] == 0x8000);
    // A CPU lock in between batches must upload the new bytes.
    gpu.Sync(next, true);
    other[0] = 0xffffff;
    ++next.generation;
    assert(gpu.Begin(next, &depth));
    const int rect[] = {7, 7, 8, 8};
    gpu.Clear(1, 0xffff0000, 1, 0, rect, 1, state);
    gpu.End();
    gpu.Sync(next, false);
    assert(other[0] == 0xffffff && other[63] == 0xff0000);
    gpu.Sync(depth, true);
    depths[0] = 0x1234;
    assert(gpu.Begin(next, &depth));
    gpu.Clear(2, 0, .25f, 0, rect, 1, state);
    gpu.End();
    gpu.Sync(depth, false);
    assert(depths[0] == 0x1234 && depths[63] == 0x4000);
    gpu.Sync(next, false);
    assert(other[0] == 0xffffff && other[63] == 0xff0000);
    gpu.Release(color.bits, pixels.size() * sizeof(unsigned));
    gpu.Release(next.bits, other.size() * sizeof(unsigned));
    gpu.Release(depth.bits, depths.size() * sizeof(unsigned short));
}
// A depth buffer larger than the target: Direct3D asks only that it covers
// the target. Giants renders into a 256x256 texture with the depth buffer of
// the screen attached. The target uses the upper left part of the buffer and
// leaves the rest alone.
static void TestLargerDepth(Gpu::Backend &gpu)
{
    std::vector<unsigned> pixels(64, 0);
    std::vector<unsigned short> depths(16 * 16, 0xffff);
    Gpu::Surface color;
    color.bits = reinterpret_cast<unsigned char *>(pixels.data());
    color.width = color.height = 8;
    color.pitch = 32;
    color.bit_count = 32;
    color.r_mask = 0xff0000;
    color.g_mask = 0xff00;
    color.b_mask = 0xff;
    Gpu::Surface depth = color;
    depth.bits = reinterpret_cast<unsigned char *>(depths.data());
    depth.width = depth.height = 16;
    depth.pitch = 32;
    depth.bit_count = depth.z_bits = 16;
    depth.depth = true;
    Gpu::State state;
    state.viewport_width = state.viewport_height = 8;
    assert(gpu.Begin(color, &depth));
    gpu.Clear(3, 0xff0000ff, .5f, 0, nullptr, 0, state);
    gpu.End();
    gpu.Sync(color, false);
    gpu.Sync(depth, false);
    assert(pixels[0] == 0xff && pixels[63] == 0xff);
    for (unsigned y = 0; y < 16; ++y)
        for (unsigned x = 0; x < 16; ++x)
            assert(depths[y * 16 + x] == (x < 8 && y < 8 ? 0x8000 : 0xffff));
    // One that does not cover the target is still refused.
    depth.width = depth.height = 4;
    assert(!gpu.Begin(color, &depth));
    gpu.Release(color.bits, pixels.size() * sizeof(unsigned));
    gpu.Release(depth.bits, depths.size() * sizeof(unsigned short));
}
static void TestResidentReads(Gpu::Backend &gpu)
{
    std::vector<unsigned> memory[18];
    Gpu::Surface surfaces[18];
    Gpu::State state; state.viewport_width = state.viewport_height = 64;
    for (unsigned i = 0; i < 18; ++i)
    {
        memory[i].resize(64 * 64, 0xa5a5a5a5);
        auto &s = surfaces[i]; s.bits = reinterpret_cast<unsigned char *>(memory[i].data());
        s.width = s.height = 64; s.pitch = 256; s.bit_count = 32;
        s.r_mask = 0xff0000; s.g_mask = 0xff00; s.b_mask = 0xff; s.handle = 100 + i;
        assert(gpu.Begin(s, nullptr));
        gpu.Clear(1, 0xff000000 | (0x11u + i), 1, 0, nullptr, 0, state);
        gpu.End();
    }
    // No renderer keeps eighteen targets: the first went to memory, and the last two stay lazy.
    // This looks at bytes nobody asked for, so whatever the renderer does by itself has to be over.
    const unsigned *full;
    const unsigned short *written;
    gpu.FullColor(nullptr, 0, 0, 0, full, written);
    assert(memory[0][0] == 0x11 && memory[16][0] == 0xa5a5a5a5 && memory[17][0] == 0xa5a5a5a5);
    for (unsigned i = 0; i < 18; ++i)
    {
        gpu.CpuAccess(surfaces[i].bits, i == 2);
        assert(memory[i][0] == 0x11 + i);
    }
    struct Vertex { float x,y,z,w; unsigned color; float u,v; };
    const Vertex triangle[] = {{0,0,0,1,0xffffffff,0,0}, {64,0,0,1,0xffffffff,1,0}, {0,64,0,1,0xffffffff,0,1}};
    Gpu::Draw draw; draw.primitive = Gpu::TriangleList; draw.fvf = 0x144;
    draw.stride = sizeof(Vertex); draw.vertices = reinterpret_cast<const unsigned char *>(triangle);
    draw.vertex_count = 3; draw.primitive_count = 1;
    state.stage[0][1] = 2; state.stage[0][2] = 2;
    for (auto color : {0xff00ff00u, 0xff0000ffu})
    {
        assert(gpu.Begin(surfaces[1], nullptr));
        gpu.Clear(1, color, 1, 0, nullptr, 0, state); gpu.End();
        assert(gpu.Begin(surfaces[2], nullptr));
        gpu.SetTexture(0, &surfaces[1]); gpu.Draw(draw, state); gpu.End();
        gpu.Sync(surfaces[2], false);
        assert(memory[2][8 * 64 + 8] == (color & 0xffffff));
    }
    for (auto &s : surfaces) gpu.Release(s.bits, 64 * 64 * 4);
}
static void TestPrimitiveRanges(Gpu::Backend &gpu)
{
    std::vector<unsigned> pixels(64 * 64);
    Gpu::Surface surface;
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = 64;
    surface.pitch = 256;
    surface.bit_count = 32;
    surface.r_mask = 0xff0000; surface.g_mask = 0xff00; surface.b_mask = 0xff;
    Gpu::State state;
    state.viewport_width = state.viewport_height = 64;
    state.render[22] = 1; // No culling.
    state.stage[0][1] = 2; state.stage[0][2] = 3; // Select texture factor.
    state.stage[1][1] = 1;
    struct Vertex { float x, y, z, rhw; unsigned color; };
    const Vertex left[] = {{4,4,0,1,0xffffffff}, {28,4,0,1,0xffffffff}, {4,28,0,1,0xffffffff}};
    const Vertex right[] = {{36,36,0,1,0xffffffff}, {60,36,0,1,0xffffffff}, {36,60,0,1,0xffffffff}};
    for (auto primitive : {Gpu::PointList, Gpu::LineList, Gpu::LineStrip,
                           Gpu::TriangleList, Gpu::TriangleStrip, Gpu::TriangleFan})
    {
        const unsigned n = primitive == Gpu::PointList ? 1 : primitive <= Gpu::LineStrip ? 2 : 3;
        std::vector<Vertex> vertices;
        vertices.insert(vertices.end(), right, right + n);
        vertices.insert(vertices.end(), left, left + n);
        vertices.insert(vertices.end(), right, right + n);
        Gpu::Draw draw;
        draw.primitive = primitive; draw.primitive_count = 1;
        draw.fvf = 0x44; draw.stride = sizeof(Vertex);
        draw.vertices = reinterpret_cast<const unsigned char *>(vertices.data());
        draw.vertex_count = vertices.size();
        assert(gpu.Begin(surface, nullptr));
        gpu.Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
        draw.first_vertex = n * 2;
        state.render[60] = 0xff00ff00;
        gpu.Draw(draw, state);
        draw.first_vertex = n;
        state.render[60] = 0xffff0000;
        gpu.Draw(draw, state);
        gpu.End(); gpu.Sync(surface, false);
        unsigned red = 0, green = 0;
        for (unsigned y = 0; y < 64; ++y) for (unsigned x = 0; x < 64; ++x)
        {
            const auto color = pixels[y * 64 + x];
            if (color == 0xff0000) { assert(x < 32 && y < 32); ++red; }
            else if (color == 0xff00) { assert(x >= 32 && y >= 32); ++green; }
            else assert(color == 0xff);
        }
        assert(red && green);
        const auto expected = pixels;
        assert(gpu.Begin(surface, nullptr));
        draw.primitive_count = 0;
        gpu.Draw(draw, state);
        draw.primitive_count = 1;
        draw.first_vertex = draw.vertex_count;
        gpu.Draw(draw, state);
        draw.first_vertex = ~0u;
        gpu.Draw(draw, state);
        gpu.End(); gpu.Sync(surface, false);
        assert(pixels == expected);
        // Oversized primitive counts clamp to the buffer without wrapping.
        assert(gpu.Begin(surface, nullptr));
        draw.first_vertex = n * 2; draw.primitive_count = ~0u;
        state.render[60] = 0xff00ff00;
        gpu.Draw(draw, state);
        gpu.End(); gpu.Sync(surface, false);
        assert(pixels == expected);
    }
    gpu.Release(surface.bits, pixels.size() * sizeof(unsigned));
    puts("OPENGL PRIMITIVE RANGES PASS: six topologies, shared buffer, offsets, empty draws, bounds");
}
static void TestPackedClip(Gpu::Backend &gpu)
{
    struct Vertex { float position[4]; unsigned color, secondary; float uv[2][4]; };
    static_assert(sizeof(Vertex) == 56);
    const Vertex vertices[] = {
        {{-.8f,-.8f,.2f,1},0xff804020,0x80000000,{{0,0,0,1},{1,0,0,1}}},
        {{ .8f,-.8f,.2f,1},0xff208040,0x80000000,{{1,0,0,1},{0,0,0,1}}},
        {{  0, .4f,.1f,.5f},0xff402080,0x80000000,{{0,1,0,1},{1,1,0,1}}}
    };
    unsigned texels[] = {0xffff8040,0xff40ff80,0xff8040ff,0xffffffff};
    std::vector<unsigned> pixels(64*64);
    Gpu::Surface surface, texture;
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = 64; surface.pitch = 256; surface.bit_count = 32;
    surface.r_mask = 0xff0000; surface.g_mask = 0xff00; surface.b_mask = 0xff;
    texture = surface; texture.bits = reinterpret_cast<unsigned char *>(texels);
    texture.width = texture.height = 2; texture.pitch = 8; texture.a_mask = 0xff000000;
    Gpu::State state; state.viewport_width = state.viewport_height = 64;
    state.render[22] = 1; state.render[9] = 2;
    for (unsigned unit=0;unit<2;++unit) {
        auto *stage = state.stage[unit];
        stage[1]=stage[4]=4; stage[2]=stage[5]=2; stage[3]=stage[6]=unit?1:0;
        stage[11]=unit; stage[13]=stage[14]=1; stage[16]=stage[17]=1;
        stage[24]=0x104;
        for (unsigned i=0;i<16;++i) state.texture[unit][i]=i%5==0?1:0;
    }
    state.stage[2][1]=1;
    // Padded input forces the general conversion path for the same vertices.
    unsigned char padded[3][60] = {};
    for (unsigned i=0;i<3;++i) memcpy(padded[i],vertices+i,sizeof(Vertex));
    unsigned short indices[] = {0,1,2};
    for (bool indexed : {false,true}) for (unsigned units : {1u,2u}) {
        state.stage[1][1]=units==1?1:4;
        std::vector<unsigned> reference;
        for (bool direct : {false,true}) {
            assert(gpu.Begin(surface,nullptr)); gpu.Clear(1,0xff123456,1,0,nullptr,0,state);
            gpu.SetTexture(0,&texture); gpu.SetTexture(1,&texture);
            Gpu::Draw d; d.primitive=Gpu::TriangleList; d.primitive_count=1;
            d.fvf=0x4002|0x40|0x80|0x200|(2u<<16)|(2u<<18);
            d.stride=direct?56:60; d.vertices=direct?reinterpret_cast<const unsigned char *>(vertices):padded[0];
            d.vertex_count=3; d.indices=indexed?indices:nullptr; d.index_count=indexed?3:0;
            gpu.Draw(d,state); gpu.End(); gpu.Sync(surface,false);
            if (!direct) reference=pixels;
            else for (unsigned i=0;i<pixels.size();++i) for (unsigned shift : {0u,8u,16u}) {
                int difference=int((pixels[i]>>shift)&255)-int((reference[i]>>shift)&255);
                assert(difference>=-1&&difference<=1);
            }
        }
    }
    gpu.Release(surface.bits,pixels.size()*4); gpu.Release(texture.bits,sizeof(texels));
    puts("OPENGL PACKED CLIP PASS: general-path comparison, colours, perspective UVs, two textures, indices");
}
static void TestClippedSky(Gpu::Backend &gpu)
{
    // A perspective sky plane extends just past all four viewport edges.
    // Every pixel must be covered, including both halves of the diagonal.
    struct Vertex { float x,y,z,w; unsigned color; };
    const Vertex vertices[] = {{-2.02f,-2.02f,1,2,0xff000040},
        {2.02f,-2.02f,1,2,0xffff0040}, {1.01f,1.01f,.5f,1,0xffffff40},
        {-1.01f,1.01f,.5f,1,0xff00ff40}};
    const unsigned short indices[] = {0,1,2,0,2,3};
    std::vector<unsigned> pixels(64*64);
    Gpu::Surface surface;
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = 64; surface.pitch = 256; surface.bit_count = 32;
    surface.r_mask = 0xff0000; surface.g_mask = 0xff00; surface.b_mask = 0xff;
    Gpu::State state; state.viewport_width = state.viewport_height = 64;
    state.render[22] = 1; state.render[9] = 2;
    state.stage[0][1] = 2; state.stage[0][2] = 0; state.stage[1][1] = 1;
    for (bool indexed : {false, true}) {
        assert(gpu.Begin(surface, nullptr)); gpu.Clear(1,0,1,0,nullptr,0,state);
        Vertex expanded[6];
        for (unsigned i=0; i<6; ++i) expanded[i] = vertices[indices[i]];
        Gpu::Draw d; d.primitive = Gpu::TriangleList;
        d.primitive_count = 2; d.fvf = 0x4042; d.stride = sizeof(Vertex);
        d.vertices = reinterpret_cast<const unsigned char *>(indexed ? vertices : expanded);
        d.vertex_count = indexed ? 4 : 6;
        d.indices = indexed ? indices : nullptr; d.index_count = indexed ? 6 : 0;
        gpu.Draw(d,state); gpu.End(); gpu.Sync(surface,false);
        for (unsigned y=0; y<64; ++y) for (unsigned x=0; x<64; ++x) {
            const unsigned p = pixels[y*64+x];
            // Clip-space Y points up. Colours must remain affine in screen
            // space even though W changes by a factor of two across the quad.
            const int red = int(((x+.5f)/32-1+1.01f)/2.02f*255+.5f);
            const int green = int((1-(y+.5f)/32+1.01f)/2.02f*255+.5f);
            assert(std::abs(int((p>>16)&255)-red) <= 1);
            assert(std::abs(int((p>>8)&255)-green) <= 1);
            assert((p&255) == 64);
        }
    }
    gpu.Release(surface.bits,pixels.size()*4);
    puts("OPENGL CLIPPED SKY PASS: indexed and expanded lists cover all viewport edges");
}
// Random states of the fixed function, each drawn twice: as they are, which the
// OpenGL renderer leaves to the card (host_opengl_transform.h), and with a
// far index added, which makes the processor convert the vertices.
static void TestTransformAlike(Gpu::Backend &gpu)
{
    struct Vertex { float x, y, z, weight, nx, ny, nz; unsigned diffuse, specular; float u, v; };
    unsigned seed = 7;
    auto random = [&] { seed = seed * 1103515245 + 12345; return float(seed >> 16 & 0x7fff) / 0x7fff; };
    auto bits = [](float f) { unsigned r; memcpy(&r, &f, 4); return r; };
    const int Side = 32;
    std::vector<unsigned> pixels(Side * Side), first, picture(16 * 16);
    for (unsigned i = 0; i < 256; ++i) picture[i] = 0xff000000 | (i % 16 * 17) << 16 | (i / 16 * 17) << 8 | 128;
    Gpu::Surface surface, image;
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = Side; surface.pitch = Side * 4; surface.bit_count = 32;
    surface.r_mask = 0xff0000; surface.g_mask = 0xff00; surface.b_mask = 0xff;
    image = surface;
    image.bits = reinterpret_cast<unsigned char *>(picture.data());
    image.width = image.height = 16; image.pitch = 64;
    std::vector<Vertex> v(9000);
    unsigned lit = 0, wrong = 0;
    for (unsigned round = 0; round < 300; ++round)
    {
        Gpu::State state;
        state.render[22] = 1; state.render[9] = 2; state.render[8] = 3;
        for (unsigned i = 0; i < 4; ++i)
        {
            state.view[i * 5] = state.projection[i * 5] = 1;
            for (auto &world : state.world) for (unsigned j = 0; j < 3; ++j) world[i * 4 + j] = (i == j ? 1.f : 0.f) + (j < 2 ? (random() - .5f) * .3f : 0);   // stays parallel to the screen
            for (auto &world : state.world) world[i * 5] += i == 3 ? 1 : 0;
        }
        state.view[14] = 3;                                       // looks from three away
        state.projection[10] = 1.1f; state.projection[11] = 1; state.projection[14] = -1.1f; state.projection[15] = 0;
        for (Vertex &one : v) if (&one < &v[4])
        {
            const unsigned i = unsigned(&one - v.data());
            one = {i & 1 ? 7.f : -7.f, i & 2 ? 7.f : -7.f, 0, random(), random() - .5f, random() - .5f, -random(), seed * 77 | 0xff000000, seed * 7, random(), random()};
        }
        state.render[137] = round % 4 != 0; state.render[141] = random() < .5f; state.render[143] = random() < .7f;
        state.render[142] = random() < .5f; state.render[29] = random() < .5f; state.render[139] = 0xff202020;
        for (unsigned i = 145; i < 149; ++i) state.render[i] = unsigned(random() * 2.9f);
        state.render[151] = random() < .3f;
        if (random() < .4f)
        {
            state.render[28] = 1; state.render[34] = 0x8040c0; state.render[140] = 1 + unsigned(random() * 2.9f); state.render[48] = random() < .5f;
            state.render[36] = bits(1); state.render[37] = bits(6); state.render[38] = bits(.2f);
        }
        for (float *color : {state.material.diffuse, state.material.specular, state.material.ambient, state.material.emissive})
            for (unsigned i = 0; i < 4; ++i) color[i] = random() * (color == state.material.emissive ? .2f : 1);
        state.material.power = random() * 20;
        for (unsigned i = 0; i < 1 + round % 4; ++i)
        {
            auto &l = state.lights[i * 3];
            l.enabled = true; l.type = 1 + unsigned(random() * 2.9f); l.range = random() < .2f ? 3 : 50; l.falloff = 1; l.phi = 2.5f; l.theta = 1;
            l.attenuation[0] = .5f; l.attenuation[1] = random() * .3f;
            for (unsigned j = 0; j < 3; ++j)
            {
                l.diffuse[j] = random(); l.specular[j] = random(); l.ambient[j] = random() * .2f;
                l.position[j] = random() * 4 - 2 - (j == 2 ? 2 : 0); l.direction[j] = j == 2 ? 1 : random() - .5f;
            }
        }
        state.stage[0][1] = 4; state.stage[0][2] = 2; state.stage[0][3] = 0; state.stage[0][4] = 3; state.stage[0][6] = 0;
        state.stage[0][11] = unsigned(random() * 3.9f) << 16; state.stage[0][12] = 3;
        state.stage[0][16] = state.stage[0][17] = 2;
        if (random() < .5f)
        {
            state.stage[0][24] = 2;
            for (unsigned i = 0; i < 16; ++i) state.texture[0][i] = random() * .4f;
        }
        state.stage[1][1] = 1;
        const unsigned short indices[] = {0, 1, 2, 2, 1, 3, 0, 0, 8999};
        const int left = int(random() * 4);
        state.viewport_x = left; state.viewport_width = Side - left;
        for (unsigned way = 0; way < 2; ++way)
        {
            Gpu::Draw d;
            d.primitive = Gpu::TriangleList; d.fvf = 0x6 | 0x10 | 0x40 | 0x80 | 0x100; d.stride = sizeof(Vertex);
            d.vertices = reinterpret_cast<const unsigned char *>(v.data()); d.vertex_count = unsigned(v.size());
            d.indices = indices; d.index_count = way ? 9 : 6; d.primitive_count = d.index_count / 3;
            assert(gpu.Begin(surface, nullptr));
            gpu.Clear(1, 0, 1, 0, nullptr, 0, state);
            gpu.SetTexture(0, &image);
            gpu.Draw(d, state);
            gpu.End();
            gpu.Sync(surface, false);
            if (!way) { first = pixels; continue; }
            // At the corners, where it does not matter how a colour runs between them.
            for (unsigned corner : {1u * Side + left + 1, 2u * Side - 2, (Side - 2u) * Side + left + 1, (Side - 1u) * Side - 2})
                for (unsigned shift = 0; shift < 24; shift += 8)
                {
                    const int a = int(first[corner] >> shift & 255), b = int(pixels[corner] >> shift & 255);
                    if (std::abs(a - b) > 6) wrong += 1, fprintf(stderr, "round %u corner %u shift %u: %d and %d; lit %u gen %u matrix %u blend %u fog %u\n", round, corner, shift, a, b,
                        state.render[137], state.stage[0][11] >> 16, state.stage[0][24], state.render[151], state.render[28] * state.render[140]);
                    lit += a > 8;
                }
        }
    }
    assert(!wrong && lit > 1000);   // not all of it black
    gpu.Release(surface.bits, pixels.size() * 4);
    gpu.Release(image.bits, picture.size() * 4);
    puts("OPENGL TRANSFORM PASS: 300 states come out alike from the card and the processor");
}
// The same for vertices that are on the screen already.
static void TestReadyAlike(Gpu::Backend &gpu)
{
    struct Vertex { float x, y, z, rhw; unsigned diffuse, specular; float u, v; };
    unsigned seed = 11;
    auto random = [&] { seed = seed * 1103515245 + 12345; return float(seed >> 16 & 0x7fff) / 0x7fff; };
    const int Side = 32;
    std::vector<unsigned> pixels(Side * Side), first, picture(16 * 16);
    for (unsigned i = 0; i < 256; ++i) picture[i] = 0xff000000 | (i % 16 * 17) << 16 | (i / 16 * 17) << 8 | 128;
    Gpu::Surface surface, image;
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = Side; surface.pitch = Side * 4; surface.bit_count = 32;
    surface.r_mask = 0xff0000; surface.g_mask = 0xff00; surface.b_mask = 0xff;
    image = surface;
    image.bits = reinterpret_cast<unsigned char *>(picture.data());
    image.width = image.height = 16; image.pitch = 64;
    std::vector<Vertex> v(9000);
    unsigned lit = 0, wrong = 0;
    for (unsigned round = 0; round < 200; ++round)
    {
        Gpu::State state;
        state.render[22] = 1; state.render[9] = 2; state.render[8] = 3; state.render[137] = round & 1;
        state.render[28] = round % 3 == 0; state.render[34] = 0x8040c0; state.render[29] = round % 5 == 0;
        state.stage[0][1] = 4; state.stage[0][2] = 2; state.stage[0][3] = 0; state.stage[0][4] = 3; state.stage[0][6] = 0;
        state.stage[0][11] = (round % 4) << 16; state.stage[0][12] = 3; state.stage[0][16] = state.stage[0][17] = 1;
        if (round % 7 == 0)
        {
            state.stage[0][24] = 2;
            for (unsigned i = 0; i < 16; ++i) state.texture[0][i] = random() * .4f;
        }
        state.stage[1][1] = 1;
        state.viewport_x = int(random() * 6); state.viewport_y = int(random() * 6);
        state.viewport_width = Side - state.viewport_x; state.viewport_height = Side - state.viewport_y;
        for (unsigned i = 0; i < 4; ++i)
            v[i] = {(i & 1 ? 26 : 2) + random() * 4, (i & 2 ? 26 : 2) + random() * 4, random(), .1f + random() * 3, seed * 77 | 0xff000000, seed * 7, random(), random()};
        std::vector<unsigned short> indices;
        for (unsigned i = 0; i < 11; ++i) for (unsigned short one : {0, 1, 2, 2, 1, 3}) indices.push_back(one);
        for (unsigned way = 0; way < 2; ++way)
        {
            if (way) for (unsigned short one : {0, 0, 8999}) indices.push_back(one);
            Gpu::Draw d;
            d.primitive = Gpu::TriangleList; d.fvf = 0x4 | 0x40 | 0x80 | 0x100; d.stride = sizeof(Vertex);
            d.vertices = reinterpret_cast<const unsigned char *>(v.data()); d.vertex_count = unsigned(v.size());
            d.indices = indices.data(); d.index_count = unsigned(indices.size()); d.primitive_count = d.index_count / 3;
            assert(gpu.Begin(surface, nullptr));
            gpu.Clear(1, 0, 1, 0, nullptr, 0, state);
            gpu.SetTexture(0, &image);
            gpu.Draw(d, state);
            gpu.End();
            gpu.Sync(surface, false);
            if (!way) { first = pixels; continue; }
            for (unsigned i = 0; i < pixels.size(); ++i)
            {
                bool other = false;
                for (unsigned shift = 0; shift < 24; shift += 8)
                    other |= std::abs(int(first[i] >> shift & 255) - int(pixels[i] >> shift & 255)) > 6;
                wrong += other; lit += (first[i] & 0xffffff) != 0;
            }
        }
    }
    // A texel's border may fall on the other side in a few places.
    fprintf(stderr, "ready vertices: %u of %u lit pixels differ\n", wrong, lit);
    assert(lit > 50000 && wrong * 500 < lit);
    gpu.Release(surface.bits, pixels.size() * 4);
    gpu.Release(image.bits, picture.size() * 4);
    puts("OPENGL READY VERTICES PASS: 200 states come out alike from the card and the processor");
}
// Points: sizes of the state and of the vertex, distance, limits, and the
// picture of a point sprite the right way up, by every way vertices go.
static void TestPoints(Gpu::Backend &gpu)
{
    if (gpu.Limit(Gpu::Backend::Capability::PointSize, 1) < 32) { puts("OPENGL POINTS SKIP: no larger points"); return; }
    struct Vertex { float x, y, z, rhw, size; unsigned diffuse; };
    struct World { float x, y, z, size; unsigned diffuse; };
    auto bits = [](float f) { unsigned r; memcpy(&r, &f, 4); return r; };
    const int Side = 64;
    std::vector<unsigned> pixels(Side * Side);
    unsigned picture[4] = {0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff};   // red and green above blue and white
    Gpu::Surface surface, image;
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = Side; surface.pitch = Side * 4; surface.bit_count = 32;
    surface.r_mask = 0xff0000; surface.g_mask = 0xff00; surface.b_mask = 0xff;
    image = surface;
    image.bits = reinterpret_cast<unsigned char *>(picture);
    image.width = image.height = 2; image.pitch = 8;
    // vs_1_1: mov oPos, v0 / mov oPts.x, v1.x / mov oD0, v5, without the size in `plain`.
    static const unsigned sized[] = {0xfffe0101, 1, 0xc00f0000, 0x90e40000, 1, 0xc0010002, 0x90000001, 1, 0xd00f0000, 0x90e40005, 0xffff},
                          plain[] = {0xfffe0101, 1, 0xc00f0000, 0x90e40000, 1, 0xd00f0000, 0x90e40005, 0xffff};
    struct Case { float state, vertex, low, high, scale[3], expected; bool scaled; };
    // Two away: 64 * size / sqrt(a + 2b + 4c).
    static const Case cases[] = {{16, 0, 0, 0, {}, 16, false}, {4, 24, 0, 0, {}, 24, false}, {8, 0, 12, 0, {}, 12, false}, {30, 0, 0, 20, {}, 20, false},
                                 {1, 0, 0, 0, {0, 0, 4}, 16, true}, {1, 2, 0, 0, {0, 32, 0}, 16, true}, {0, 0, 0, 0, {}, 1, false}};
    for (unsigned way = 0; way < 6; ++way)   // card, processor, transformed on both, shader with and without a size
        for (const Case &c : cases) for (bool sprite : {false, true})
        {
            const bool ready = way == 2 || way == 3, shader = way > 3;
            if ((c.scaled && way > 1) || (way == 5 && c.vertex) || (way == 4 && !c.vertex)) continue;
            Gpu::State state;
            state.render[22] = 1; state.render[9] = way == 1 ? 1 : 2; state.render[8] = 3; state.render[156] = sprite; state.render[157] = c.scaled;
            state.render[154] = c.state ? bits(c.state) : 0; state.render[155] = bits(c.low); state.render[166] = c.high ? bits(c.high) : 0;
            for (unsigned i = 0; i < 3; ++i) state.render[158 + i] = bits(c.scale[i]);
            for (unsigned i = 0; i < 4; ++i) state.view[i * 5] = state.projection[i * 5] = state.world[0][i * 5] = 1;
            state.projection[10] = .25f;
            state.viewport_width = state.viewport_height = Side;
            state.stage[0][1] = state.stage[0][4] = 2; state.stage[0][2] = state.stage[0][5] = 2;
            state.stage[0][12] = 3; state.stage[0][16] = state.stage[0][17] = 1; state.stage[1][1] = 1;
            std::vector<Vertex> on(70, Vertex{32, 32, .5f, 1, c.vertex, 0xff808080});
            std::vector<World> in(70, World{0, 0, 2, c.vertex, 0xff808080});
            struct Registers { float at[4], size[4], none[3][4], color[4]; } registers = {{0, 0, .5f, 1}, {c.vertex, 0, 0, 1}, {}, {.5f, .5f, .5f, 1}};
            Gpu::Draw d;
            d.primitive = Gpu::PointList; d.primitive_count = d.vertex_count = way == 2 ? 70 : 1;
            d.fvf = (ready ? 0x4 : 0x2) | 0x40 | (c.vertex ? 0x20 : 0);
            // Without a size the colour follows the position at once.
            struct { float at[4]; unsigned diffuse; } bare[70];
            struct { float at[3]; unsigned diffuse; } near[70];
            for (auto &b : bare) b = {{32, 32, .5f, 1}, 0xff808080};
            for (auto &n : near) n = {{0, 0, 2}, 0xff808080};
            if (ready) d.vertices = c.vertex ? reinterpret_cast<unsigned char *>(on.data()) : reinterpret_cast<unsigned char *>(bare), d.stride = c.vertex ? sizeof(Vertex) : 20;
            else d.vertices = c.vertex ? reinterpret_cast<unsigned char *>(in.data()) : reinterpret_cast<unsigned char *>(near), d.stride = c.vertex ? sizeof(World) : 16;
            if (shader)
            {
                state.vertex_shader = way == 4 ? Gpu::Shader{sized, 11, 9001} : Gpu::Shader{plain, 8, 9002};
                d.vertices = reinterpret_cast<unsigned char *>(&registers); d.stride = sizeof registers; d.shader_inputs = true;
            }
            assert(gpu.Begin(surface, nullptr));
            gpu.Clear(1, 0, 1, 0, nullptr, 0, state);
            gpu.SetTexture(0, &image);
            gpu.Draw(d, state);
            gpu.End();
            gpu.Sync(surface, false);
            unsigned wide = 0, high = 0, lit = 0;
            for (int i = 0; i < Side; ++i) wide += (pixels[31 * Side + i] & 0xffffff) != 0, high += (pixels[i * Side + 31] & 0xffffff) != 0;
            for (unsigned p : pixels) lit += (p & 0xffffff) != 0;
            const unsigned e = unsigned(c.expected);
            const int q = std::max(1, int(e) / 4);
            bool good = e == 1 ? lit == 1 : std::abs(int(wide) - int(e)) <= 1 && std::abs(int(high) - int(e)) <= 1 && std::abs(int(lit) - int(e * e)) <= 2 * int(e) + 1;
            if (sprite && e > 1)
                good = good && (pixels[(32 - q) * Side + 32 - q] & 0xffffff) == 0xff0000 && (pixels[(32 - q) * Side + 32 + q] & 0xffffff) == 0xff00 &&
                       (pixels[(32 + q) * Side + 32 - q] & 0xffffff) == 0xff && (pixels[(32 + q) * Side + 32 + q] & 0xffffff) == 0xffffff;
            if (!good) fprintf(stderr, "points: way %u size %u sprite %u: %u wide, %u high, %u in all; %06x %06x %06x\n", way, e, sprite, wide, high, lit,
                               pixels[(32 - q) * Side + 32 - q] & 0xffffff, pixels[(32 - q) * Side + 32 + q] & 0xffffff, pixels[(32 + q) * Side + 32 - q] & 0xffffff);
            assert(good);
        }
    gpu.Release(surface.bits, pixels.size() * 4);
    gpu.Release(image.bits, sizeof picture);
    puts("OPENGL POINTS PASS: sizes, distance, limits and sprites, by every way of the vertices");
}
// Lights with numbers past those of the state: on, off, changed, and more of
// them than there are shared places.
// Every function of the alpha test with every value and the references around
// it: 256 squares of a pixel, the alpha of each its number.
static void TestAlphaFunctions(Gpu::Backend &gpu)
{
    struct Vertex { float x, y, z, w; unsigned diffuse; };
    std::vector<unsigned> pixels(16 * 16);
    Gpu::Surface surface;
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = 16;
    surface.pitch = 64;
    surface.bit_count = 32;
    surface.r_mask = 0xff0000, surface.g_mask = 0xff00, surface.b_mask = 0xff;
    std::vector<Vertex> squares;
    for (unsigned a = 0; a < 256; ++a)
    {
        const float x = float(a % 16), y = float(a / 16);
        const unsigned c = a << 24 | 0xffffff;
        const Vertex v[] = {{x, y, 0, 1, c}, {x + 1, y, 0, 1, c}, {x, y + 1, 0, 1, c}, {x + 1, y, 0, 1, c}, {x + 1, y + 1, 0, 1, c}, {x, y + 1, 0, 1, c}};
        squares.insert(squares.end(), v, v + 6);
    }
    Gpu::Draw draw;
    draw.primitive = Gpu::TriangleList;
    draw.primitive_count = 512;
    draw.fvf = 0x44;
    draw.stride = sizeof(Vertex);
    draw.vertices = reinterpret_cast<const unsigned char *>(squares.data());
    draw.vertex_count = unsigned(squares.size());
    Gpu::State state = {};
    state.viewport_width = state.viewport_height = 16;
    state.render[22] = 1;
    state.render[15] = 1;
    state.stage[0][1] = 1;
    for (unsigned function = 1; function <= 8; ++function)
        for (unsigned reference : {0u, 1u, 2u, 99u, 100u, 127u, 128u, 192u, 254u, 255u})
        {
            state.render[24] = reference, state.render[25] = function;
            assert(gpu.Begin(surface, nullptr));
            gpu.Clear(1, 0, 1, 0, nullptr, 0, state);
            gpu.Draw(draw, state);
            gpu.End();
            gpu.Sync(surface, false);
            for (unsigned a = 0; a < 256; ++a)
            {
                const bool passes[] = {false, false, a < reference, a == reference, a <= reference, a > reference, a != reference, a >= reference, true};
                if (((pixels[a] & 0xffffff) != 0) != passes[function])
                    printf("alpha function %u reference %u value %u: %08x\n", function, reference, a, pixels[a]), assert(false);
            }
        }
    gpu.Release(surface.bits, pixels.size() * 4);
    puts("OPENGL ALPHA FUNCTIONS PASS: every value of alpha with every function");
}
static void TestLightNumbers()
{
    auto state = std::make_unique<Gpu::State>();
    Direct3DState::LightTable table;
    unsigned char data[104] = {};
    auto set = [&](unsigned index) { const float red = float(index); data[0] = 3; memcpy(data + 4, &red, 4); table.Set(*state, index, data); };
    auto on = [&]() { std::vector<unsigned> r; for (const auto &l : state->lights) if (l.enabled) r.push_back(unsigned(l.diffuse[0])); std::sort(r.begin(), r.end()); return r; };
    for (unsigned i = 1; i < 300; ++i) set(i);
    for (unsigned i = 1; i < 300; ++i)
    {
        table.Enable(*state, i, true);
        assert(on() == std::vector<unsigned>{i});
        table.Enable(*state, i, false);
    }
    for (unsigned i : {189u, 5u, 94u}) table.Enable(*state, i, true);
    assert((on() == std::vector<unsigned>{5, 94, 189}));
    const float red = 7; memcpy(data + 4, &red, 4); table.Set(*state, 94, data);
    assert((on() == std::vector<unsigned>{5, 7, 189}));
    puts("OPENGL LIGHT NUMBERS PASS: every number of a light works");
}
// A vertex buffer that a renderer may keep on the card, changed without a word:
// all of it, then only its last vertex, then at every draw.
static void TestKeptBuffer(Gpu::Backend &gpu)
{
    struct Vertex { float x, y, z; unsigned diffuse; };
    unsigned pixels[8 * 8];
    Gpu::Surface surface;
    surface.bits = reinterpret_cast<unsigned char *>(pixels);
    surface.width = surface.height = 8; surface.pitch = 32; surface.bit_count = 32;
    surface.r_mask = 0xff0000; surface.g_mask = 0xff00; surface.b_mask = 0xff;
    Gpu::State state;
    state.render[22] = 1; state.render[9] = 2; state.render[8] = 3;
    state.stage[0][1] = state.stage[0][4] = 2;
    for (unsigned i = 0; i < 4; ++i) state.view[i * 5] = state.projection[i * 5] = state.world[0][i * 5] = 1;
    std::vector<Vertex> v(1500);   // more than one block
    Gpu::Draw d;
    d.primitive = Gpu::TriangleStrip; d.fvf = 0x42; d.stride = sizeof(Vertex);
    d.vertices = d.buffer = reinterpret_cast<const unsigned char *>(v.data());
    d.vertex_count = unsigned(v.size()); d.buffer_bytes = d.vertex_count * d.stride;
    d.first_vertex = 1496; d.primitive_count = 2;
    for (unsigned i = 0; i < 100; ++i)
    {
        const unsigned whole = i < 80 ? i / 20 : i, last = i < 80 ? i / 10 : i;
        for (unsigned j = 0; j < 4; ++j)
            v[1496 + j] = {j & 1 ? 1.f : -1.f, j & 2 ? 1.f : -1.f, .5f, (j == 3 ? last : whole) * 2 + 40};
        assert(gpu.Begin(surface, nullptr));
        gpu.Clear(1, 0, 1, 0, nullptr, 0, state);
        gpu.Draw(d, state);
        gpu.End();
        gpu.Sync(surface, false);
        // The first two vertices are the lower corners, the last the upper right one.
        assert(std::abs(int(pixels[7 * 8] & 255) - int(whole * 2 + 40)) <= 1);
        assert(std::abs(int(pixels[7] & 255) - int(last * 2 + 40)) <= 2);
    }
    gpu.Release(surface.bits, sizeof pixels);
    puts("OPENGL KEPT BUFFER PASS: a buffer changed without a word is drawn as it is");
}
// Small draws of one buffer, in between others with another state, texture or
// place: the picture is the same whether those that follow each other are drawn
// as one (the vertices stay) or each for itself.
static void TestJoinedDraws(Gpu::Backend &gpu)
{
    constexpr int Size = 128;
    struct Vertex { float x, y, z; unsigned diffuse; float u, v; };
    std::vector<unsigned> pixels(Size * Size), separate;
    unsigned texels[2][4] = {{0xffffffff, 0xff808080, 0xff808080, 0xffffffff}, {0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff}};
    Gpu::Surface surface, texture[2];
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = Size; surface.pitch = Size * 4; surface.bit_count = 32;
    surface.r_mask = 0xff0000; surface.g_mask = 0xff00; surface.b_mask = 0xff;
    for (unsigned i = 0; i < 2; ++i)
    {
        texture[i] = surface;
        texture[i].bits = reinterpret_cast<unsigned char *>(texels[i]);
        texture[i].width = texture[i].height = 2; texture[i].pitch = 8; texture[i].handle = 900 + i; texture[i].generation = 1;
    }
    std::mt19937 random(7);
    std::vector<Vertex> v(3000);
    const auto any = [&](unsigned n) { return unsigned(random() % n); };
    for (size_t i = 0; i < v.size(); i += 3)
    {
        const float x = any(200) / 100.f - 1, y = any(200) / 100.f - 1;
        for (unsigned j = 0; j < 3; ++j)
            v[i + j] = {x + any(60) / 100.f, y + any(60) / 100.f, any(100) / 100.f, unsigned(0x80000000u | (random() & 0xffffff)), any(3) * .5f, any(3) * .5f};
    }
    for (unsigned round = 0; round < 60; ++round)
        for (unsigned way = 0; way < 2; ++way)
        {
            random.seed(1000 + round);
            Gpu::State state;
            state.render[22] = 1; state.render[9] = 2; state.render[8] = 3;
            state.render[27] = 1; state.render[19] = 5; state.render[20] = 6;   // blended: the order counts
            state.stage[0][1] = 4; state.stage[0][2] = 2; state.stage[0][3] = 0; state.stage[0][4] = 2; state.stage[0][5] = 0;
            for (unsigned i = 0; i < 4; ++i) state.view[i * 5] = state.projection[i * 5] = state.world[0][i * 5] = 1;
            assert(gpu.Begin(surface, nullptr));
            gpu.Clear(1, 0xff202020, 1, 0, nullptr, 0, state);
            gpu.SetTexture(0, &texture[0]);
            unsigned next = any(500) * 3;
            for (unsigned n = 0; n < 40; ++n)
            {
                if (!any(6)) state.world[0][12] = any(40) / 100.f;
                gpu.SetTexture(0, any(5) ? &texture[0] : any(2) ? &texture[1] : nullptr);
                if (!any(12)) { const int rect[4] = {int(any(60)), int(any(60)), int(60 + any(60)), int(60 + any(60))}; gpu.Clear(1, unsigned(random()), 1, 0, rect, 1, state); }
                if (!any(4)) next = any(900) * 3;
                unsigned short index[30];
                Gpu::Draw d;
                d.fvf = 0x142; d.stride = sizeof(Vertex);
                const unsigned triangles = 1 + any(5), skip = any(3) * 3;
                d.vertices = reinterpret_cast<const unsigned char *>(v.data() + next - std::min(next, skip));
                d.base_vertex = std::min(next, skip);
                for (unsigned i = 0; i < triangles * 3; ++i) index[i] = static_cast<unsigned short>(i);
                for (unsigned i = 0; i < triangles; ++i) std::swap(index[i * 3], index[any(triangles) * 3]);
                d.primitive = any(9) ? Gpu::TriangleList : Gpu::TriangleStrip;
                d.vertex_count = 60; d.indices = index; d.index_count = triangles * 3;
                d.primitive_count = d.primitive == Gpu::TriangleList ? triangles : triangles * 3 - 2;
                if (way) d.buffer = reinterpret_cast<const unsigned char *>(v.data()), d.buffer_bytes = unsigned(v.size() * sizeof(Vertex));
                gpu.Draw(d, state);
                next = std::min(next + triangles * 3, 2900u);
            }
            gpu.End();
            gpu.Sync(surface, false);
            if (!way) separate = pixels;
            else assert(separate == pixels);
        }
    gpu.Release(surface.bits, pixels.size() * 4);
    for (auto &t : texture) gpu.Release(t.bits, 16);
    puts("OPENGL JOINED DRAWS PASS: 60 pictures of draws that follow each other");
}
// D3DRENDERSTATE_DITHERENABLE on a 16-bit target: a colour between two steps
// becomes a mix of both, also when the picture is read again after a draw
// without the state. After a clear it is rounded; 32 bits never dither.
// 3D Pipes: one clear, then a piece at a time, each read back before the next.
static void TestAddedPieces(Gpu::Backend &gpu)
{
    const int width = 1024, height = 768, pieces = 40;
    std::vector<unsigned> pixels(width * height);
    unsigned char no_depth_bytes = 0;
    Gpu::Surface surface, depth;
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = width; surface.height = height; surface.pitch = width * 4;
    surface.bit_count = 32; surface.r_mask = 0xff0000; surface.g_mask = 0xff00; surface.b_mask = 0xff;
    surface.owner = depth.owner = 77; surface.handle = 1;
    depth.bits = &no_depth_bytes; depth.width = width; depth.height = height; depth.pitch = width * 4;
    depth.bit_count = 32; depth.z_bits = 24; depth.stencil_bits = 8; depth.handle = 2; depth.gpu_only_depth = true;
    Gpu::State state;
    state.render[7] = state.render[14] = 1; state.render[23] = 4;
    state.render[8] = 3; state.render[9] = 2; state.render[22] = 1;
    state.stage[0][1] = state.stage[0][4] = 2;   // SELECTARG1 of the diffuse colour
    assert(gpu.Begin(surface, &depth));
    gpu.Clear(3, 0xff000000, 1, 0, nullptr, 0, state);
    gpu.End();
    gpu.Sync(surface, false);
    for (int i = 0; i < pieces; ++i)
    {
        struct Vertex { float x, y, z, w; unsigned diffuse, specular; float tex[8]; } v[3] = {};
        // Each overlaps the piece before; the red ones lie behind the green.
        const float at[3][2] = {{i * 20.f, 100}, {i * 20.f + 40, 100}, {i * 20.f, 180}};
        for (int j = 0; j < 3; ++j)
            v[j] = {at[j][0] / width * 2 - 1, 1 - at[j][1] / height * 2, i & 1 ? .6f : .4f, 1, i & 1 ? 0xffff0000 : 0xff00ff00, 0, {}};
        Gpu::Draw draw;
        draw.primitive = Gpu::TriangleList; draw.stride = sizeof(Vertex);
        draw.fvf = 0x4002 | 0x40 | 0x80 | 0x200 | (2u << 16) | (2u << 18);
        draw.vertices = reinterpret_cast<unsigned char *>(v); draw.vertex_count = 3; draw.primitive_count = 1;
        assert(gpu.Begin(surface, &depth));
        gpu.Draw(draw, state);
        gpu.End();
        gpu.Sync(surface, false);
        auto at_piece = [&](int k) { return pixels[size_t(102) * width + k * 20 + 5] & 0xffffff; };
        assert(at_piece(i) == 0x00ff00u);
        if (i & 1) assert((pixels[size_t(102) * width + i * 20 + 30] & 0xffffff) == 0xff0000);
        for (int k = 0; k < i; k += 2) assert(at_piece(k) == 0x00ff00);
    }
    gpu.Forget(77, 1);
    gpu.Forget(77, 2);
    puts("OPENGL ADDED PIECES PASS: one clear, forty pieces read back in between");
}
static void TestDither(Gpu::Backend &gpu)
{
    struct Vertex { float x, y, z, rhw; unsigned color; };
    const Vertex quad[] = {{0, 0, 0, 1, 0xff646464}, {64, 0, 0, 1, 0xff646464},
                           {0, 64, 0, 1, 0xff646464}, {64, 64, 0, 1, 0xff646464}};
    Gpu::Draw draw;
    draw.primitive = Gpu::TriangleStrip;
    draw.fvf = 0x44;
    draw.stride = sizeof(Vertex);
    draw.vertices = reinterpret_cast<const unsigned char *>(quad);
    draw.vertex_count = 4;
    draw.primitive_count = 2;
    for (const bool wide : {false, true})
    {
        std::vector<unsigned> bytes(64 * 64);
        Gpu::Surface s;
        s.bits = reinterpret_cast<unsigned char *>(bytes.data());
        s.width = s.height = 64;
        s.pitch = wide ? 256 : 128;
        s.bit_count = wide ? 32 : 16;
        s.r_mask = wide ? 0xff0000 : 0x7c00;
        s.g_mask = wide ? 0xff00 : 0x3e0;
        s.b_mask = wide ? 0xff : 0x1f;
        for (const bool on : {true, false})
        {
            Gpu::State state;
            state.viewport_width = state.viewport_height = 64;
            state.render[22] = 1;
            state.render[26] = on;
            assert(gpu.Begin(s, nullptr));
            gpu.Clear(1, 0xff000000, 1, 0, nullptr, 0, state);
            gpu.Draw(draw, state);
            gpu.End();
            gpu.Sync(s, false);
            if (on)
            {
                const auto before = bytes;
                Gpu::State plain = state;
                plain.render[26] = 0;
                plain.render[168] = 0;
                assert(gpu.Begin(s, nullptr));
                gpu.Draw(draw, plain);
                gpu.End();
                gpu.Sync(s, false);
                assert(bytes == before);
            }
            const unsigned *full = nullptr;
            const unsigned short *written = nullptr;
            const bool kept = gpu.FullColor(s.bits, 64, 64, s.pitch, full, written);
            assert(kept == (on && !wide));
            if (kept)
            {
                // The full colour is there, and it survives a CPU write to a
                // part of the picture and the drawing that follows.
                for (unsigned i = 0; i < 64 * 64; ++i)
                    assert((full[i] & 0xffffff) == 0x646464 && !memcmp(&written[i], s.bits + i * 2, 2));
                gpu.Sync(s, true);
                const unsigned short red = 0x7c00;
                memcpy(s.bits + 2 * 70, &red, 2);
                Gpu::Draw corner = draw;
                corner.primitive = Gpu::TriangleList;
                corner.vertex_count = 3;
                corner.primitive_count = 1;
                const Vertex small[] = {{40, 40, 0, 1, 0xff00ff00}, {60, 40, 0, 1, 0xff00ff00}, {40, 60, 0, 1, 0xff00ff00}};
                corner.vertices = reinterpret_cast<const unsigned char *>(small);
                assert(gpu.Begin(s, nullptr));
                gpu.Draw(corner, state);
                gpu.End();
                gpu.Sync(s, false);
                assert(gpu.FullColor(s.bits, 64, 64, s.pitch, full, written));
                assert((full[70] & 0xffffff) == 0x0000ff && (full[71] & 0xffffff) == 0x646464);
                assert((full[45 * 64 + 45] & 0xffffff) == 0x00ff00);
                assert(!gpu.FullColor(s.bits, 64, 32, s.pitch, full, written));
                // Back to the plain picture for the levels below.
                assert(gpu.Begin(s, nullptr));
                gpu.Draw(draw, state);
                gpu.End();
                gpu.Sync(s, false);
            }
            unsigned low = ~0u, high = 0, sum = 0;
            for (unsigned i = 0; i < 64 * 64; ++i)
            {
                unsigned v = 0;
                memcpy(&v, s.bits + i * (wide ? 4 : 2), wide ? 4 : 2);
                v &= wide ? 0xff : 0x1f;
                low = std::min(low, v); high = std::max(high, v); sum += v;
            }
            if (wide) assert(low == 100 && high == 100);
            else if (!on) assert(low == 12 && high == 12);
            else
            {
                assert(low == 12 && high == 13);
                const double mean = sum / 4096.0 * 255 / 31;
                assert(mean > 98 && mean < 102);
            }
        }
        gpu.Release(s.bits, bytes.size() * 4);
    }
}
int main()
{
    Test16(5);
    Test16(6);
    TestSignedBytesDecode();
    auto *gpu = HostGpu::Install();
    if (!gpu)
    {
        fprintf(stderr, "No such renderer is available for this test.\n");
        return 77;
    }
    TestSignedBytesShader(*gpu);
    TestClippedSky(*gpu);
    TestTransformAlike(*gpu);
    TestReadyAlike(*gpu);
    TestPoints(*gpu);
    TestKeptBuffer(*gpu);
    TestJoinedDraws(*gpu);
    TestAlphaFunctions(*gpu);
    TestLightNumbers();
    TestBatches(*gpu);
    TestLargerDepth(*gpu);
    TestPackedClip(*gpu);
    TestAddedPieces(*gpu);
    TestResidentReads(*gpu);
    TestPrimitiveRanges(*gpu);
    if (!getenv("NEO98_D3D_DITHER")) TestDither(*gpu);
    std::vector<unsigned> pixels(64 * 64, 0x00ffffff);
    Gpu::Surface surface;
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = 64;
    surface.pitch = 64 * 4;
    surface.bit_count = 32;
    surface.r_mask = 0xff0000;
    surface.g_mask = 0xff00;
    surface.b_mask = 0xff;
    Gpu::State state;
    state.viewport_width = state.viewport_height = 64;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    struct Vertex
    {
        float x, y, z, rhw;
        unsigned color;
    };
    const Vertex triangle[] = {
        {4, 4, 0, 1, 0xffff0000}, {60, 4, 0, 1, 0xffff0000}, {4, 60, 0, 1, 0xffff0000}};
    Gpu::Draw draw;
    draw.primitive = Gpu::TriangleList;
    draw.fvf = 0x44;
    draw.stride = sizeof(Vertex);
    draw.vertices = reinterpret_cast<const unsigned char *>(triangle);
    draw.vertex_count = 3;
    draw.primitive_count = 1;
    gpu->Draw(draw, state);
    gpu->End();
    gpu->Sync(surface, false);
    assert(pixels[16 * 64 + 16] == 0x00ff0000);
    assert(pixels[62 * 64 + 62] == 0x000000ff);
    // A second batch starts with CPU writes and preserves pixels outside a clear.
    gpu->Sync(surface, true);
    pixels[0] = 0x0000ff00;
    assert(gpu->Begin(surface, nullptr));
    const int rect[] = {20, 20, 24, 24};
    gpu->Clear(1, 0xffffffff, 1, 0, rect, 1, state);
    gpu->End();
    gpu->Sync(surface, false);
    assert(pixels[0] == 0x0000ff00 && pixels[21 * 64 + 21] == 0x00ffffff);
    assert(pixels[16 * 64 + 16] == 0x00ff0000);
    std::vector<unsigned char> packed(8 * 20, 0xa5);
    surface.bits = packed.data();
    surface.width = surface.height = 8;
    surface.pitch = 20;
    surface.bit_count = 16;
    surface.r_mask = 0xf800;
    surface.g_mask = 0x7e0;
    surface.b_mask = 0x1f;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff00ff00, 1, 0, nullptr, 0, state);
    gpu->End();
    gpu->Sync(surface, false);
    for (unsigned y = 0; y < 8; ++y)
    {
        for (unsigned x = 0; x < 8; ++x)
        {
            unsigned short value;
            memcpy(&value, packed.data() + y * 20 + x * 2, 2);
            assert(value == 0x7e0);
        }
        for (unsigned x = 16; x < 20; ++x)
            assert(packed[y * 20 + x] == 0xa5);
    }
    assert(gpu->DriverModel8() && gpu->DriverModel9() && gpu->Glide());
    Gpu::Surface depth;
    assert(!gpu->Begin(surface, &depth));
    surface.bits = reinterpret_cast<unsigned char *>(pixels.data());
    surface.width = surface.height = 64;
    surface.pitch = 256;
    surface.bit_count = 32;
    surface.r_mask = 0xff0000;
    surface.g_mask = 0xff00;
    surface.b_mask = 0xff;
    state = {};
    state.viewport_width = state.viewport_height = 64;
    state.render[22] = 1;
    auto render = [&](const Vertex *v) {
        draw.vertices = reinterpret_cast<const unsigned char *>(v);
        gpu->Draw(draw, state);
    };
    auto finish = [&] {
        gpu->End();
        gpu->Sync(surface, false);
    };
    auto near = [](unsigned a, unsigned b) { return a > b ? a - b <= 1 : b - a <= 1; };
    Vertex translucent[] = {{4, 4, 0, 1, 0x80ff0000}, {60, 4, 0, 1, 0x80ff0000}, {4, 60, 0, 1, 0x80ff0000}};
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    state.render[27] = 1;
    state.render[19] = 5;
    state.render[20] = 6;
    render(translucent);
    finish();
    unsigned color = pixels[16 * 64 + 16];
    assert(near((color >> 16) & 255, 128) && near(color & 255, 127));
    state.render[27] = 0;
    state.render[15] = 1;
    state.render[24] = 192;
    state.render[25] = 5;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    render(translucent);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff);
    state.render[15] = 0;
    std::vector<unsigned> depths(64 * 64, 0xffffffff);
    depth.bits = reinterpret_cast<unsigned char *>(depths.data());
    depth.width = depth.height = 64;
    depth.pitch = 256;
    depth.bit_count = 32;
    depth.z_bits = 24;
    depth.stencil_bits = 8;
    depth.depth = true;
    Vertex closer[] = {
        {4, 4, .25f, 1, 0xffff0000}, {60, 4, .25f, 1, 0xffff0000}, {4, 60, .25f, 1, 0xffff0000}};
    Vertex farther[] = {
        {4, 4, .75f, 1, 0xff00ff00}, {60, 4, .75f, 1, 0xff00ff00}, {4, 60, .75f, 1, 0xff00ff00}};
    state.render[7] = state.render[14] = 1;
    state.render[23] = 2;
    assert(gpu->Begin(surface, &depth));
    gpu->Clear(7, 0xff0000ff, 1, 0, nullptr, 0, state);
    render(closer);
    render(farther);
    finish();
    gpu->SyncDepth(depth);
    assert(pixels[16 * 64 + 16] == 0xff0000);
    assert(near(depths[16 * 64 + 16] & 0xffffff, 0x400000));
    state.render[7] = 0;
    state.render[52] = 1;
    state.render[56] = 8;
    state.render[55] = 3;
    state.render[53] = state.render[54] = 1;
    state.render[57] = 7;
    state.render[58] = state.render[59] = 255;
    assert(gpu->Begin(surface, &depth));
    gpu->Clear(7, 0xff0000ff, 1, 0, nullptr, 0, state);
    render(closer);
    state.render[56] = 3;
    state.render[57] = 8;
    render(farther);
    finish();
    gpu->SyncDepth(depth);
    assert(pixels[16 * 64 + 16] == 0xff0000 && depths[16 * 64 + 16] >> 24 == 7);
    state.render[52] = 0;
    struct Textured
    {
        float x, y, z, rhw;
        unsigned color;
        float u, v;
    };
    const Textured textured[] = {{4, 4, 0, 1, 0xffffffff, .5f, .5f},
                                 {60, 4, 0, 1, 0xffffffff, .5f, .5f},
                                 {4, 60, 0, 1, 0xffffffff, .5f, .5f}};
    std::vector<unsigned> texels(4, 0xffff0000);
    Gpu::Surface texture = surface;
    texture.bits = reinterpret_cast<unsigned char *>(texels.data());
    texture.width = texture.height = 2;
    texture.pitch = 8;
    texture.a_mask = 0xff000000;
    texture.owner = 1;
    texture.handle = 3;
    texture.generation = 1;
    state.stage[0][1] = 4;
    state.stage[0][2] = 2;
    state.stage[0][3] = 0;
    state.stage[0][4] = 2;
    state.stage[0][5] = 2;
    state.stage[1][1] = 1;
    draw.fvf = 0x144;
    draw.stride = sizeof(Textured);
    draw.vertices = reinterpret_cast<const unsigned char *>(textured);
    assert(gpu->Begin(surface, nullptr));
    gpu->SetTexture(0, &texture);
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff0000);
    for (auto &p : texels)
        p = 0xff00ff00;
    ++texture.generation;
    assert(gpu->Begin(surface, nullptr));
    gpu->SetTexture(0, &texture);
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff00);
    state.stage[1][1] = 7;
    state.stage[1][2] = 1;
    state.stage[1][3] = 3;
    state.stage[1][4] = 1;
    state.render[60] = 0xff000040;
    assert(gpu->Begin(surface, nullptr));
    gpu->SetTexture(0, &texture);
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff40);
    unsigned char dxt[] = {0, 0xf8, 0x1f, 0, 0, 0, 0, 0};
    texture.bits = dxt;
    texture.width = texture.height = 4;
    texture.pitch = 8;
    texture.fourcc = 0x31545844;
    texture.bit_count = 0;
    texture.handle = 4;
    ++texture.generation;
    state.stage[1][1] = 1;
    assert(gpu->Begin(surface, nullptr));
    gpu->SetTexture(0, &texture);
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff0000);
    state.stage[0][1] = 1;
    state.render[28] = 1;
    state.render[35] = 3;
    state.render[34] = 0xff0000ff;
    float start = 0, end = 1;
    memcpy(&state.render[36], &start, 4);
    memcpy(&state.render[37], &end, 4);
    draw.fvf = 0x44;
    draw.stride = sizeof(Vertex);
    assert(gpu->Begin(surface, nullptr));
    render(closer);
    finish();
    color = pixels[16 * 64 + 16];
    assert(near((color >> 16) & 255, 191) && near(color & 255, 64));
    state.render[28] = 0;
    struct Model
    {
        float x, y, z, nx, ny, nz;
        unsigned color;
    };
    const Model model[] = {{-.8f, .8f, .5f, 0, 0, -1, 0xffffffff},
                           {.8f, .8f, .5f, 0, 0, -1, 0xffffffff},
                           {-.8f, -.8f, .5f, 0, 0, -1, 0xffffffff}};
    for (unsigned i = 0; i < 4; ++i)
        state.world[0][i * 5] = state.view[i * 5] = state.projection[i * 5] = 1;
    state.render[137] = state.render[143] = 1;
    state.material.diffuse[0] = state.material.diffuse[3] = 1;
    state.lights[0].enabled = true;
    state.lights[0].type = 3;
    state.lights[0].direction[2] = 1;
    for (unsigned i = 0; i < 4; ++i)
        state.lights[0].diffuse[i] = 1;
    draw.fvf = 0x52;
    draw.stride = sizeof(Model);
    draw.vertices = reinterpret_cast<const unsigned char *>(model);
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff0000);
    // Ground that begins behind the camera keeps its colour up to the lower edge.
    struct Ground { float x, y, z; unsigned color; };
    const Ground ground[] = {{-30, -1, -2, 0xffffffff}, {30, -1, -2, 0xffffffff}, {0, -1, 30, 0xffffffff}};
    state.render[137] = state.render[143] = 0;
    state.projection[11] = 1; state.projection[14] = -.1f; state.projection[15] = 0;
    draw.fvf = 0x42;
    draw.stride = sizeof(Ground);
    draw.vertices = reinterpret_cast<const unsigned char *>(ground);
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    gpu->Draw(draw, state);
    finish();
    for (unsigned x = 0; x < 64; ++x) assert(pixels[58 * 64 + x] == 0xffffff);
    assert(pixels[8 * 64 + 32] == 0xff);
    // The indexed path must use the base vertex and reject an out-of-bounds index.
    state = {};
    state.viewport_width = state.viewport_height = 64;
    state.render[22] = 1;
    const Vertex indexed_vertices[] = {{0, 0, 0, 1, 0xff00ff00}, triangle[0], triangle[1], triangle[2]};
    unsigned short indices[] = {0, 1, 2};
    draw = {};
    draw.primitive = Gpu::TriangleList;
    draw.fvf = 0x44;
    draw.stride = sizeof(Vertex);
    draw.vertices = reinterpret_cast<const unsigned char *>(indexed_vertices);
    draw.vertex_count = 4;
    draw.primitive_count = 1;
    draw.indices = indices;
    draw.index_count = 3;
    draw.base_vertex = 1;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff0000);
    draw.base_vertex = 0xffffffff;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff);
    draw.base_vertex = 1;
    state.render[9] = 1;
    Vertex varied[] = {indexed_vertices[0], triangle[0], triangle[1], triangle[2]};
    varied[2].color = 0xff00ff00;
    varied[3].color = 0xff0000ff;
    draw.vertices = reinterpret_cast<const unsigned char *>(varied);
    assert(gpu->Begin(surface, nullptr));
    gpu->Draw(draw, state);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff0000);
    state.render[9] = 2;
    state.render[7] = 2;
    state.render[14] = 1;
    state.render[23] = 2;
    state.w_near = 1;
    state.w_far = 5;
    Vertex wn[] = {
        {4, 4, .8f, .5f, 0xffff0000}, {60, 4, .8f, .5f, 0xffff0000}, {4, 60, .8f, .5f, 0xffff0000}};
    Vertex wf[] = {
        {4, 4, .1f, .25f, 0xff00ff00}, {60, 4, .1f, .25f, 0xff00ff00}, {4, 60, .1f, .25f, 0xff00ff00}};
    draw.indices = nullptr;
    draw.vertex_count = 3;
    draw.first_vertex = 0;
    assert(gpu->Begin(surface, &depth));
    gpu->Clear(7, 0xff0000ff, 1, 0, nullptr, 0, state);
    render(wn);
    render(wf);
    finish();
    gpu->SyncDepth(depth);
    assert(pixels[16 * 64 + 16] == 0xff0000);
    assert(near(depths[16 * 64 + 16] & 0xffffff, 0x400000));
    state = {};
    state.viewport_width = state.viewport_height = 64;
    state.render[22] = 1;
    if (gpu->PixelShaders() && gpu->VertexShaders())
    {
        const unsigned ps[] = {0xffff0101, 1, 0x800f0000, 0xa0e40000, 0xffff}; // mov r0,c0
        state.pixel_shader = {ps, 5, 1};
        state.ps_constants[0][2] = state.ps_constants[0][3] = 1;
        assert(gpu->Begin(surface, nullptr));
        render(triangle);
        finish();
        assert(pixels[16 * 64 + 16] == 0xff);
        state.ps_constants[0][2] = 0;
        state.ps_constants[0][1] = 1;
        assert(gpu->Begin(surface, nullptr));
        render(triangle);
        finish();
        assert(pixels[16 * 64 + 16] == 0xff00);
        const unsigned vs[] = {0xfffe0101, 1, 0xc00f0000, 0x90e40000, 1, 0xd00f0000, 0x90e40001, 0xffff};
        struct Inputs
        {
            float position[4], color[4];
        };
        const Inputs inputs[] = {{{-.8f, .8f, .5f, 1}, {1, 0, 0, 1}},
                                 {{.8f, .8f, .5f, 1}, {1, 0, 0, 1}},
                                 {{-.8f, -.8f, .5f, 1}, {1, 0, 0, 1}}};
        state.pixel_shader = {};
        state.vertex_shader = {vs, 8, 2};
        draw.shader_inputs = true;
        draw.stride = sizeof(Inputs);
        draw.vertices = reinterpret_cast<const unsigned char *>(inputs);
        assert(gpu->Begin(surface, nullptr));
        gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
        gpu->Draw(draw, state);
        finish();
        assert(pixels[16 * 64 + 16] == 0xff0000);
        if (gpu->ReadsInputs(2) && gpu->ReadsInputs(4))
        {
            // Where the program has them: FLOAT3 positions without a w, and D3DCOLOR from another stream.
            float places[] = {9, -.8f, .8f, .5f, 9, .8f, .8f, .5f, 9, -.8f, -.8f, .5f};
            unsigned colours[] = {0xff00ff00, 0xff00ff00, 0xff00ff00};
            Gpu::Input given[2];
            given[0] = {0, 2, 16, 12, reinterpret_cast<const unsigned char *>(places + 1), reinterpret_cast<const unsigned char *>(places), sizeof places};
            given[1] = {1, 4, 4, 4, reinterpret_cast<const unsigned char *>(colours), reinterpret_cast<const unsigned char *>(colours), sizeof colours};
            auto direct = draw;
            direct.inputs = given;
            direct.input_count = 2;
            direct.stride = 16;
            for (unsigned i = 0; i < 12; ++i)   // the first ones from memory, the later ones kept on the card
            {
                if (i == 10) for (auto &c : colours) c = 0xff0000ff;
                assert(gpu->Begin(surface, nullptr));
                gpu->Clear(1, 0xffff0000, 1, 0, nullptr, 0, state);
                gpu->Draw(direct, state);
                finish();
                assert(pixels[16 * 64 + 16] == (i < 10 ? 0xff00u : 0xffu));
            }
            printf("SHADER INPUTS PASS\n");
        }
        const unsigned ps2[] = {0xffff0200, 0x02000001, 0x800f0800, 0xa0e40000, 0xffff}; // mov oC0,c0
        state.pixel_shader = {ps2, 5, 3};
        assert(gpu->Begin(surface, nullptr));
        gpu->Draw(draw, state);
        finish();
        assert(pixels[16 * 64 + 16] == 0xff00);
        state.pixel_shader = {};
        state.vertex_shader = {};
        draw.shader_inputs = false;
        draw.stride = sizeof(Vertex);
        draw.fvf = 0x44;
    }
    // More distinct descriptor sets than one pool holds must preserve the target.
    state.stage[0][1] = 2;
    state.stage[0][2] = 3;
    state.stage[0][4] = 1;
    assert(gpu->Begin(surface, nullptr));
    for (unsigned i = 0; i < 1030; ++i)
    {
        state.render[60] = 0xff010000 | i;
        render(triangle);
    }
    finish();
    assert(pixels[16 * 64 + 16] == 0x010405);
    state.stage[0][1] = 1;
    Gpu::GlideState glide;
    glide.clip[2] = glide.clip[3] = 64;
    Gpu::GlideVertex gv[3];
    for (unsigned i = 0; i < 3; ++i)
    {
        gv[i].x = triangle[i].x;
        gv[i].y = triangle[i].y;
        gv[i].r = gv[i].a = 255;
        gv[i].ooz = 16384;
        gv[i].oow = .5f;
        gv[i].s0 = gv[i].t0 = 128;
        gv[i].q0 = 1;
    }
    assert(gpu->Begin(surface, &depth));
    gpu->Clear(7, 0xff0000ff, 1, 0, nullptr, 0, state);
    glide.depth_mode = 1;
    glide.depth_mask = true;
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    gpu->SyncDepth(depth);
    assert(pixels[16 * 64 + 16] == 0xff0000);
    assert(near(depths[16 * 64 + 16] & 0xffffff, 0x400040));
    glide.depth_mode = 2;
    assert(gpu->Begin(surface, &depth));
    gpu->Clear(7, 0xff0000ff, 1, 0, nullptr, 0, state);
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    gpu->SyncDepth(depth);
    assert(near(depths[16 * 64 + 16] & 0xffffff, 0x100010));
    // Glide texels, chroma rejection, alpha test, fog table, blend and color masks.
    texture.fourcc = 0;
    texture.bit_count = 32;
    texture.bits = reinterpret_cast<unsigned char *>(texels.data());
    texture.width = texture.height = 2;
    texture.pitch = 8;
    ++texture.generation;
    glide.depth_mode = 0;
    glide.tmu[0].textured = true;
    glide.tmu[0].width = glide.tmu[0].height = 2;
    glide.color_function = 3;
    glide.color_factor = 8;
    glide.color_other = 1;
    assert(gpu->Begin(surface, nullptr));
    gpu->SetTexture(0, &texture);
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff00);
    glide.chroma_key = true;
    glide.chroma_value = 0xff00;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    gpu->SetTexture(0, &texture);
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff);
    glide.chroma_key = false;
    glide.color_function = 1;
    glide.alpha_test = 4;
    glide.alpha_reference = 255;
    assert(gpu->Begin(surface, nullptr));
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff);
    glide.alpha_test = 7;
    glide.fog_mode = 2;
    glide.fog_color = 0xff;
    for (auto &f : glide.fog_table)
        f = 128;
    assert(gpu->Begin(surface, nullptr));
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    color = pixels[16 * 64 + 16];
    assert(near((color >> 16) & 255, 127) && near(color & 255, 128));
    glide.fog_mode = 0;
    glide.rgb_source = 1;
    glide.rgb_destination = 5;
    for (auto &v : gv)
        v.a = 128;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    color = pixels[16 * 64 + 16];
    assert(near((color >> 16) & 255, 128) && near(color & 255, 127));
    glide.rgb_mask = false;
    assert(gpu->Begin(surface, nullptr));
    gpu->Clear(1, 0xff0000ff, 1, 0, nullptr, 0, state);
    gpu->DrawGlide(Gpu::TriangleList, gv, 3, glide);
    finish();
    assert(pixels[16 * 64 + 16] == 0xff);
    printf("OPENGL PASS: %s, triangle, clears, CPU writes, RGB565, blend, alpha, depth, stencil, textures, "
           "generations, multitexture, DXT1, fog, lighting, indices, Glide "
           "combine/texture/chroma/alpha/Z/W/fog/blend/masks\n",
           gpu->Name());
}
