#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Makes the packages in build/, for Debian 13 and Ubuntu 24.04 or later.

    python3 tools/package.py [9x] [nt] [login]

9x  Windows 98 as the desktop. First: python3 yesterdesk-9x/neo98.py app --target linux-x64
nt  Windows 2000, XP, 7 and ReactOS as desktops.
login  Their login screen. Both others need it, and neither needs the other."""
from pathlib import Path
import shutil, subprocess, sys, tempfile

ROOT = Path(__file__).resolve().parents[1]
PART_9X, PART_NT, LOGIN = ROOT / 'yesterdesk-9x', ROOT / 'yesterdesk-nt', ROOT / 'yesterdesk-shared/login'
sys.path.insert(0, str(PART_9X / 'tools'))
import yesterdesk_qt_style

DEPENDS = ('libc6 (>= 2.38)', 'libstdc++6 (>= 13.2)', 'libgtk-3-0t64', 'libx11-6', 'libxext6', 'libxrandr2',
           'libxcursor1', 'libxi6', 'libxfixes3', 'libxss1', 'libxtst6', 'libxcomposite1', 'libxdamage1', 'libpulse0', 'libasound2t64', 'libgl1', 'libudev1', 'libxkbcommon0', 'zlib1g',
           'dbus-daemon', 'dbus-user-session', 'x11-xserver-utils', 'xauth', 'libpam-runtime', 'python3')
DEPENDS_9X = ('libx11-xcb1',)
# Its Wine, its window manager and what makes its files.
DEPENDS_NT = ('libsdl2-2.0-0', 'libfreetype6', 'libfontconfig1', 'libgnutls30t64', 'libunwind8', 'libxrender1', 'libxinerama1', 'libegl1', 'libcups2t64', 'libdbus-1-3',
              'libxcb-composite0', 'libxcb-damage0', 'libxcb-shape0', 'libxcb-xtest0', 'libxcb-randr0', 'libxcb-present0', 'libxcb-render0', 'libxcb-xfixes0', 'librsvg2-common',
              'xvfb', 'x11-xkb-utils', 'xinput', 'xterm', 'cabextract', '7zip', 'curl', 'ca-certificates', 'locales')
RECOMMENDS = ('udisks2', 'libglib2.0-bin', 'xserver-xorg', 'xserver-xephyr', 'xdg-desktop-portal', 'xdg-desktop-portal-gtk', 'pipewire',
              'lightdm | x-display-manager', 'polkitd', 'pkexec', 'libgl1-mesa-dri', 'libcanberra-gtk3-module', 'libcanberra-pulse')
DEPENDS_LOGIN = ('libc6 (>= 2.38)', 'libstdc++6 (>= 13.2)', 'libgtk-3-0t64', 'libgdk-pixbuf-2.0-0', 'libsdl2-2.0-0', 'libcairo2', 'libx11-6', 'libxcursor1', 'libxrandr2', 'x11-xserver-utils', 'xauth', 'libpam-runtime', 'python3')
# What Setup needs to install Windows from an ISO.
RECOMMENDS_9X = ('nasm', 'cabextract', 'alsa-utils', 'desktop-file-utils')
# Sound and film formats, network drives, printers, and the look of GTK 2 programs.
RECOMMENDS_NT = ('gstreamer1.0-plugins-base', 'gstreamer1.0-plugins-good', 'gstreamer1.0-plugins-ugly', 'gstreamer1.0-libav', 'gvfs-backends', 'gvfs-fuse', 'cups-client', 'gtk2-engines-pixbuf')
# Wi-Fi and Bluetooth in the tray (not every computer has them, and NetworkManager
# is a decision about its network), and what yesterdesk-mcp needs.
SUGGESTS = ('network-manager-gnome', 'blueman', 'python3-gi', 'gir1.2-atspi-2.0', 'at-spi2-core')
UDEV = '''if command -v udevadm >/dev/null && [ -d /run/udev ]; then
    ! command -v systemd-hwdb >/dev/null || systemd-hwdb update || true
    udevadm control --reload || true
    udevadm trigger --sysname-match='event*' || true
    udevadm trigger --subsystem-match=tty || true
fi
'''

# The login screen (yesterdesk-shared/login/LOGIN-SCREEN.md) comes with the others, but only
# yesterdesk-dm --enable puts it in the place of the one that the computer has.
SCRIPTS_LOGIN = {
    'postinst': '''systemd-sysusers yesterdesk-dm.conf
# The session that LightDM remembers of each user, from when this was Memphix.
(cd /var/lib/AccountsService/users && sed -i 's/^\\(X\\?Session=\\)memphix/\\1yesterdesk/' *) 2>/dev/null || true
[ ! -d /run/systemd/system ] || systemctl daemon-reload || true
''',
    'prerm': '''[ "$1" != remove ] || /usr/sbin/yesterdesk-dm --disable
''',
    'postrm': '''[ ! -d /run/systemd/system ] || systemctl daemon-reload || true
[ "$1" != purge ] || rm -rf /var/lib/yesterdesk-dm
''',
}
SCRIPTS_9X = {'postinst': UDEV, 'postrm': UDEV}
# The shells of English discs need this locale.
SCRIPTS_NT = {'postrm': UDEV, 'postinst': UDEV + '''locale -a | grep -qix en_US.utf8 || localedef --no-archive -i en_US -f UTF-8 en_US.UTF-8 || true
'''}


def files_9x(root):
    bundle = PART_9X / 'build/Neo98.AppDir'
    if not (bundle / 'usr/share/yesterdesk/yesterdesk-session').is_file():
        raise SystemExit('Build the program first: python3 yesterdesk-9x/neo98.py app --target linux-x64')
    built = PART_9X / 'build/native-app/neo98-host'
    if built.is_file() and built.stat().st_mtime > (bundle / 'usr/bin/neo98-host').stat().st_mtime:
        raise SystemExit('The package is older than the program: python3 yesterdesk-9x/neo98.py app --target linux-x64')
    shutil.copytree(bundle, root / 'opt/yesterdesk', symlinks=True)
    share = root / 'opt/yesterdesk/usr/share/yesterdesk'
    if len(yesterdesk_qt_style.build(share / 'qt')) < 2:
        print('Without the style for each Qt: qtbase5-dev and qt6-base-dev are not both here')
    yesterdesk_qt_style.gtk(share / 'portal/gtk')
    yesterdesk_qt_style.cast(share / 'yesterdesk-cast')
    yesterdesk_qt_style.stop_screen(share / 'stop-screen')
    for source, target in (('usr/share/yesterdesk/yesterdesk.desktop', 'usr/share/xsessions/yesterdesk.desktop'),
                           *((f'usr/share/yesterdesk/applications/{file.name}', f'usr/share/applications/{file.name}')
                             for file in sorted((bundle / 'usr/share/yesterdesk/applications').iterdir())),
                           ('usr/share/yesterdesk/70-yesterdesk-speaker.rules', 'usr/lib/udev/rules.d/70-yesterdesk-speaker.rules'),
                           ('usr/share/yesterdesk/70-yesterdesk-serial.rules', 'usr/lib/udev/rules.d/70-yesterdesk-serial.rules'),
                           ('usr/share/yesterdesk/59-yesterdesk-keyboard.hwdb', 'usr/lib/udev/hwdb.d/59-yesterdesk-keyboard.hwdb'),
                           ('usr/share/yesterdesk/portal/yesterdesk.portal', 'usr/share/xdg-desktop-portal/portals/yesterdesk.portal'),
                           ('usr/share/yesterdesk/portal/yesterdesk-portals.conf', 'usr/share/xdg-desktop-portal/yesterdesk-portals.conf'),
                           ('THIRD_PARTY.md', 'usr/share/doc/yesterdesk-9x/copyright')):
        (root / target).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(bundle / source, root / target)
    (root / 'usr/bin').mkdir()
    (root / 'usr/bin/yesterdesk-window').symlink_to('/opt/yesterdesk/usr/share/yesterdesk/yesterdesk-window')


def files_login(root):
    top = root / 'opt/yesterdesk-login'
    top.mkdir(parents=True)
    shutil.copy2(LOGIN / 'yesterdesk-dm', top)
    subprocess.run([LOGIN / 'build.sh', top], check=True)
    for source, target in ((LOGIN / 'yesterdesk-dm.service', 'usr/lib/systemd/system/yesterdesk-dm.service'),
                           (LOGIN / 'yesterdesk-dm.sysusers', 'usr/lib/sysusers.d/yesterdesk-dm.conf'),
                           (LOGIN / 'yesterdesk-dm.pam', 'etc/pam.d/yesterdesk-dm'),
                           (LOGIN / 'yesterdesk-dm-guest.pam', 'etc/pam.d/yesterdesk-dm-guest'),
                           (LOGIN / 'yesterdesk-guest.rules', 'usr/share/polkit-1/rules.d/yesterdesk-guest.rules'),
                           (ROOT / 'THIRD_PARTY.md', 'usr/share/doc/yesterdesk-login/copyright')):
        (root / target).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, root / target)
    (root / 'usr/sbin').mkdir()
    (root / 'usr/sbin/yesterdesk-dm').symlink_to('/opt/yesterdesk-login/yesterdesk-dm')


def files_nt(root):
    top = root / 'opt/yesterdesk-nt'
    subprocess.run([PART_NT / 'package/build.sh', ROOT / 'build/wine', top], check=True)
    shutil.copy2(PART_9X / 'tools/yesterdesk/in-window', top / 'bin')
    for source, target in ((PART_NT / 'greeter/yesterdesk-nt-lock.pam', 'etc/pam.d/yesterdesk-nt-lock'),
                           # Under names of their own, as both packages can be there.
                           (PART_9X / 'tools/yesterdesk/70-yesterdesk-serial.rules', 'usr/lib/udev/rules.d/70-yesterdesk-nt-serial.rules'),
                           (PART_9X / 'tools/yesterdesk/59-yesterdesk-keyboard.hwdb', 'usr/lib/udev/hwdb.d/59-yesterdesk-nt-keyboard.hwdb'),
                           (ROOT / 'THIRD_PARTY.md', 'usr/share/doc/yesterdesk-nt/copyright')):
        (root / target).parent.mkdir(parents=True)
        shutil.copyfile(source, root / target)
    (root / 'usr/bin').mkdir()
    (root / 'usr/bin/yesterdesk-nt').symlink_to('/opt/yesterdesk-nt/bin/yesterdesk-nt')
    (root / 'usr/share/xsessions').mkdir()
    # Images of CDs and floppies, for Linux programs in these sessions.
    applications = root / 'usr/share/applications'
    applications.mkdir()
    disc = (PART_NT / 'package/yesterdesk-nt-disc.desktop').read_text()
    (applications / 'yesterdesk-nt-disc.desktop').write_text(disc)
    # The dialogs of Linux programs, apart from those of yesterdesk-9x (session/linux-environment).
    portals = root / 'usr/share/xdg-desktop-portal'
    (portals / 'portals').mkdir(parents=True)
    shutil.copyfile(PART_NT / 'package/yesterdesk-nt.portal', portals / 'portals/yesterdesk-nt.portal')
    shutil.copyfile(PART_NT / 'package/yesterdesk-nt-portals.conf', portals / 'yesterdesk-nt-portals.conf')
    types = disc.partition('MimeType=')[2].strip().strip(';').split(';')
    (applications / 'yesterdesk-nt-mimeapps.list').write_text(
        '[Default Applications]\n' + ''.join(f'{type}=yesterdesk-nt-disc.desktop\n' for type in types))
    for shell, title, desktop in (('win2k', 'Windows 2000', 'Windows2000-Shell'), ('xp', 'Windows XP', 'XP-Shell'),
                                  ('win7', 'Windows 7', 'Windows7-Shell'), ('reactos', 'ReactOS', 'ReactOS-Shell')):
        (root / f'usr/share/xsessions/yesterdesk-{shell}.desktop').write_text(
            f'[Desktop Entry]\nName={title}\nComment={title} as the desktop, for Windows and Linux programs\n'
            f'Exec=/usr/bin/yesterdesk-nt {shell}\nType=Application\nDesktopNames={desktop}\n')


PACKAGES = {
    '9x': (files_9x, DEPENDS + DEPENDS_9X + ('yesterdesk-login',), RECOMMENDS + RECOMMENDS_9X, SUGGESTS, SCRIPTS_9X,
           'Windows 98 as the X11 desktop, for Windows and Linux programs\n'
           ' A login session in which the real Windows 98 is the desktop, the taskbar and\n'
           ' the window manager. yesterdesk-nt has other versions of Windows.\n'),
    'nt': (files_nt, DEPENDS + DEPENDS_NT + ('yesterdesk-login',), RECOMMENDS + RECOMMENDS_NT, ('yesterdesk-9x', *SUGGESTS), SCRIPTS_NT,
           'Windows 2000, XP, 7 and ReactOS as the X11 desktop\n'
           ' Login sessions in which the real desktop of each is there for Windows and Linux\n'
           ' programs, on a patched Wine. Based on win4wine. yesterdesk-9x has Windows 98.\n'),
    'login': (files_login, DEPENDS_LOGIN, ('xserver-xorg',), ('yesterdesk-9x', 'yesterdesk-nt'), SCRIPTS_LOGIN,
              'Login screen of yesterdesk-9x and yesterdesk-nt\n'
              ' A display manager with the real logon of each Windows. It does nothing until\n'
              ' it is switched on with yesterdesk-dm --enable.\n'),
}


def make(part, version):
    files, depends, recommends, suggests, scripts, description = PACKAGES[part]
    out = ROOT / f'build/yesterdesk-{part}_{version}_amd64.deb'
    out.parent.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as name:
        root = Path(name) / 'root'
        root.mkdir()
        files(root)
        subprocess.run(['chmod', '-R', 'u=rwX,go=rX', str(root)], check=True)
        size = sum(file.lstat().st_size for file in root.rglob('*') if not file.is_dir()) // 1024
        settings = ''.join(f'/{file.relative_to(root)}\n' for file in sorted((root / 'etc').rglob('*')) if file.is_file())
        control = root / 'DEBIAN'
        control.mkdir(mode=0o755)
        # Until January 2027 both were one package, yesterdesk and before that memphix, and then the login screen was in yesterdesk-9x.
        taken = ', yesterdesk-9x (<< 0.2.42+yesterdesk355)' if part == 'login' else ''
        (control / 'control').write_text(
            f'Package: yesterdesk-{part}\nVersion: {version}\nArchitecture: amd64\nConflicts: yesterdesk, memphix\nReplaces: yesterdesk, memphix{taken}\n{"Breaks: " + taken[2:] + chr(10) if taken else ""}'
            f'Section: x11\nPriority: optional\nMaintainer: nmac101 <34165961+nmac101@users.noreply.github.com>\nInstalled-Size: {size}\n'
            f'Depends: {", ".join(depends)}\nRecommends: {", ".join(recommends)}\nSuggests: {", ".join(suggests)}\n'
            f'Homepage: https://github.com/nmac101/yesterdesk\nDescription: {description}'
            ' Contains no Windows files: Setup asks for your own CD image.\n')
        (control / 'conffiles').write_text(settings)
        for script, text in scripts.items():
            (control / script).write_text('#!/bin/sh\nset -e\n' + text)
            (control / script).chmod(0o755)
        subprocess.run(['dpkg-deb', '--root-owner-group', '--build', str(root), str(out)], check=True)
    print(f'Package: {out}')


def main():
    parts = sys.argv[1:] or list(PACKAGES)
    if not set(parts) <= set(PACKAGES):
        raise SystemExit(__doc__)
    tag, commits, commit = subprocess.check_output(
        ['git', '-c', 'safe.directory=*', 'describe', '--tags', '--long', '--match', 'v*'], cwd=ROOT, text=True).strip().rsplit('-', 2)
    for part in parts:
        make(part, f'{tag[1:]}+yesterdesk{commits}.{commit}')


if __name__ == '__main__':
    main()
