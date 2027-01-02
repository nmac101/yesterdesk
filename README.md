# Yesterdesk

A desktop environment for X11 in which Windows 98 is the desktop and the window
manager: its frames, Start menu, taskbar and tray hold Windows and Linux
programs alike. No virtual PC: Windows programs run directly on the processor,
and Explorer, the dialogs and the system programs are the real ones from your own
Windows 98 CD.

How it works, how to try it in a window and what it cannot do is in
[yesterdesk-9x/docs/DESKTOP-SESSION.md](yesterdesk-9x/docs/DESKTOP-SESSION.md). How an AI model or a script drives it is in
[yesterdesk-shared/automation/AUTOMATION.md](yesterdesk-shared/automation/AUTOMATION.md). Linux programs can show windows of Windows 98 too:
[yesterdesk-9x/docs/TOOLKIT.md](yesterdesk-9x/docs/TOOLKIT.md). Windows 2000, XP, 7 and ReactOS can be desktops beside it:
[yesterdesk-nt/docs/WINDOWS-VERSIONS.md](yesterdesk-nt/docs/WINDOWS-VERSIONS.md).

## The two parts

| Folder and package | What it is | Based on |
| --- | --- | --- |
| [`yesterdesk-9x`](yesterdesk-9x/ARCHITECTURE.md) | Windows 98 as the desktop | [Neo98](https://github.com/horvath456/neo98) |
| [`yesterdesk-nt`](yesterdesk-nt/README.md) | Windows 2000, XP, 7 and ReactOS as desktops | [win4wine](https://github.com/win4wine/win4wine) and [Wine](https://www.winehq.org) |

Install one or both: neither needs the other. `tools/` has what is for both: the packages and the checks.

## What you need

This is for Windows 98; [yesterdesk-nt](yesterdesk-nt/docs/WINDOWS-VERSIONS.md) says what the others need.

- A 64-bit x86 PC with Linux 5.11 or newer and X11: Debian 13, Ubuntu 24.04 or
  later for the package. 3D needs OpenGL 2.1.
- An image of the Windows 98 Second Edition CD that came with a PC (OEM), in
  English, German or Spanish, and its product key; or the drive C: of an
  installed Windows 98, as a folder or ZIP.
- About 2 GB of free disk space.

Yesterdesk contains no Microsoft software. Setup takes it from your CD.

## Building and installing

On Debian or Ubuntu:

```sh
sudo apt install git make clang-18 llvm-18 lld-18 libsdl2-dev libgtk-3-dev libgtk2.0-dev \
    cmake ninja-build python3-venv pkg-config zlib1g-dev patchelf \
    libpipewire-0.3-dev libxcomposite-dev libxdamage-dev libx11-xcb-dev curl xz-utils \
    gcc-mingw-w64 golang-1.24-go libxcb1-dev libxcb-{randr,composite,damage,render,shape,xfixes,xtest}0-dev \
    libxcb-present-dev libxcursor-dev libxkbcommon-dev libgdk-pixbuf-2.0-dev librsvg2-common libpango1.0-dev
git clone https://github.com/nmac101/yesterdesk.git
cd yesterdesk
export NEO98_LLVM_BIN=/usr/lib/llvm-18/bin
python3 yesterdesk-9x/neo98.py app --target linux-x64
python3 tools/package.py            # or only some: tools/package.py 9x login
sudo apt install ./build/yesterdesk-{login,9x}_*_amd64.deb      # Windows 98
sudo apt install ./build/yesterdesk-{login,nt}_*_amd64.deb      # the others
```

Then choose **Windows 98** on the login screen (or let Yesterdesk be the login screen too:
[yesterdesk-shared/login/LOGIN-SCREEN.md](yesterdesk-shared/login/LOGIN-SCREEN.md)). The first time, Setup asks for the CD
image and the product key and installs Windows.

[yesterdesk-9x/docs/BUILDING.md](yesterdesk-9x/docs/BUILDING.md) has the details and the tests,
[yesterdesk-9x/ARCHITECTURE.md](yesterdesk-9x/ARCHITECTURE.md) explains how the inside works, and
[yesterdesk-9x/docs/KNOWN-GAPS.md](yesterdesk-9x/docs/KNOWN-GAPS.md) lists what Windows 98 does and Yesterdesk does
not do yet.

## Finding your way in the source

For developers and AI models. Every folder's documents say what is true now; read the one for the part you change.

| To learn about | Read |
| --- | --- |
| Windows 98: how the engine and the desktop work | [yesterdesk-9x/ARCHITECTURE.md](yesterdesk-9x/ARCHITECTURE.md), then the list in [yesterdesk-9x/docs/README.md](yesterdesk-9x/docs/README.md) |
| Windows 2000, XP, 7 and ReactOS | [yesterdesk-nt/AGENTS.md](yesterdesk-nt/AGENTS.md) (rules and folders), then [yesterdesk-nt/docs/README.md](yesterdesk-nt/docs/README.md) |
| One of our patches for Wine | [yesterdesk-nt/docs/patches.md](yesterdesk-nt/docs/patches.md), then the file of the patch's folder in `yesterdesk-nt/docs/patches/`: each patch has a heading with its name |
| Driving a session from a program (MCP) | [yesterdesk-shared/automation/AUTOMATION.md](yesterdesk-shared/automation/AUTOMATION.md) |
| Windows Update for Linux packages | [yesterdesk-shared/windows-update/WINDOWS-UPDATE.md](yesterdesk-shared/windows-update/WINDOWS-UPDATE.md) |

`yesterdesk-shared/` holds the code that both parts use: the window manager's core (`wm`), the look of Linux
programs (`look`), disc images (`disc`), the tray menu (`tray`), file dialogs and screen sharing (`portal`),
text-mode screens (`screen`), the session's helpers (`session`), and the two above.

## License

Yesterdesk is a fork of [Neo98](https://github.com/horvath456/neo98), which does the
hard part, and like it free software under the GNU General Public License, version 2
or (at your option) any later version. See [COPYING](COPYING). The other projects it
builds on are in [THIRD_PARTY.md](THIRD_PARTY.md).

This license does not cover the original pages of Windows Update in
`yesterdesk-shared/windows-update/pages`: they are (c) Microsoft
Corporation, included for preservation.

Yesterdesk is an independent project and isn't affiliated with Microsoft, which owns the
Windows trademark.
