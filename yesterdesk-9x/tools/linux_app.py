#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build build/Neo98.AppDir, the program folder of the package (tools/package.py of the repository), without original Windows files."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from native_app import ROOT, build_host, build_fast
from build_dosbox_pure import core_dylib
from included_soundfont import install as install_soundfont

SETUP_FILES = ('linux_setup.py', 'setup_win98.py', 'direct_setup.py', 'win98_import.py', 'win98_c.py', 'win98_folder.py', 'win98_short_names.py',
               'win98_time_zone.py', 'win98_glide_driver.py', 'win98_first_boot.py', 'win98_cabs.py', 'win98_iso.py', 'win98_source.py',
               'import_registry.py', 'provenance.py', 'win98_isos.json')
LAUNCHER = r'''#!/bin/sh
set -eu
neo98_bundle=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
export NEO98_APP_MODE=1
export NEO98_DOSBOX_CORE="$neo98_bundle/usr/lib/neo98/libdosbox-pure.so"
export NEO98_SETUP_SCRIPT="$neo98_bundle/usr/share/neo98/setup/tools/linux_setup.py"
if [ "${1-}" = --open ]; then
    shift
    if [ "$#" -gt 0 ]; then
        exec "$neo98_bundle/usr/bin/neo98-host" --open-host "$1"
    fi
fi
if [ "${1-}" = --cli ]; then
    shift
    neo98_config=${NEO98_SETTINGS_DIR:-${XDG_CONFIG_HOME:-$HOME/.config}/neo98}
    if [ -z "${NEO98_WIN98_ROOT-}" ] && [ -r "$neo98_config/machine-path" ]; then
        IFS= read -r NEO98_WIN98_ROOT < "$neo98_config/machine-path" || true
        export NEO98_WIN98_ROOT
    fi
    exec "$neo98_bundle/usr/bin/neo98-cli" "$@"
fi
exec "$neo98_bundle/usr/bin/neo98-host" "$@"
'''
# Libraries every desktop Linux provides. Bundling them would tie the package to
# the build machine's graphics stack (libstdc++ and the Mesa drivers, for one).
DESKTOP_LIBRARIES = (
    'linux-vdso', 'ld-linux', 'libc.so', 'libm.so', 'libdl.so', 'libpthread.so', 'librt.so', 'libresolv.so',
    'libutil.so', 'libstdc++', 'libgcc_s', 'libatomic', 'libgtk-3', 'libgdk', 'libatk', 'libatspi', 'libcairo',
    'libpango', 'libharfbuzz', 'libfontconfig', 'libfreetype', 'libglib-2', 'libgobject', 'libgio', 'libgmodule',
    'libX', 'libxcb', 'libxkbcommon', 'libwayland', 'libdbus', 'libsystemd', 'libGL', 'libEGL', 'libOpenGL',
    'libdrm', 'libgbm', 'libasound', 'libpulse', 'libepoxy', 'libfribidi', 'libthai', 'libdatrie',
    'libgraphite2', 'libpng16', 'libz.so', 'libexpat', 'libffi', 'libpcre2', 'libmount', 'libblkid',
    'libselinux', 'libbrotli', 'libbz2', 'liblcms2', 'libpixman', 'libglycin', 'libseccomp', 'libuuid',
    'libudev', 'libinput', 'libgudev', 'libevdev', 'libmtdev', 'libwacom', 'libmvec')


def bundle_libraries(binaries, libraries):
    """Copy what the programs link beyond the desktop (SDL 2, for one) into
    usr/lib/neo98 and let them find it there."""
    pending, done = list(binaries), set()
    while pending:
        binary = pending.pop()
        if binary in done: continue
        done.add(binary)
        listing = subprocess.run(['ldd', str(binary)], capture_output=True, text=True).stdout
        located = {}
        for line in listing.splitlines():
            name, arrow, location = line.strip().partition(' => ')
            if arrow: located[name] = location.split(' (')[0].strip()
        # Only what this file names itself: what a desktop library needs comes
        # with the desktop.
        needed = subprocess.run(['patchelf', '--print-needed', str(binary)], capture_output=True, text=True,
                                check=True).stdout.split()
        for name in needed:
            if name.startswith(DESKTOP_LIBRARIES): continue
            location = located.get(name, 'not found')
            if location == 'not found': raise RuntimeError(f'{binary.name}: {name} not found')
            target = libraries / name
            if not target.exists():
                shutil.copy2(Path(location).resolve(), target); target.chmod(0o755)
                pending.append(target)
    for binary in done:
        rpath = '$ORIGIN' if binary.parent == libraries else '$ORIGIN/../lib/neo98'
        subprocess.run(['patchelf', '--set-rpath', rpath, str(binary)], check=True)


