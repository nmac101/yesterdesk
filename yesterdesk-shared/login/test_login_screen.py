#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Installs the packages in containers with systemd and real accounts, and
logs in through each logon of Windows 98 (LOGIN-SCREEN.md). Needs podman and a
folder with Windows98 and Windows98.registry, which is only read. Its folder nt, if there is
one, is a home folder in which yesterdesk-nt has installed Windows XP and 7:
  python3 yesterdesk-shared/login/test_login_screen.py FOLDER [CASE...]"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import ctypes, os, pwd, subprocess, sys, time

ROOT = Path(__file__).resolve().parents[2]
IMAGE = 'localhost/yesterdesk-login-test'
CONTAINERFILE = '''FROM debian:trixie
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
 systemd systemd-sysv libpam-systemd dbus dbus-user-session dbus-daemon xvfb xauth xdotool xterm lightdm procps python3 cabextract sudo imagemagick libglib2.0-bin \
 libgtk-3-0t64 libxss1 libxcursor1 libxi6 libxcomposite1 libxdamage1 libxtst6 libx11-xcb1 libxrandr2 libxfixes3 libpulse0 libasound2t64 libgl1 libgl1-mesa-dri \
 libsdl2-2.0-0 libudev1 libxkbcommon0 zlib1g x11-common x11-xkb-utils x11-xserver-utils xkb-data
RUN useradd -m -s /bin/bash tester && echo 'tester:a pass "word"' | chpasswd && useradd -m -s /bin/bash second && echo second:two | chpasswd
'''
PASSWORD = 'a pass "word"'
WINDOWS, FAMILY, NETWORK = 'Welcome to Windows', 'Enter Password', 'Enter Network Password'


def run(*words, **options):
    return subprocess.run(words, capture_output=True, text=True, **options).stdout.strip()


# --- In the container, as root ---
def wait(what, found, seconds=25):
    end = time.monotonic() + seconds
    while not (result := found()):
        assert time.monotonic() < end, f'no {what}\n{log()[-2500:]}'
        time.sleep(.1)
    return result


def log():
    return run('journalctl', '-u', 'yesterdesk-dm', '--no-pager', '-o', 'cat')


def window(title):
    wait(title, lambda: run('xdotool', 'search', '--onlyvisible', '--name', f'^{title}$'))
    time.sleep(.7)  # until it takes keys


def keys(*names):
    for name in names:
        run('xdotool', 'key', name)
        time.sleep(.1)


def password(text, *then):
    keys('ctrl+a', 'BackSpace')
    run('xdotool', 'type', '--delay', '30', text)
    keys('Return', *then)


def inside(user, seconds=15):
    return wait(f'session of {user}', lambda: run('pgrep', '-u', user, '-f', '^xterm -T'), seconds)


def outside():
    time.sleep(1.5)
    for user in ('tester', 'second', 'guest'):
        assert not run('pgrep', '-u', user, '-f', '^xterm -T'), f'{user} got in'
    # Wine has a program of this name for the screen itself: explorer.exe /desktop.
    assert all('/desktop' in line for line in run('pgrep', '-ia', 'explorer').splitlines()), 'the desktop runs at the login screen'


def leave(user):
    run('pkill', '-u', user, '-f', '^xterm -T')


def watch_pointer(until):
    """The X that a server has by itself never shows. Of a pointer whose program has
    ended, as the hourglass of the login screen, the server tells nothing."""
    class Image(ctypes.Structure):
        _fields_ = [('place', ctypes.c_short * 2), ('size', ctypes.c_ushort * 2)]
    x11, fixes = ctypes.CDLL('libX11.so.6'), ctypes.CDLL('libXfixes.so.3')
    x11.XOpenDisplay.restype, fixes.XFixesGetCursorImage.restype = ctypes.c_void_p, ctypes.POINTER(Image)
    display = ctypes.c_void_p(x11.XOpenDisplay(None))
    x11.XFree.argtypes = [ctypes.c_void_p]
    event, error = ctypes.c_int(), ctypes.c_int()
    fixes.XFixesQueryExtension(display, ctypes.byref(event), ctypes.byref(error))
    end, seen = time.monotonic() + 15, set()
    while not until():
        assert time.monotonic() < end
        for _ in range(10):
            image = fixes.XFixesGetCursorImage(display)
            if image:
                seen.add(tuple(image.contents.size))
                x11.XFree(image)
            time.sleep(.01)
    x11.XCloseDisplay(display)
    assert (32, 32) in seen and (16, 16) not in seen, f'pointers on the way to the session: {seen}'


