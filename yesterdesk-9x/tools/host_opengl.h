// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace Gpu { class Backend; }
namespace HostOpenGL
{
// Direct3D, Glide and OpenGL of the programs on OpenGL 2.1 with framebuffer
// objects, through GLX on a connection of its own. Null without either.
Gpu::Backend *Install();
// Full-screen pictures straight from the card, in a window of its own over the
// host's X11 window, until Hide. Without it they go through guest memory.
bool AttachX11(unsigned long window);
void Detach();
bool CanPresent(const unsigned char *bits);
bool Present(const unsigned char *bits, int width, int height, bool whole = false, bool again = false);
// The gamma of the display, on every picture Present shows.
void SetGamma(float gamma);
// Brings the bytes of a picture of the card up to date.
void ReadScanout(const unsigned char *bits);
void Hide();
// Whether the installed renderer's driver takes a Direct3D shader whose stages
// hold textures of `kind` (0 none, 1 flat, 2 cube, 3 volume); for tests.
bool Compiles(const unsigned *tokens, unsigned count, bool pixel, unsigned kind);
}