def package(no_build=False):
    if not no_build:
        build_host(opengl=os.environ.get('NEO98_WITH_OPENGL', '1') == '1')
        build_fast('neo98_cli.cpp', 'neo98-cli')
    from check_release_embedded import check_dependencies
    for name in ('neo98-host', 'neo98-cli'):
        binary = ROOT / 'build/native-app' / name
        if b'uc_open' in binary.read_bytes():
            # It is only for ARM64.
            raise RuntimeError(f'{name} contains Unicorn; the Linux package must not')
        import json
        dependencies = Path(str(binary) + '.dependencies.json')
        problems = check_dependencies(json.loads(dependencies.read_text()))
        if problems: raise RuntimeError('\n'.join(problems))
    out = ROOT / 'build/Neo98.AppDir'
    staging = ROOT / f'build/.NEO98.AppDir-{os.getpid()}'
    if staging.exists(): shutil.rmtree(staging)
    binaries = staging / 'usr/bin'; libraries = staging / 'usr/lib/neo98'
    scripts = staging / 'usr/share/neo98/setup/tools'
    for folder in (binaries, libraries, scripts): folder.mkdir(parents=True)
    for name in ('neo98-host', 'neo98-cli'):
        shutil.copy2(ROOT / 'build/native-app' / name, binaries / name)
        subprocess.run(['strip', '--strip-unneeded', str(binaries / name)], check=True)
    shutil.copy2(core_dylib(), libraries / 'libdosbox-pure.so')
    bundle_libraries([binaries / 'neo98-host', binaries / 'neo98-cli',
                      libraries / 'libdosbox-pure.so'], libraries)

    for name in SETUP_FILES: shutil.copy2(ROOT / 'tools' / name, scripts / name)
    shutil.copytree(ROOT / 'tools/direct_setup', scripts / 'direct_setup', ignore=shutil.ignore_patterns('__pycache__'))
    for name in ('NEO98HW.EXE', 'NEO98CAP.DRV', 'NEO98FF.DLL', 'CAMERA.EXE', 'CAMERA.LNK', 'LINUX.EXE', 'YDESKU.DLL', 'YDESKL.DLL'):
        shutil.copy2(ROOT / 'build/host-devices' / name, staging / 'usr/share/neo98' / name)
    # The desktop session (docs/DESKTOP-SESSION.md).
    shutil.copytree(ROOT / 'tools/yesterdesk', staging / 'usr/share/yesterdesk')
    shutil.copy2(ROOT.parent / 'yesterdesk-shared/automation/yesterdesk-mcp', staging / 'usr/share/yesterdesk')
    shutil.copy2(ROOT.parent / 'yesterdesk-shared/look/gtk.css', staging / 'usr/share/yesterdesk')
    shutil.copytree(ROOT.parent / 'yesterdesk-shared/windows-update', staging / 'usr/share/yesterdesk/windows-update', ignore=shutil.ignore_patterns('*.cab', '*.c', '*.md'))
    shutil.copytree(ROOT.parent / 'yesterdesk-shared/portal', staging / 'usr/share/yesterdesk/portal', ignore=shutil.ignore_patterns('*.[ch]', '*.py', 'gtk_module.sh'))
    install_soundfont(staging / 'usr/share/neo98')
    launcher = staging / 'AppRun'; launcher.write_text(LAUNCHER); launcher.chmod(0o755)
    shutil.copy2(ROOT.parent / 'COPYING', staging / 'COPYING')
    shutil.copy2(ROOT.parent / 'THIRD_PARTY.md', staging / 'THIRD_PARTY.md')
    shutil.copytree(ROOT.parent / 'LICENSES', staging / 'LICENSES')
    shutil.copy2(ROOT / 'third_party/dosbox-pure/LICENSE', staging / 'DOSBox-Pure-LICENSE')
    if out.exists(): shutil.rmtree(out)
    staging.rename(out)
    print(f'Linux app: {out}')
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--no-build', action='store_true')
    args = parser.parse_args()
    package(args.no_build)
    return 0

if __name__ == '__main__': raise SystemExit(main())