def setting(value):
    folder = Path('/home/tester/.config/yesterdesk')
    folder.mkdir(parents=True, exist_ok=True)
    (folder / 'logon').write_text(value)
    run('chown', '-R', 'tester:', '/home/tester/.config')


def begin(value='', session='xterm -T session'):
    if session:
        Path('/usr/share/xsessions/yesterdesk.desktop').write_text(f'[Desktop Entry]\nName=Yesterdesk\nExec={session}\nDesktopNames=Yesterdesk\n')
    Path('/usr/share/xsessions/other.desktop').write_text('[Desktop Entry]\nName=Other\nExec=xterm -T other\n')
    setting(value)
    Path('/var/lib/yesterdesk-dm').mkdir(exist_ok=True)
    Path('/var/lib/yesterdesk-dm/last').write_text('tester')
    print(run('yesterdesk-dm', '--enable', env={**os.environ, 'SUDO_USER': 'tester'}))
    if session:
        Path('/var/lib/yesterdesk-dm/guest').mkdir()  # only case_guest looks at it
    drop = Path('/etc/systemd/system/yesterdesk-dm.service.d')
    drop.mkdir(parents=True)
    (drop / 'test.conf').write_text('[Service]\nExecStart=\nExecStart=/usr/sbin/yesterdesk-dm --server "Xvfb -screen 0 1024x768x24"\n')
    run('systemctl', 'daemon-reload')
    run('systemctl', 'start', 'yesterdesk-dm')
    os.environ.update(DISPLAY=':0', XAUTHORITY='/run/yesterdesk-dm/server')


def case_windows():
    begin()
    window(WINDOWS)
    password(PASSWORD.upper())
    time.sleep(2.5)
    outside()
    keys('Return')  # "The Windows password you typed is incorrect."
    window(WINDOWS)
    run('xsetroot', '-name', 'the same server')
    run('xdotool', 'mousemove', '1000', '700')
    password(PASSWORD)
    watch_pointer(lambda: run('pgrep', '-u', 'tester', '-f', '^xterm -T'))
    inside('tester')
    # A reset blanks the monitor and forgets what the programs before the session have set.
    assert run('xdotool', 'search', '--maxdepth', '0', '--name', '^the same server$'), 'the X server was reset on the way to the session'
    leave('tester')
    window(WINDOWS)
    keys('Escape')  # Cancel is for guests
    inside('guest')
    leave('guest')
    window(WINDOWS)
    keys('shift+Tab', 'ctrl+a')
    run('xdotool', 'type', 'sekond')
    keys('Tab')
    password('two')
    time.sleep(4)  # PAM takes its time to refuse
    keys('Return')
    window(WINDOWS)
    keys('shift+Tab', 'ctrl+a')
    run('xdotool', 'type', 'second')  # and the password as it was
    keys('Return')
    inside('second')
    assert Path('/var/lib/yesterdesk-dm/last').read_text() == 'second'
    assert ' second ' in run('loginctl', 'list-sessions'), 'no session for systemd'
    assert PASSWORD not in log() and PASSWORD.upper() not in log(), 'a password is in the journal'


def case_family():
    begin('Microsoft Family Logon')
    window(FAMILY)
    run('setxkbmap', 'pt')  # where the quotes of the password are on another key than in the US
    password('wrong')
    keys('Return')
    password(PASSWORD)  # typed ahead, while PAM still thinks about the wrong one
    inside('tester')
    leave('tester')
    window(FAMILY)
    keys('Escape')
    inside('guest')
    leave('guest')
    window(FAMILY)


def case_network():
    begin('Microsoft Network')
    window(NETWORK)
    password(PASSWORD)
    inside('tester')
    leave('tester')
    window(NETWORK)
    password('wrong')
    window(WINDOWS)  # as in Windows, when the network password is not that of Windows
    outside()
    password(PASSWORD)
    inside('tester')
    leave('tester')
    window(NETWORK)
    keys('Escape')
    inside('guest')
    leave('guest')
    window(NETWORK)


