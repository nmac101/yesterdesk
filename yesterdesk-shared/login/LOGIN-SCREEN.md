# Login screen

Yesterdesk can be the login screen (display manager) of the computer, in the place
of LightDM and others. One login screen is for every Windows that is installed, and each has its own logon:

| Windows | Logon | What it is |
| --- | --- | --- |
| Windows 98 | Welcome to Windows, or another ([below](#which-window-of-windows-98)) | The real one: Windows 98 runs it |
| Windows 2000, ReactOS | The logon dialog | Drawn from the `msgina.dll` of that Windows |
| Windows XP | The Welcome screen, and Turn off computer | The real ones: its `LogonUI.exe` and `msgina.dll` run in Wine |
| Windows 7 | The logon screen with the pictures | The real one: its `LogonUI.exe` and `authui.dll` run in Wine |

The logons that are drawn are programs of ours that use the pictures, texts and fonts in those files.

## Choosing a Windows

- **The Windows key** opens the Dock at the bottom of the screen. Click a logo, and its logon screen comes.
  The Windows key, Esc or a click beside the Dock closes it. The arrow keys and Enter work too.
- **Ctrl+Tab** goes to the next installed Windows without the Dock, Ctrl+Shift+Tab to the one before.
- **Not installed** is the folder at the right end. In it are the others, gray, with an arrow on the corner.
  Click one to install it. Setup puts a Windows in the home folder of a user, so it asks for the
  user name and password first, and then starts.

The login screen shows the Windows that was used last. When none is installed, the Dock is open and stays so.
Only Windows versions whose package is there are in the Dock: yesterdesk-9x has Windows 98, yesterdesk-nt the others.

## Switching it on

    sudo yesterdesk-dm --enable     from the next start of the computer
    sudo yesterdesk-dm --disable    back to the login screen before it

Installing the package does not switch it on, and removing the package switches it
off. Who runs `sudo` is from then on the **owner** of the login screen: it uses the files of this
user's Windows versions, and "installed" means installed for this user. Another user's count as
not installed, because the logon screens see every password. Another user can choose a Windows that
only the owner has: Setup then comes for that user after the login.

If the login screen cannot start three times in a row, the computer goes to
a text console (also Ctrl+Alt+F1), where `--disable` works too.

It was switched on while Yesterdesk was called Memphix? Removing that package switched
it off: run `--enable` once more.

## Which window of Windows 98

The one that **Control Panel > Network > Primary Network Logon** is set to, in the
Windows of whoever was logged in last:

| Setting | Window |
| --- | --- |
| Windows Logon | Welcome to Windows |
| Microsoft Family Logon | Enter Password, with a list of the users |
| Client for Microsoft Networks | Enter Network Password. As in Windows, "Welcome to Windows" follows when that password is not the right one |

The names and passwords are those of Linux. Capitals matter in the password, unlike
in Windows 98.

## Guests

They are in Windows 98 only. Cancel, Esc or the X of the window lets you in without a password, as in Windows 98,
but as a guest: nothing that a guest saves or changes stays after the log off.

- Guests have the installed programs, and Windows with the settings of a new user. They
  do not see the documents, desktop, mail, cookies and passwords of the user, nor
  other files and folders on C: that do not belong to Windows or an installed program.
- Saved games and other files that a program keeps in its own folder are visible to them.
- They can use the network that the computer is connected to, and shut it down. Home
  folders that every user of the computer may read are open to guests too.

**Anyone who can reach the keyboard can be a guest.** To switch guests off:

    sudo usermod --expiredate 1 guest     (and --expiredate '' to allow them again)

Then Cancel only brings the window back. It also does when guests cannot be had: they
need Linux 6.6 or later and a file system that can show its files to another user
(ext4, Btrfs, XFS; not every one can).

## After it

- The session is the Windows whose logon it was, without a question. Who wants a desktop that is no Windows names it in
  `~/.dmrc`: `Session=` under `[Desktop]`, with the name of a file in
  `/usr/share/xsessions` without `.desktop`. A Windows chosen in the Dock or with Ctrl+Tab counts more than that.
- Logging off ends the X server and brings the window back. When a program of Windows
  asks for a restart, only Windows starts again, in the same session and without a logon.
- A login that needs more than a password (a code, a new password because the old one
  has expired) has no window in Windows 98; the message says to use a text console.

## How it works

`yesterdesk-dm` runs as root: it starts the X server, asks PAM (service
`yesterdesk-dm`) and starts the session. The logon and the Dock run beside it as the user `yesterdesk-dm`,
which has no rights, and pass on only what was typed. Changing the Windows ends both and starts the next, on the same X server.

- **The logons of yesterdesk-nt** are its LightDM greeters (`yesterdesk-nt/greeter`). With `YESTERDESK_LOGON_SOCKET`
  in the environment `ldm.c` talks to `yesterdesk-dm` instead of LightDM, with the same packets as Windows 98:
  `login USER PASSWORD`, then `done` or `fail REASON`. The exit codes 10 and 11 turn the computer off and restart it.
- **Their files** are copied from the owner's `~/.local/share/yesterdesk-nt` to `/var/lib/yesterdesk-dm/screens`, which
  only root can change. It is done at `--enable` and before a login screen whenever a Windows is new or has changed.
- **`dock.c`** is the Dock. It holds the Windows key and Ctrl+Tab for itself, and writes `go NAME` or `install NAME` for
  `yesterdesk-dm`. The logos are pictures in the owner's own Windows: for 98 and 2000
  `WINDOWS/OPTIONS/CABS/TOUR/COMPESS/IMAGES/LOGO.GIF` of Windows 98, for XP the flag in `logon.scr`, for 7 the flag in `shellbrd.dll`.
  When that file is not there, the version is there instead: 98, 2K, XP or 7. The logo of ReactOS is free, and comes with the package. There is no compositor, so it copies what is under its glass.
- **`setup-logon.cpp`** asks for the user before an installation, on the text screen of Setup. The session that follows is
  that of the chosen Windows, which begins with its Setup.
- **A logon that ends by itself** twice within a minute is passed over, and another Windows is shown, until it is chosen again.

For Windows XP:

- `LogonUI.exe` draws and runs the whole screen. It asks an object of `shgina.dll` for the users and whether a
  password is right. Ours (`yesterdesk-nt/greeter/shgina.c`) answers for Linux. It talks to `yesterdesk-dm`
  over its standard input and output, which are the socket, with the same packets as the others.
- "Turn off computer" is function 9 of `msgina.dll`.
- It runs in a Wine folder of its own, `/var/lib/yesterdesk-dm/kept/xp` (about 300 MB), with the fonts of Windows XP.
  `keep_logonui` in `yesterdesk-dm` makes it at the first logon screen of XP, and again when Wine or the files are new.
  Each login screen gets a layer over it that is thrown away, as for Windows 98.
- A user's picture is that of AccountsService, in any format. Without one LogonUI shows its own.
- When LogonUI ends by itself, or its `duser.dll` is not there, the drawn screen (`xp-greeter`) comes in its place.
  LightDM shows the drawn one too.

For Windows 7:

- `LogonUI.exe` and its `authui.dll` draw and run the whole screen.
- On Windows `winlogon.exe` starts LogonUI.exe and tells it what to show. Here `yesterdesk-nt/greeter/logon7.c` does.
  `rundll32.exe` starts it, and it talks to `yesterdesk-dm` as `shgina.dll` of XP does (`logonui.h` has what both share).
- LogonUI.exe is a server of remote procedure calls on this computer. Its interface is `24019106-a203-4642-b88d-82dae9158929`, version 1.0.
  Which procedure does what was found by calling each and looking at the screen. `logon7.c` uses these:

  | Number | What it does |
  | --- | --- |
  | 2 | Shows a message with OK |
  | 5 | Shows a line with the turning ring, such as "Welcome" |
  | 11 | Gives the text for an error, such as "The user name or password is incorrect." |
  | 12 | Shows the users, and gives the name and password, or that the computer is to be turned off, restarted or put to sleep |

- LogonUI.exe finds the users in Windows' list of accounts. Wine asks `logon7.dll` for that list (`AccountProvider` in the registry).
- A user's picture is that of AccountsService. Windows' own `shell32.dll` stores it with the account. Without one Windows shows its own.
- "Welcome" and "Shutting down..." are texts of Windows 7, from `winlogon.exe.mui` and `wininit.exe.mui`.
- The Ease of Access button opens the window of Windows' own `Utilman.exe`.
  Narrator, Magnifier and the On-Screen Keyboard are not there, so choosing those does nothing.
- Hibernate is always in the menu. It does nothing when Linux cannot hibernate.
- It runs in `/var/lib/yesterdesk-dm/kept/win7` (about 380 MB), which is made and used like the one of XP.
- `LogonUI.exe` and `Utilman.exe` come from the owner's Windows 7 (`w4w extract`, in `assets-win7/logon`).
  Who installed Windows 7 before these were extracted gets the drawn screen until the files are extracted again.
- When LogonUI.exe ends by itself, or a file is not there, the drawn screen (`win7-greeter`) comes in its place.
  LightDM shows the drawn one too.

For Windows 98:

- The parts of Windows that the logon needs are copied (about 125 MB) to
  `/var/lib/yesterdesk-dm`, where only root can change them, because they see every
  password. Each login screen gets a layer over it that is thrown away.
- In that copy `YDESKL.DLL` (`yesterdesk-9x/tools/host_devices/logon.c`) stands for `MSPWL32.DLL`, the
  password list that all three logons check with. It sends the password to
  `yesterdesk-dm` (`yesterdesk-9x/tools/host_logon_linux.h`).
- The logon program is the only one that may start there. After it Windows ends, so
  there is never a desktop without a login.
- Client for Microsoft Networks asks its drivers `VREDIR` and `IFSMGR` before it shows its
  window; `Application::LogonRedirector` answers that there is a network without servers.
- A guest is the user `guest`, without a password. Where the computer has a user of this name already there are no guests. Its home and all its changes
  to C: are in memory (`guest_computer` in `yesterdesk-dm`): an overlay over the Windows of the
  user who switched the login screen on, which is only read. Its registry is that
  Windows' without the part of the user.
- Windows sets up some thirty things for a new user. It does that once, before the first
  logon after `--enable`, on an X server without keyboard and mouse, and every guest starts
  with a copy of the result (`/var/lib/yesterdesk-dm/guest`). That first time the desktop
  appears by itself for up to a minute before the logon.
- A session writes the setting to `~/.config/yesterdesk/logon` when it starts and ends.

`python3 yesterdesk-shared/login/test_login_screen.py FOLDER` tests all of this with the real package, in
containers.
