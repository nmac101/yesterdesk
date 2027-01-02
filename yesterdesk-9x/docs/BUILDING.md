# Building Yesterdesk

Everything goes through one script, `neo98.py`, in the top folder of the
repository. It fetches the dependencies, builds the app and runs it.

## Installing Windows from the command line

The session has its own Setup. The same installation runs from the command line
with:

```sh
sudo apt install cabextract nasm
python3 neo98.py setup --iso '/path/to/Windows 98 Second Edition.iso'
```

Setup asks for the product key without showing it, installs Windows in the
background and puts drive C: in `build/win98-c`. To use a Windows folder
somewhere else, set `NEO98_WIN98_ROOT` to it.

## Running from the command line

```sh
python3 neo98.py run                                # the Windows desktop
python3 neo98.py run --app mspaint                  # Paint
python3 neo98.py run --exe 'C:\WINDOWS\NOTEPAD.EXE' # any program by its Windows path
python3 neo98.py run --seamless                     # every program in its own window
python3 neo98.py run --drive 'D=/path/to/folder' --cdrom /path/to/game.iso
```

`run` builds first when something changed; add `--no-build` to skip that.
The keys type what the layout of your keyboard says: Neo98 takes German, US
English, Spanish, Latin American or Norwegian from your desktop session or
the system's keyboard settings. Set `NEO98_KEYMAP=DE`, `US`, `ES`, `LA` or `NO`
to choose one yourself. [KEYBOARD-MAP.md](KEYBOARD-MAP.md) explains the details.

Programs that write to drive C: really change it. When you experiment, point
`--drive-c` at a copy.

Windows starts with the date and time of your computer. When you set the
clock in Windows, Neo98 remembers how far it is from your computer's clock, in
the file `win98-c.clock` next to drive C:, and Windows has that date again at
the next start. To go back to your computer's time, delete that file or start
once with `--host-clock`.

## Tests

The tests live in `tools/` as `test_*.py` files, and each one can run on its
own:

```sh
python3 tools/test_release_smoke.py --source build/win98-c --program NOTEPAD.EXE
```

`python3 tools/test_public.py` runs every test that needs no Windows
installation, a few at a time, and prints one table. This is what CI runs on
Linux x64. Tests that need drive C: are listed as NEEDS-WIN98
instead of failing. `tools/public_tests.json` lists the tests known to fail on
each platform; the run fails only on other failures.

Tests that start Windows programs need an installed Windows in
`build/win98-c` (or the folder in `NEO98_WIN98_ROOT`). They work on a private
copy of it and keep the sound off.

The copy comes from a snapshot of the state setup left, `win98-c.setup`
beside the folder, with a manifest of every file that tells when a test
wrote into it (`tools/win98_c.py`). A drive C: that setup did not make on
this machine, such as a copy of another installation, gets its snapshot
with `python3 tools/win98_c.py --snapshot FOLDER`, and `NEO98_WIN98_ROOT=FOLDER`
then runs the tests against it. A folder whose name ends in `.setup`, given
with `NEO98_WIN98_PRISTINE=1`, is taken as the snapshot itself; its manifest
is written when a test first uses it.

The tests also run over a drive of Windows 95 OSR2, which shares most of
its programs and DLLs with Windows 98. Where the two differ, a test reads
the version of the drive's KERNEL32.DLL (`win98_c.kernel_version`) and
expects that version's content, as measured in it or read from its files:
Windows 95's Start menu is a popup menu of USER (`win98_c.start_menu_class`),
its desktop has other icons, its SYSTEM.INI the cells of Courier New for
MS-DOS windows, its Explorer starts the Welcome box at every logon unless
the user turned it off (`test_support.welcome_off`). A test whose subject
Windows 95 does not have (System Information, Lucida Console,
DirectSoundCapture, the upgrade step of MSPRINT.DLL) skips and says why.