def case_session():
    """The real session, and Control Panel > Network > Primary Network Logon in it."""
    setting('')
    Path('/home/tester/.config/neo98').mkdir()
    Path('/home/tester/.config/neo98/machine-path').write_text('/home/tester/.yesterdesk/Windows98')
    begin(session='')
    window(WINDOWS)
    password(PASSWORD)
    wait('desktop', lambda: Path('/home/tester/.config/yesterdesk/logon').read_text() == '\n' and run('pgrep', '-u', 'tester', '-x', 'neo98-host'), 30)
    environment = next(Path(f'/proc/{pid}/environ').read_text().split('\0') for pid in run('pgrep', '-u', 'tester', '-x', 'neo98-host').split())
    assert 'XDG_CURRENT_DESKTOP=Yesterdesk' in environment and not any('YESTERDESK_LOGON' in line for line in environment)
    drive = Path('/home/tester/.yesterdesk/Windows98')
    (drive / 'LOGON.REG').write_text('REGEDIT4\r\n\r\n[HKEY_LOCAL_MACHINE\\Network\\Logon]\r\n"PrimaryProvider"="Microsoft Family Logon"\r\n\r\n')
    os.environ['XAUTHORITY'] = '/home/tester/.Xauthority'
    for _ in range(30):  # until there is a taskbar to answer
        keys('super+r')
        time.sleep(1)
        if run('xdotool', 'search', '--onlyvisible', '--name', '^Run$'):
            break
    for _ in range(15):  # Windows' own welcome takes the focus once, when it comes
        if run('xdotool', 'search', '--onlyvisible', '--name', '^Welcome to Windows 98$'):
            break
        time.sleep(1)
    keys('Escape', 'super+r')
    window('Run')
    run('xdotool', 'type', '--delay', '30', 'regedit /s C:\\LOGON.REG')
    keys('Return')
    time.sleep(3)
    run('pkill', '-TERM', '-u', 'tester', '-x', 'neo98-host')
    os.environ['XAUTHORITY'] = '/run/yesterdesk-dm/server'
    wait('setting', lambda: 'Family' in Path('/home/tester/.config/yesterdesk/logon').read_text())
    window(FAMILY)


def case_computer():
    """Accounts that may not log in, another desktop, and the way back to LightDM."""
    link, chosen = Path('/etc/systemd/system/display-manager.service'), Path('/etc/X11/default-display-manager')
    before = os.readlink(link), chosen.read_text()
    assert 'lightdm' in before[0], 'installing the package changed the login screen'
    begin()
    assert 'yesterdesk-dm' in os.readlink(link) and 'yesterdesk-dm' in chosen.read_text()
    window(WINDOWS)
    run('chage', '-E', '0', 'tester')
    password(PASSWORD)
    outside()
    keys('Return')
    run('chage', '-E', '-1', 'tester')
    window(WINDOWS)
    Path('/home/tester/.dmrc').write_text('[Desktop]\nSession=other\n')
    password(PASSWORD)
    assert 'other' in Path(f'/proc/{inside("tester")}/cmdline').read_text()
    assert not run('pgrep', '-r', 'R,S,D', '-u', 'yesterdesk-dm'), 'the login screen still runs in the session'
    assert not Path('/run/yesterdesk-dm/drive').is_mount()
    leave('tester')
    window(WINDOWS)
    run('pkill', '-KILL', '-u', 'yesterdesk-dm', '-x', 'neo98-host')  # a crash
    time.sleep(1)
    window(WINDOWS)
    run('systemctl', 'stop', 'yesterdesk-dm')
    assert not run('pgrep', '-u', 'yesterdesk-dm') and not run('pgrep', '-x', 'Xvfb') and not Path('/run/yesterdesk-dm/drive').is_mount()
    kept = Path('/var/lib/yesterdesk-dm/kept')
    assert kept.stat().st_mode & 0o77 == 0 and kept.stat().st_uid == 0, 'others can reach the Windows that sees passwords'
    run('dpkg', '--force-depends', '--purge', 'yesterdesk-login')
    assert (os.readlink(link), chosen.read_text()) == before, 'LightDM is not back'
    assert not Path('/var/lib/yesterdesk-dm').exists()


def dock(*names):
    """Opens the Dock, and chooses with the keyboard."""
    keys('super')
    wait('Dock', lambda: run('xdotool', 'search', '--onlyvisible', '--name', '^Yesterdesk Dock$'))
    time.sleep(.4)
    keys(*names)


