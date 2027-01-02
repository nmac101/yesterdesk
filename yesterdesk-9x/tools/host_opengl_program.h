// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <string>
#include <utility>
#include <vector>
namespace HostOpenGL::Program
{
// A shader of Direct3D 8 or 9 as statements of GLSL 1.20 for a card of 2005: registers are
// plain variables, constants are read where they lie (vk[] or pk[], up to
// K_LAST), and loops and branches await their constants (Flow120).
struct Glsl120
{
    std::string body;
    std::vector<std::pair<unsigned, std::array<float, 4>>> defines;   // constants of the program itself
    unsigned constants = 0;                                          // how many it can read
    unsigned coords = 0, samplers = 0, inputs = 0, outputs = 0;        // bits: texture coordinates, stages, v and oT
    bool relative = false, bump = false, flow = false;
};
bool Translate120(const unsigned *tokens, unsigned count, bool pixel, Glsl120 &out, std::string &error);
std::string Flow120(const std::string &body, const int (*integers)[4], const unsigned *booleans);
extern const char Helpers120[];
} // namespace HostOpenGL::Program