The native tests compile the sources of `src/` into a runner of their own,
or link the sanitized runtime objects of `tools/native_app.py`, as the
hosts are built (`NEO98_RUNTIME_CONTENT`): the runner reads the tables of
KERNEL32, USER and GDI out of drive C: when it starts and takes Fixedsys
out of its VGAFIX.FON (`tools/runner_windows.py`,
`tools/runner_windows_data.h`), so a public checkout builds and runs them
with only `NEO98_WIN98_ROOT`. A runner whose guest reads the registry also
reads the drive's hives, as the hosts do. `runner_windows.build` links a
test's own sources against those objects; a source the test changes or
includes itself takes the place of its object. Built this way, GDI gives a
new DC and USER its system font out of the catalogue of installed fonts,
which an application fills when it starts: a runner that makes a DC or
starts USER before any program reads the fonts first
(`tools/runner_windows_fonts.h`). The headless probe that tests of programs
start (`tools/probe_application.cpp`, `native_app.build_fast`) is built the
same way: it mounts drive C:, reads the tables out of it and starts the
registry from its hives, as the hosts do.

A few tests build their Windows or DOS fixtures with the MinGW cross compiler
(`i686-w64-mingw32-gcc`) or with `nasm`, and skip without them:
`sudo apt install gcc-mingw-w64-i686 nasm`.

## Checks before every commit

The commands here are for the folder `yesterdesk-9x`, except these.

`tools/check_release.py`, in the folder above, checks that every tracked file may be published:
no product keys, issue numbers, addresses or other provenance notes about
Windows binaries, build products or unlisted binaries, broken document links. CI runs it on every push and pull request. Run it before
each commit with the hook in `.githooks`, once per checkout:

```sh
git config core.hooksPath .githooks
```

The hook checks only the staged changes; `python3 tools/check_release.py`
checks the whole tree. A finding names the file and the rule, never the
matched text.

## Linux

Yesterdesk runs the x86 code of Windows programs
directly on the processor, so it needs a 64-bit x86 PC and a kernel with
Syscall User Dispatch (Linux 5.11 or newer). It has been tested on Ubuntu
24.04.

On Ubuntu:

```sh
sudo apt install git make clang-18 llvm-18 lld-18 libsdl2-dev libgtk-3-dev libx11-xcb-dev \
    cmake ninja-build python3-venv pkg-config zlib1g-dev patchelf cabextract nasm
export NEO98_LLVM_BIN=/usr/lib/llvm-18/bin
python3 neo98.py setup --iso '/path/to/Windows 98 Second Edition.iso'
python3 neo98.py run
```

The window uses GTK and SDL 2 under X11. 3D graphics use OpenGL 2.1 with
framebuffer objects; `--gpu none` leaves them out.

`python3 neo98.py app --target linux-x64` packs everything into
`build/Neo98.AppDir`. Direct3D has the vertex and pixel shaders of
Direct3D 8 and 9 (1.0 to 2.0). `NEO98_GPU=none` in the environment turns 3D off;
every other value is OpenGL. `YESTERDESK_NO_SCANOUT=1` shows full-screen games through
guest memory instead of straight from the card. `NEO98_GPU_THREAD=0` draws on the thread of the
program, and `NEO98_GPU_GATHER=0` hands each request to nouveau, the free driver for NVIDIA cards, to the kernel
by itself. `--frame-limit none` does not hold games to the refresh rate of the monitor (docs/DISPLAY-MODE.md). `python3 ../tools/package.py 9x` (with `libgtk2.0-dev` for the file dialogs of GTK 2 programs, `qtbase5-dev` and `qt6-base-dev` for the look of Qt programs, and `libpipewire-0.3-dev`, `libxcomposite-dev` and `libxdamage-dev` for screen sharing) makes the .deb of it
([DESKTOP-SESSION.md](DESKTOP-SESSION.md)). It needs the same or a newer glibc
than the machine that built it.