def screen(name, seconds=25):
    """Waits until the logon of this system is there."""
    wait(name, lambda: run('pgrep', '-u', 'yesterdesk-dm', '-f', name), seconds)
    time.sleep(2)


def case_dock():
    """All of them in one login screen: the Dock, Ctrl+Tab, an installation, and another desktop."""
    begin()
    for name in ('xp', 'win7', 'win2k', 'reactos'):
        Path(f'/usr/share/xsessions/yesterdesk-{name}.desktop').write_text(f'[Desktop Entry]\nName={name}\nExec=xterm -T {name}\n')
    window(WINDOWS)
    session = lambda user='tester': Path(f'/proc/{inside(user)}/cmdline').read_text().split('\0')[2]
    keys('super')
    time.sleep(1)
    run('import', '-window', 'root', '/tmp/dock-98.png')
    assert Path('/var/lib/yesterdesk-dm/logo.gif').stat().st_mode & 0o7777 == 0o640
    keys('super')  # away again, and the logon below has the keyboard
    time.sleep(.5)
    password(PASSWORD)
    assert session() == 'session'
    leave('tester')
    window(WINDOWS)
    if Path('/windows/nt').is_dir():
        keys('ctrl+Tab')
        screen('logonui.exe')  # Microsoft's, in Wine
        run('import', '-window', 'root', '/tmp/dock-xp.png')
        dock('Right', 'Right', 'Right', 'Return')  # Windows 98, XP, 7
        screen('LogonUI.exe')  # Microsoft's of Windows 7
        keys('super')
        time.sleep(1)
        run('import', '-window', 'root', '/tmp/dock-7.png')
        keys('Escape')
        time.sleep(.5)
        Path('/home/tester/.dmrc').write_text('[Desktop]\nSession=other\n')
        # The tiles are in the order of the names; the first is chosen.
        keys('Return')
        time.sleep(.7)
        run('xdotool', 'type', '--delay', '30', 'wrong')
        keys('Return')
        time.sleep(4)
        outside()
        keys('Return')
        time.sleep(.7)
        who = 'second'
        run('import', '-window', 'root', '/tmp/dock-7b.png')
        run('xdotool', 'type', '--delay', '30', 'two')
        keys('Return')
        assert session(who) == 'win7'
        leave(who)
        screen('LogonUI.exe')  # the one that was used last
        assert Path('/var/lib/yesterdesk-dm/system').read_text() == 'win7'
        for file in Path('/var/lib/yesterdesk-dm/screens').rglob('*'):
            assert not file.stat().st_uid and not file.stat().st_mode & 0o7, f'{file} can be read or changed by others'
    # What is not installed is in the folder at the end.
    dock('Left', 'Return', 'Left', 'Return')
    screen('^/opt/yesterdesk-login/setup-logon ReactOS')
    keys(*['BackSpace'] * 6)  # who logged in last
    run('xdotool', 'type', '--delay', '30', 'tester')
    run('import', '-window', 'root', '/tmp/dock-setup.png')
    keys('Return')
    run('xdotool', 'type', 'wrong')
    keys('Return')
    time.sleep(4)
    outside()
    run('xdotool', 'type', '--delay', '30', PASSWORD)
    keys('Return')
    assert session() == 'reactos'
    leave('tester')
    keys('ctrl+Tab')
    dock('Left', 'Return', 'Left', 'Return')
    screen('^/opt/yesterdesk-login/setup-logon ReactOS')
    keys('F3', 'F3')  # leave Setup: back to where it was
    wait('a logon', lambda: not run('pgrep', '-f', '^/opt/yesterdesk-login/setup-logon'))


