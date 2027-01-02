# Third-party software

Neo98 builds on a lot of open source work. Thank you to everyone behind these
projects.

The exact versions, download addresses and checksums are pinned in
`fex/dependencies.json` and `unicorn/dependencies.json`. The license texts are in [LICENSES](LICENSES), and
the package carries a copy of them.

## Inside the app

| Project | What Neo98 uses it for | License |
| --- | --- | --- |
| [FEX](https://github.com/FEX-Emu/FEX) | Translating x86 code to ARM64 (not in the x86-64 package) | MIT |
| [Unicorn](https://github.com/unicorn-engine/unicorn), based on [QEMU](https://www.qemu.org) | Running 16-bit code, and as a second CPU backend, on ARM64 (not in the x86-64 package) | GPL-2.0, with parts under LGPL-2.1, BSD and MIT |
| [DOSBox Pure](https://github.com/schellingb/dosbox-pure) | DOS programs; its TinySoundFont (MIT) plays SoundFonts | GPL-2.0-or-later |
| [open-verite-sdk](https://github.com/neetburst/open-verite-sdk) | The names, packet formats and rules of RRedline (docs/RREDLINE.md) | MIT |
| [SDL](https://www.libsdl.org) 2 | Window, input, sound and game controllers | zlib |
| [TimGM6mb](https://packages.debian.org/source/sid/timgm6mb-soundfont) by Tim Brechbill | The included SoundFont, a separate file with the instruments for MIDI music | GPL-2.0 |

FEX brings a few libraries of its own:
[fmt](https://github.com/fmtlib/fmt) (MIT),
[range-v3](https://github.com/ericniebler/range-v3) (BSL-1.0),
[unordered_dense](https://github.com/martinus/unordered_dense) (MIT),
[VIXL](https://github.com/FEX-Emu/vixl) (BSD-3-Clause),
[xxHash](https://github.com/Cyan4973/xxHash) (BSD-2-Clause),
[SoftFloat](https://www.jhauser.us/arithmetic/SoftFloat.html) (BSD-3-Clause),
[Cephes](https://www.netlib.org/cephes/) (BSD) and
[tiny-json](https://github.com/rafagafe/tiny-json) (MIT).

Neo98 uses patched builds of Unicorn and DOSBox Pure. The patches are part of
the Neo98 source code.

## The other versions of Windows

The package yesterdesk-nt is based on [win4wine](https://github.com/win4wine/win4wine) v0.22.0 with our changes (the folder `yesterdesk-nt`), with its
patched [Wine](https://www.winehq.org), under the GNU LGPL version 2.1 or later ([yesterdesk-nt/LICENSE](yesterdesk-nt/LICENSE)).
Its setup screen (`package/setup-screen.cpp`) is a program of its own, under the GPL version 2 or later like yesterdesk-9x.
So are the programs with code of yesterdesk-9x that its sessions start: `linux-desktop`, `linux-environment`, `yd-automation` and `update.dll` (`session`), and
`disc-data`, `disc-audio`, `yesterdesk-cast`, `message-box`, `stop-screen`, `yesterdesk-mcp` and `windows-update` (`yesterdesk-shared`).
The blue screen (`stop-screen`, in both packages) has the font of [ReactOS](https://github.com/reactos/reactos)'s boot video driver (`yesterdesk-shared/screen/boot_font.h`, GPL version 2 or later,
Copyright 2016 Roy Tam; the glyphs are Plan 9's, by Markus Kuhn) and the 8x8 font of DOSBox Pure. Microsoft's wording is not in it: setup reads that from the user's disc.
The source of that Wine is [Wine 11.0](https://gitlab.winehq.org/wine/wine/-/tree/wine-11.0) with the patches in `yesterdesk-nt/wine/patches`; `yesterdesk-nt/wine/build.sh` gets it, applies them and builds it.
It includes a copy of [FreeType](https://freetype.org) 2.13.3 with `yesterdesk-nt/wine/freetype.patch`, under the FreeType License; its text is in the package (`LICENSES/libs/freetype`).
The patches in `yesterdesk-nt/wine/patches/backports` are from newer versions of [Wine](https://gitlab.winehq.org/wine/wine), from [Wine Staging](https://gitlab.winehq.org/wine/wine-staging) and from [Proton](https://github.com/ValveSoftware/wine), all under the LGPL 2.1 or later; each patch names the authors.
Some of its patches are from [LiberNT](https://github.com/LiberNT/LiberNT), to files that are under the LGPL.
The Dock of the login screen (yesterdesk-login) has the [logo of ReactOS](https://commons.wikimedia.org/wiki/File:ReactOS_logo.svg) without its letters
(`yesterdesk-shared/login/reactos.svg`, GPL, by Cristan and others; the name and logo are trademarks of the ReactOS project).
Nothing else of ReactOS (GPL) is in it: who installs it downloads it from the ReactOS project.

## Only for development and tests

Build and test scripts download these, but they never end up in the app:

- Tests from [Wine](https://www.winehq.org) and [ReactOS](https://reactos.org) (LGPL and GPL), to compare Neo98 with Windows
- The SDL test suite (LGPL)

## Microsoft software

Neo98 contains no Microsoft software. Yesterdesk includes one thing of Microsoft's, the
web pages of Windows Update 3.1 (`yesterdesk-shared/windows-update/pages`), as [Windows Update Restored](http://v3.windowsupdaterestored.com)
serves them. They are (c) Microsoft Corporation, included for preservation and not
under the license of Yesterdesk; no program is among them. The files it needs from Windows, such
as system DLLs, fonts and icons, come from the user's own Windows 98 CD, and
Microsoft's license terms apply to them.
