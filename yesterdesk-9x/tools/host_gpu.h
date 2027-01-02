// SPDX-License-Identifier: GPL-2.0-or-later
// The Gpu::Backend of the host: OpenGL, or none.
#pragma once
#include <cstdlib>
#include <cstring>
#ifdef NEO98_WITH_OPENGL
#include "../src/gpu_backend.h"
#include "host_opengl.h"
#endif
namespace HostGpu
{
// NEO98_GPU=none leaves it out; any other value is OpenGL.
inline Gpu::Backend *Install()
{
#ifdef NEO98_WITH_OPENGL
    const char *wanted = getenv("NEO98_GPU");
    if (!wanted || strcmp(wanted, "none")) return HostOpenGL::Install();
#endif
    return nullptr;
}
}