def case_xp():
    """Microsoft's LogonUI.exe and "Turn off computer", with the passwords of Linux."""
    def click(x, y, picture):
        run('xdotool', 'mousemove', str(x), str(y), 'sleep', '.2', 'click', '1')
        time.sleep(1.5)
        run('import', '-window', 'root', f'/tmp/xp-{picture}.png')

    Path('/usr/share/xsessions/yesterdesk-xp.desktop').write_text('[Desktop Entry]\nName=XP\nExec=xterm -T xp\n')
    Path('/var/lib/AccountsService/icons').mkdir(parents=True)
    run('convert', '-size', '96x96', 'xc:#20c040', 'PNG24:/var/lib/AccountsService/icons/tester')
    run('usermod', '-c', 'Tester Example,,,', 'tester')
    begin()
    window(WINDOWS)
    keys('ctrl+Tab')
    began = time.monotonic()
    wait('LogonUI', lambda: run('xdotool', 'search', '--onlyvisible', '--class', 'logonui.exe'))
    print(f'the desktop of XP is there after {time.monotonic() - began:.1f} s')
    time.sleep(3)
    click(36, 706, 'off')
    process = run('pgrep', '-u', 'yesterdesk-dm', '-f', 'logonui.exe')
    keys('Escape')
    time.sleep(1)
    click(573, 412, 'user')  # the second in the order of the names
    run('xdotool', 'type', '--delay', '60', 'wrong')
    keys('Return')
    time.sleep(4)
    run('import', '-window', 'root', '/tmp/xp-wrong.png')
    outside()
    assert process == run('pgrep', '-u', 'yesterdesk-dm', '-f', 'logonui.exe'), 'LogonUI has ended'
    password(PASSWORD)
    assert 'xp' in Path(f'/proc/{inside("tester")}/cmdline').read_text()
    assert not run('pgrep', '-r', 'R,S,D', '-u', 'yesterdesk-dm') and not Path('/run/yesterdesk-dm/drive').is_mount()
    leave('tester')
    screen('logonui.exe')  # the one that was used last
    run('pkill', '-KILL', '-u', 'yesterdesk-dm', '-f', 'logonui.exe')  # a crash: the drawn one comes
    screen('xp-greeter')


def case_empty():
    """Without any Windows the Dock stays, and a click leads to Setup. What Setup made has its logon then."""
    drive = Path('/home/tester/.yesterdesk')
    (drive / 'Windows98').rename(drive / 'away')
    begin()
    shown = lambda: run('xdotool', 'search', '--onlyvisible', '--name', '^Yesterdesk Dock$')
    wait('Dock', shown)
    time.sleep(.5)
    keys('super', 'Escape')
    time.sleep(.5)
    assert shown(), 'the Dock went, and nothing is there'
    keys('super')
    if not run('pgrep', '-f', 'setup-logon'):
        run('xdotool', 'mousemove', '512', '740', 'click', '1')  # the folder: Esc has closed it
        time.sleep(.5)
        run('import', '-window', 'root', '/tmp/empty.png')
        run('xdotool', 'mousemove', '512', '564', 'click', '1')
    screen('^/opt/yesterdesk-login/setup-logon Windows 98')
    (drive / 'away').rename(drive / 'Windows98')
    keys('F3', 'F3')
    window(WINDOWS)
    password(PASSWORD)
    inside('tester')


