#!/usr/bin/env python3
"""The programs of the Command Prompt are Microsoft's, not Wine's: the files in
the prefix's system folders, and the DllOverrides that make Wine start them.

    tests/microsoft_commands.py xp|win7 [PREFIX]   (skipped without a prefix)
"""
from pathlib import Path
import re
import sys

BOTH = ('arp attrib cacls chcp.com cscript expand extrac32 fc find findstr fsutil hostname ipconfig lodctr makecab '
        'mode.com more.com net net1 netsh netstat ping reg regini runas sc schtasks sdbinst secedit shutdown sort '
        'subst systeminfo taskkill tasklist tree.com unlodctr xcopy').split()
WIN7 = 'certutil icacls robocopy setx timeout where whoami'.split()
WIN7_64 = ['klist', 'pnputil']
NOT_IN_WINE = ['mode.com', 'more.com', 'net1.exe', 'tree.com']  # these need no override

if len(sys.argv) < 3:
    print('SKIP: give the version and the prefix')
    sys.exit(0)
version, prefix = sys.argv[1], Path(sys.argv[2])
windows = next(path for path in (prefix / 'drive_c').iterdir() if path.name.lower() == 'windows')
# The overrides that hold for every program.
overrides, section = set(), ''
for line in (prefix / 'user.reg').read_text(errors='replace').splitlines():
    if line.startswith('['):
        section = line[1:line.rindex(']')]
    elif section == r'Software\\Wine\\DllOverrides' and (match := re.match(r'"([^"]+)"="native', line)):
        overrides.add(match[1].lower())

failed = 0
for program in BOTH + (WIN7 + WIN7_64 if version == 'win7' else []):
    name = program if '.' in program else program + '.exe'
    problems = [] if name in overrides or name in NOT_IN_WINE else ['no native override']
    for folder in ['system32'] if program in WIN7_64 else ['system32', 'syswow64']:
        path = next((file for file in (windows / folder).iterdir() if file.name.lower() == name), None)
        if not path:
            problems.append(f'not in {folder}')
        elif path.read_bytes()[0x40:].startswith((b'Wine builtin DLL', b'Wine placeholder DLL')):
            problems.append(f"Wine's in {folder}")
    if problems:
        failed = 1
        print(f'FAIL {name}: {", ".join(problems)}')
print('FAIL' if failed else 'PASS')
sys.exit(failed)
