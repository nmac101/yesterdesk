#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The end of the "starting" pointer leaves a pointer that was hidden meanwhile.

A screen saver hides the pointer before it is ready for messages; the program
that started it then put the arrow back over it (tools/launch_pointer_fixture.c).

    build/analysis-venv/bin/python tools/test_launch_pointer_host.py [--no-build]
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

if not shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
    print('SKIP: needs i686-w64-mingw32-gcc')
    sys.exit(77)
ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT)]
import native_app  # noqa: E402
import neo98  # noqa: E402
import win98_c  # noqa: E402
from png_reader import read_png  # noqa: E402


def main():
    if '--no-build' not in sys.argv:
        native_app.build_headless_host(opengl=False)
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('launch-pointer')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = out / 'c'
    subprocess.run(['cp', '-a', '--reflink=auto', str(pristine), str(drive)], check=True)
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), win98_c.journal(drive))
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/launch_pointer_fixture.c'), '-nostartfiles',
                    '-Wl,-e,_mainCRTStartup', '-mwindows', '-o', str(drive / 'LAUNCH.EXE')], check=True)
    shot = out / 'saver.png'
    env = dict(os.environ, SDL_AUDIODRIVER='dummy', NEO98_HEADLESS_OUTPUT='image:640x480',
               NEO98_HOST_INPUT=f'0:move=300,200;0:wait=Saver|ready;0.3:shot={shot};0.5:quit=1')
    try:
        result = subprocess.run([str(ROOT / 'build/native-app/neo98-headless'), '--drive-c', str(drive), '--desktop',
                                 '640x480', '--exe', 'C:\\LAUNCH.EXE', '--command', 'LAUNCH.EXE', '--time-limit', '40'],
                                cwd=ROOT, env=env, capture_output=True, text=True, timeout=60)
        (out / 'log.txt').write_text(result.stdout + result.stderr)
    finally:
        shutil.rmtree(drive, ignore_errors=True)
    width, height, pixels = read_png(shot)
    lit = sum(map(bool, pixels))
    print('ok  ' if not lit else 'FAIL', f'the pointer stays hidden: {lit} bytes of {width}x{height} are not black')
    return 1 if lit else 0


if __name__ == '__main__':
    sys.exit(main())
