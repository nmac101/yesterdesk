#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""RRedline draws the pictures it is told to (docs/RREDLINE.md).

tools/redline_fixture.c draws through REDLINE.DLL and VERITE.DLL into a window and on the whole
screen and reads points of each picture back from the screen.

    build/analysis-venv/bin/python tools/test_redline_host.py [--no-build] [--binary HOST]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import argparse
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import plain_fixture  # noqa: E402
from test_metal_host import compare  # noqa: E402

EXPECTED = '''ordinals 1
open 258
surface 258
bytes 70800
stride 36
list 1
flat 101010 ff8242 ff8242 101010 ef0808 10ef00 0808ef ff0000 ff0000 101010 00ff00 101010 ffffff ffffff 101010
depth ff0000 ff0000 00ff00 ff0000 ffffff ff0000 0000ff
textures ff0000 00ff00 0000ff ffffff ff0000 00ff00 0000ff 424142 848284 bdbebd ff0000 00ff00 0000ff ffff00 ff0000 ffffff 0000ff ff0000
combine ff0000 008a73 0000ff 84007b 840000 848284 ff0000 73ff00 ffff00 000000 00ff00 0000ff 00ff00
fog 84007b ff0000 7b0084 0000ff
address ff0000 00ff00 ff0000 00ff00 ff0000 00ff00 00ff00 0000ff ffffff 0000ff 00ff00 ff0000 00ff00 ff0400 00fb00
packets 00ffff 00ffff 0000ff ff00ff 000000 ff0000 00ff00 0000ff ffffff
space 7
copies ff0000 00ff00 ffffff ff0000 00ff00 ffffff ff0000 0000ff ffff00 000000 ffff00 ff0000 0000ff ff0000 00ff00 000000 ffff00 00ffff
lines 000000 ffffff ffffff ffffff 000000 ffffff ffffff ffffff 080408 bdbebd 000000 ff0000 00ff00 0000ff ff0000 ff0000 00ff00 000000 ff0000 00ff00 ffffff 00ff00 ff0000 000000 ff0000 00ff00
locked f800
address 1
read 7e0
bytes ff0000 00ff00 0000ff 00ff00
canvas 0000ff 00ff00 000000
free 258
busy 276
yuv 1fd
handler 6501fd
dc 22a
last 9f022a
window 271
format 25b
text 1
mode 1
full 1f4
width 280
flip 0000ff ffff00 ffff00
bits 1f4
issue 1f4
indexed 004000 00ff00
close 258
width 320
end'''.splitlines()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    out = neo98.output_directory('redline')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build
                             else build_host(name='neo98-host-opengl', opengl=True))
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('redline_fixture.c', drive / 'REDLINE.EXE')
    lines, log = plain_fixture.run(out, binary, drive, r'C:\REDLINE.EXE', r'C:\REDLINE.TXT', seconds=60, desktop='800x600')
    return compare('REDLINE', lines, EXPECTED, log)


if __name__ == '__main__':
    raise SystemExit(main())