def case_guest():
    """The real session of a guest: sees nothing of the user and leaves nothing."""
    guest, drive, registry = 'guest', Path('/home/tester/.yesterdesk/Windows98'), Path('/home/tester/.yesterdesk/Windows98.registry')
    private = ['My Documents/letter.txt', 'Plans/plan.txt', 'diary.txt', 'WINDOWS/Desktop/note.txt', 'WINDOWS/Cookies/tester@bank.txt', 'WINDOWS/TESTER.PWL']
    for name in [*private, 'Game/GAME.EXE']:
        (drive / name).parent.mkdir(exist_ok=True)
        (drive / name).write_text('of tester')

    def record(root, data):
        text = lambda value: len(value).to_bytes(2, 'little') + value
        return b'\3' + text(root + b'\\Software\\Mine') + text(b'Value') + (1).to_bytes(4, 'little') + len(data).to_bytes(4, 'little') + data

    with registry.open('ab') as file:
        file.write(record(b'HKEY_USERS\\.Default', b'typed by tester\0') + record(b'HKEY_LOCAL_MACHINE', b'C:\\Game\\GAME.EXE\0'))
    run('chown', '-R', 'tester:', str(drive), str(registry))
    state = lambda: run('sh', '-c', 'cd /home/tester/.yesterdesk && find . -type f -print0 | sort -z | xargs -0 sha256sum; find . -printf "%p %u %m %T@\n" | sort')
    before = state()
    begin(session='')
    # Once, before the first logon, Windows sets itself up for guests.
    ready = Path('/var/lib/yesterdesk-dm/guest')
    wait('guest prepared', lambda: ready.exists(), 60)
    assert (ready / 'registry').stat().st_size > 10000 and (ready / 'files').is_dir()
    assert b'typed by tester' not in (ready / 'registry').read_bytes() and not run('find', str(ready), '-name', '*tester*')
    wait(WINDOWS, lambda: run('xdotool', 'search', '--onlyvisible', '--name', f'^{WINDOWS}$'))
    window(WINDOWS)
    asked = time.monotonic()
    keys('Escape')
    wait('desktop of the guest', lambda: run('pgrep', '-u', guest, '-x', 'neo98-host'))
    os.environ['XAUTHORITY'] = '/run/yesterdesk-dm/server'
    window('Guest')  # that nothing is kept
    print(f'the desktop of the guest: {time.monotonic() - asked:.1f} s')
    assert 'InstallHinfSection' not in Path('/run/yesterdesk-dm/guest/home/.xsession-errors').read_text(errors='replace'), 'Windows sets itself up again'
    run('import', '-window', 'root', '/tmp/guest.png')
    top = Path('/run/yesterdesk-dm/guest')
    seen = run('sudo', '-u', guest, 'find', str(top / 'drive'), str(top / 'home'))
    for name in private:
        assert Path(name).name not in seen, f'the guest sees {name}'
    assert 'GAME.EXE' in seen and 'EXPLORER.EXE' in seen.upper()
    kept = (top / 'drive/Windows98.registry').read_bytes()
    assert b'typed by tester' not in kept and b'GAME.EXE' in kept
    os.chmod('/home/tester', 0o700)
    for place in ('/home/tester', top / 'layer', top / 'layer/lower'):
        assert Path(place).is_dir() and not run('sudo', '-u', guest, 'ls', '-A', str(place)), f'the guest gets into {place}'
    run('sudo', '-u', guest, 'sh', '-c', f'cd {top}/drive/Windows98 && echo x > NEW.TXT && echo x >> Game/GAME.EXE && rm WINDOWS/NOTEPAD.EXE && echo x > /tmp/left && mkdir /var/tmp/left && echo x > ~/left')
    assert (top / 'drive/Windows98/NEW.TXT').exists() and not (top / 'drive/Windows98/WINDOWS/NOTEPAD.EXE').exists()
    run('pkill', '-TERM', '-u', guest, '-x', 'neo98-host')
    wait('end of the guest', lambda: not top.is_mount())
    window(WINDOWS)
    assert not run('pgrep', '-r', 'R,S,D', '-u', guest), 'something of the guest still runs'
    assert not run('find', '/', '-xdev', '-path', '/proc', '-prune', '-o', '-user', guest, '-print') and not list(top.iterdir())
    assert state() == before, 'the guest has changed the Windows of the user'
    run('usermod', '--expiredate', '1', guest)  # no guests, please
    keys('Escape')
    outside()
    window(WINDOWS)


def case_win7():
    """Microsoft's LogonUI.exe of Windows 7, its Ease of Access, and what comes when it has ended."""
    def picture(name):
        run('import', '-window', 'root', f'/tmp/win7-{name}.png')

    Path('/usr/share/xsessions/yesterdesk-win7.desktop').write_text('[Desktop Entry]\nName=7\nExec=xterm -T win7\n')
    Path('/var/lib/AccountsService/icons').mkdir(parents=True)
    run('convert', '-size', '96x96', 'xc:#20c040', 'PNG24:/var/lib/AccountsService/icons/tester')
    run('usermod', '-c', 'Tester Example,,,', 'tester')
    Path('/var/lib/yesterdesk-dm').mkdir()
    Path('/var/lib/yesterdesk-dm/system').write_text('win7')
    began = time.monotonic()
    begin()
    wait('LogonUI', lambda: run('xdotool', 'search', '--onlyvisible', '--name', '^Windows Logon$'))
    print(f'the desktop of 7 is there after {time.monotonic() - began:.1f} s')
    time.sleep(3)
    picture('users')
    run('xdotool', 'mousemove', '53', '720', 'click', '1')
    window('Ease of Access')
    time.sleep(1)
    picture('ease')
    keys('Escape')
    wait('end of Utilman.exe', lambda: not run('pgrep', '-i', '-f', 'utilman.exe'))
    run('xdotool', 'mousemove', '602', '453', 'click', '1')  # the second in the order of the names
    time.sleep(1)
    run('xdotool', 'type', '--delay', '60', 'wrong')
    keys('Return')
    time.sleep(4)
    picture('wrong')
    outside()
    keys('Return')
    time.sleep(1)
    password(PASSWORD)
    assert 'win7' in Path(f'/proc/{inside("tester")}/cmdline').read_text()
    assert PASSWORD not in log() and 'wrong' not in log()
    leave('tester')
    screen('LogonUI.exe')
    run('pkill', '-KILL', '-u', 'yesterdesk-dm', '-f', 'LogonUI.exe')  # a crash: the drawn one comes
    screen('win7-greeter')


