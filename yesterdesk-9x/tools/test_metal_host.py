#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""S3 MeTaL draws the pictures it is told to (docs/S3-METAL.md).

tools/metal_fixture.c draws through METAL.DLL into a window and on the whole
screen and reads points of each picture back from the screen.

    build/analysis-venv/bin/python tools/test_metal_host.py [--no-build] [--binary HOST]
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

EXPECTED = '''same 1
window 1
buffers 1
flat 102030 ff8040 ff8040 102030 102030 ff8040 ff8040 102030
depth 00ff00 00ff00 ff0000 00ff00 ff0000
textures 1
argb 800000 008000 000080 808080
formats 800000 808080 800000 008000 808000 800000 000080 ff0000 000000
perspective ff0000 00ff00
address ff0000 ffffff ff0000 ff0000 ffffff
alpha 80007f 0000ff ff0000 40bf00 0000bf
stages 205000
shapes 000000 ffffff ffffff 000000 ff00ff ff00ff 00ffff 00ffff
masks 202020 ffffff 000000 000000 00ff00
canvas 0080ff 000000
surface 0
queue 0
error 8
handle 0
error 5
chip 8a22
mode 0
error 2
screen 1
width 280
full 000040 ffff00 ffff00
close 1
width 320
end'''.splitlines()


def same(line, expected):
    """The words, a colour within what a card may round."""
    words, wanted = line.split(), expected.split()
    return len(words) == len(wanted) and all(
        a == b or len(a) == len(b) == 6 and all(abs((int(a, 16) >> s & 255) - (int(b, 16) >> s & 255)) <= 2 for s in (0, 8, 16))
        for a, b in zip(words, wanted))


def compare(name, lines, expected, log):
    failures = [f'expected {b!r}, got {a!r}' for a, b in zip(lines, expected) if not same(a, b)]
    if len(lines) != len(expected):
        failures.append(f'{len(lines)} lines of {len(expected)}: {log[-600:]}')
    for failure in failures:
        print('FAIL', failure)
    print(f'{name} {"FAIL" if failures else "PASS"}: {len(expected)} lines')
    return 1 if failures else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    parser.add_argument('--binary', type=Path)
    args = parser.parse_args()
    out = neo98.output_directory('metal')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = args.binary or (ROOT / 'build/native-app/neo98-host' if args.no_build
                             else build_host(name='neo98-host-opengl', opengl=True))
    drive = plain_fixture.drive_for(out)
    plain_fixture.build('metal_fixture.c', drive / 'METAL.EXE')
    lines, log = plain_fixture.run(out, binary, drive, r'C:\METAL.EXE', r'C:\METAL.TXT', seconds=60, desktop='800x600')
    return compare('METAL', lines, EXPECTED, log)


if __name__ == '__main__':
    raise SystemExit(main())
