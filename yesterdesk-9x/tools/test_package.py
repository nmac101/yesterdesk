#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What the package holds."""
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

import linux_app


class PackageTest(unittest.TestCase):
    def test_app_folder(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / 'yesterdesk-9x'
            for name in linux_app.SETUP_FILES:
                path = root / 'tools' / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text('')
            for name in ('tools/direct_setup', 'tools/yesterdesk', '../LICENSES', '../yesterdesk-shared/windows-update', '../yesterdesk-shared/portal'):
                (root / name).mkdir(parents=True)
            for name in ('../COPYING', '../THIRD_PARTY.md', '../yesterdesk-shared/automation/yesterdesk-mcp', '../yesterdesk-shared/look/gtk.css',
                         'third_party/dosbox-pure/LICENSE', 'core.so'):
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text('')
            for name in ('NEO98HW.EXE', 'NEO98CAP.DRV', 'NEO98FF.DLL', 'CAMERA.EXE', 'CAMERA.LNK', 'LINUX.EXE', 'YDESKU.DLL', 'YDESKL.DLL'):
                path = root / 'build/host-devices' / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b'device')
            binaries = root / 'build/native-app'
            binaries.mkdir(parents=True)
            for name in ('neo98-host', 'neo98-cli'):
                (binaries / name).write_bytes(b'host')
                (binaries / (name + '.dependencies.json')).write_text('{}')

            with patch.object(linux_app, 'ROOT', root), \
                 patch.object(linux_app, 'core_dylib', return_value=root / 'core.so'), \
                 patch.object(linux_app, 'build_host') as host_build, \
                 patch.object(linux_app, 'build_fast'), \
                 patch.object(linux_app, 'install_soundfont') as soundfont, \
                 patch.object(linux_app.subprocess, 'run'), \
                 patch('check_release_embedded.check_dependencies', return_value=[]):
                out = linux_app.package()
                host_build.assert_called_once()
                soundfont.assert_called_once()
                self.assertTrue((out / 'usr/bin/neo98-host').is_file())


if __name__ == '__main__':
    unittest.main()