# --- Outside ---
def container(case, folder, packages):
    name = f'yesterdesk-login-{case}-{os.getpid()}'
    try:
        run('podman', 'run', '-d', '--name', name, '--systemd=always', '--privileged', '--network', 'none', '--security-opt', 'label=disable',
            '-v', f'{ROOT}:/work:ro', '-v', f'{ROOT}/build:/packages:ro', '-v', f'{folder}:/windows:ro', IMAGE, '/sbin/init', check=True)
        for _ in range(60):
            if run('podman', 'exec', name, 'systemctl', 'is-system-running') in ('running', 'degraded'):
                break
            time.sleep(.3)
        result = subprocess.run(['podman', 'exec', name, 'sh', '-c', f'''dpkg -i --force-depends {' '.join(f'/packages/{package.name}' for package in packages if case in ('dock', 'xp', 'win7') or '-nt_' not in package.name)} >/tmp/dpkg 2>&1 || {{ cat /tmp/dpkg; exit 1; }}
            mkdir /home/tester/.yesterdesk && mount -t tmpfs windows /home/tester/.yesterdesk && cp -r /windows/Windows98 /windows/Windows98.registry /home/tester/.yesterdesk/ && chown -R tester: /home/tester/.yesterdesk
            case {case} in dock|xp|win7) false;; esac || [ ! -d /windows/nt ] || {{ cp -rL /windows/nt/. /home/tester/; chown -R tester: /home/tester; }}
            timeout 150 python3 /work/yesterdesk-shared/login/test_login_screen.py --inside {case}
            code=$?; [ $code = 0 ] || DISPLAY=:0 XAUTHORITY=/run/yesterdesk-dm/server import -window root /tmp/failed.png; exit $code'''], capture_output=True, text=True)
        for picture in {'guest': ('guest',), 'dock': ('dock-98', 'dock-xp', 'dock-7', 'dock-7b', 'dock-setup'), 'empty': ('empty',), 'xp': ('xp-off', 'xp-user', 'xp-wrong'), 'win7': ('win7-users', 'win7-ease', 'win7-wrong')}.get(case, ()):
            run('podman', 'cp', f'{name}:/tmp/{picture}.png', str(ROOT / f'build/{picture}.png'))  # to look at
        if result.returncode:
            run('podman', 'cp', f'{name}:/tmp/failed.png', str(ROOT / f'build/login-{case}.png'))
        return case, result.returncode, result.stdout + result.stderr
    finally:
        run('podman', 'rm', '-f', '-t', '0', name)


def main():
    if sys.argv[1:2] == ['--inside']:
        globals()['case_' + sys.argv[2]]()
        return
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    packages = [max((ROOT / 'build').glob(f'yesterdesk-{part}_*.deb'), key=lambda path: path.stat().st_mtime) for part in ('login', '9x', 'nt')]
    subprocess.run(['podman', 'build', '-q', '-t', IMAGE, '-'], input=CONTAINERFILE, text=True, check=True, stdout=subprocess.DEVNULL)
    cases = sys.argv[2:] or [name[5:] for name in globals() if name.startswith('case_')]
    with ThreadPoolExecutor(6) as pool:
        results = list(pool.map(lambda case: container(case, Path(sys.argv[1]).resolve(), packages), cases))
    for case, code, text in results:
        print(f'{case}: {"passed " + " ".join(re.findall("the desktop of.*", text)) if not code else text[-3500:]}')
    sys.exit(any(code for _, code, _ in results))


if __name__ == '__main__':
    main()
