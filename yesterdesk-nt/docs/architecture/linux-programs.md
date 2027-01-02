# Linux programs in the session

## Windows Update (`session/update-site.c`)

"Windows Update" in the XP Start menu opens the original address `http://windowsupdate.microsoft.com` in Internet Explorer 6. This computer answers the request, and the updates are those of the Linux packages (apt and Flatpak). The server and the page are the same as in yesterdesk-9x ([`yesterdesk-shared/windows-update/WINDOWS-UPDATE.md`](../../../yesterdesk-shared/windows-update/WINDOWS-UPDATE.md)).

- `wupdmgr.exe` (`session/wupdmgr.c`) writes the registration at every logon and places the Start menu item only the first time. The Start menu is shared between the shells, so the supervisor puts the item away while another shell is in use.
- `update.dll` (`session/update-site.c`) answers this address itself, only inside IE (Internet Explorer), through a urlmon namespace. urlmon makes the handler a part of its own object (aggregation). Without support for that, Internet Explorer 6 crashed on every other `http` page.
  - The first page starts the server, and the server exits together with IE.
  - The server listens only on 127.0.0.1 and requires a secret token that is in a file readable only by the user.
- The session's usual screen asks for the password through `pkexec`.
- Windows Update on Windows 7 is a Control Panel page, so it is not changed. The Windows 2000 item is Windows 2000's own; because `wupdmgr.exe` does not exist there, it does not open anything yet.

## Internet Explorer in XP

- The Internet Explorer icon on the desktop opens XP's own Internet Explorer 6 (`w4w/internal/pins/pins.go`).
- Web links and "Internet" in the Start menu open the default browser of Linux, through the stand-in `C:\xp\bin\iexplore.exe` (`xp-explorer/helpers/iexplore.c`).
  - Without a Linux browser they open XP's own Internet Explorer 6.
- Without a Linux mail program, the Start menu has no "E-mail". It comes back with the next setup after a mail program is installed.
- Internet Explorer 6 opens `https` pages with TLS 1.2, and it warns about a bad certificate (patches `secur32-old-client-protocols` and `wintrust-https-policy`).
- Internet Explorer 6 cannot show most of today's sites correctly. Its page engine is from 2001.

## Operation by an LLM (`session/automation.cpp`)

The MCP (Model Context Protocol) server `yesterdesk-mcp` can operate the programs of this session. Usage and rules are the same as in yesterdesk-9x and are in [`yesterdesk-shared/automation/AUTOMATION.md`](../../../yesterdesk-shared/automation/AUTOMATION.md).

- `yd-automation` (`session/automation.cpp`) answers on D-Bus as `io.github.nmac101.Yesterdesk`. The supervisor starts it, and it runs until logoff.
  - The rules for the permission question, the input lock and the robot pointer are in the common code in `yesterdesk-shared/automation`. The common code is GPL (GNU General Public License), so it is a separate program.
- `automation.exe` (`session/automation.c`) is the Wine side.
  - It examines and operates windows, text and controls, and shows the permission question and balloons and plays sounds.
  - It runs only during an operation.
  - In a 64-bit prefix, `automation64.exe` runs first, and `automation.exe` examines the windows of 32-bit programs.
- Items of lists, trees and menus can be read only from inside the program that owns them. Therefore `automation.dll` (`session/automation-hook.c`) is loaded with a hook on the window's thread. Wine keeps the DLL loaded until that program exits, even after the hook is removed.
- Windows 7 folders draw the files themselves, so only the names for screen readers (MSAA, Microsoft Active Accessibility) are reported.

## Desktop features for Linux programs (`session/linux-desktop.cpp`)

This is a resident program that the supervisor starts after the desktop appears. It uses the same code as yesterdesk-9x for Windows 98 (`../yesterdesk-shared/portal` and `../yesterdesk-shared/session`). That code is GPL, so it is a separate program. The Windows side is `linux-desktop.exe` (`session/linux-desktop.c`); one instance is started for each dialog shown.

- **File dialogs**: the program is an xdg-desktop-portal backend (`org.freedesktop.impl.portal.desktop.yesterdesk`).
  - "Open", "Save As" and "Browse for Folder" of Linux programs that use the portal become those of the shell (comdlg32, shell32).
  - The dialog's owner is the proxy window that holds the frame of the Linux window. As in Windows, that window cannot be operated until the dialog is closed (the WM does not pass clicks to the Linux window and raises the dialog).
  - GTK 3 and 2 programs that do not use the portal and create the dialog themselves (mousepad, l3afpad, xarchiver and others) also get the same dialog, through a GTK module (`../yesterdesk-shared/portal/gtk_module.c`; `environment.sh` loads it with `GTK_PATH` and `GTK_MODULES`).
  - Added lists and check boxes appear below "ファイルの種類" (Files of type).
  - Dialogs to which other things, such as previews or buttons, were added (geany and others), and dialogs that GTK 4 programs create themselves, stay GTK dialogs.
- **Message boxes**: simple questions from `zenity`, `kdialog` and `xmessage` become a Windows `MessageBox` (`../yesterdesk-shared/portal/message-box`). Other uses are passed to the real programs.
- **Screen sharing**: this is the portal's ScreenCast. The user chooses the whole screen or a window in a Windows dialog, and `yesterdesk-cast` outputs the video to PipeWire.
- **Keys**:
  - Play/pause, previous and next (in this order: a running Linux player, Windows Media Player, a stopped Linux player).
  - Mail, browser, calculator, My Computer, My Documents, My Pictures, My Music, media.
  - The WM handles volume, the microphone's mute and brightness.
  - `package.py` installs the key codes of the Microsoft MultiMedia Keyboard (`../yesterdesk-9x/tools/yesterdesk/59-yesterdesk-keyboard.hwdb`).
- **Films and calls** (`../yesterdesk-shared/session/inhibit.h`): the program owns `org.freedesktop.ScreenSaver`. While a program inhibits it, the program resets X's idle time every 30 seconds, so the screen saver, the monitor and standby all wait. The hold ends with the program that asked.
- **Sleep and battery**: Windows programs get `WM_POWERBROADCAST` (`linux-desktop.exe --power`).
  - Suspend and resume come from logind's `PrepareForSleep`.
  - Mains, battery state and charge come from the kernel's uevents and `/sys/class/power_supply`. Nothing polls.
- **Proxy server** (`../yesterdesk-shared/session/proxy.h`): `look.exe` watches the proxy server of Internet Options, and the program writes it to GNOME's `org.gnome.system.proxy`, which browsers follow. If Internet Options has no proxy server at login, the setting of Linux stays.
- **Sounds**: the program makes the sounds of the selected sound settings into a sound theme for Linux programs (`~/.local/share/sounds/Yesterdesk-NT`). It creates the theme at every login from links to the .wav files of that prefix. A change of the sound settings takes effect from the next login.
- **Programs started at login**: XDG (X Desktop Group) autostart. nm-applet is not started on XP and Windows 7, which show their own network icon. blueman is started only when a Bluetooth adapter exists.

`session/linux-environment` sets the environment variables (`GTK_USE_PORTAL`, `Yesterdesk-NT` added to `XDG_CURRENT_DESKTOP`, PATH) before the supervisor. The portal configuration is `package/yesterdesk-nt.portal` and `package/yesterdesk-nt-portals.conf`. The WM is what stops middle-button paste (`../yesterdesk-shared/wm`).

`GTK_PATH` and `GTK_MODULES` load a module (`../yesterdesk-shared/portal/gtk_module.c`) that gives the Windows file dialogs to GTK 3 and GTK 2 programs that make the dialog themselves. They are also passed to programs that D-Bus starts. GTK 4 loads no such modules, so GTK 4 programs that make the dialog themselves keep GTK's dialog.

GTK 4 does load input methods from `GTK_PATH`. `../yesterdesk-shared/portal/gtk4_module.c` uses this: it takes the arrow from GTK 4's menus, because GTK keeps an empty strip of 12 pixels for it between a button and its menu.

## Look of Linux programs (`session/look.c`, `session/look-theme.cpp`)

The controls of GTK 2, 3, 4 and Qt 5, 6 programs look the same as those of the shell's Windows.

- After the shell appears, the supervisor starts `look.exe`.
  - `look.exe` has Wine's uxtheme draw the parts of the selected visual style (the 3 colors of Luna, Aero, the ReactOS theme) in each state.
  - It writes them, together with the system colors, fonts and metrics, to `~/.local/state/yesterdesk-nt/look/`.
  - The pictures are made at run time from the user's Windows files; they are in neither the repository nor the packages. `look.exe` does not read .msstyles files itself.
- Then `look-theme` writes `~/.themes/Yesterdesk-*` (GTK), and `kdeglobals` and `yesterdesk-qt.ini` for Qt, from those pictures.
  - The code and CSS are shared with yesterdesk-9x (`../yesterdesk-shared/look`).
  - Without a visual style (Windows 2000, Classic), the controls are the same classic controls as in 98, in the selected color scheme.
  - With a style, `themed.css` and `themed.gtkrc` are applied on top.
- The theme name is passed through XSETTINGS `Net/ThemeName` (`session/xsettings.c`). When the color scheme or theme changes, `look.exe` notices and rewrites the files, and running GTK programs change at once. Running Qt programs change from their next start.
- The double-click time and the blinking of the caret go the same way (`Net/DoubleClickTime`, `Net/CursorBlink`, `Net/CursorBlinkTime`, and `kdeglobals`).
- Qt uses the style in `.local/bridge/qt` (`qt_style.cpp`, `qt_parts.h`) through `XDG_CONFIG_DIRS`, `QT_STYLE_OVERRIDE` and `QT_PLUGIN_PATH`. If qtbase5-dev or qt6-base-dev is missing at build time, that Qt version uses Qt's own "Windows" style.
- Using the visual style pictures in GTK 2 requires the pixmap engine (Debian's gtk2-engines-pixbuf). Without it, the look is Classic.

## Start menu for Linux apps (`session/linux-apps.c`)

- `linux-apps.c` reads the desktop entries in the XDG `applications` directories and places a shortcut in the prefix's common Programs folder for each app that is to be shown.
  - The name stays the app's name. If the same folder already has an item with the same name (including Windows' own shortcuts), ` (2)` is appended.
- From the Categories, the shortcut goes into the folder where Windows puts programs of the same kind.
  - `linux-apps.c` does not create folders that Windows does not have.
  - It learns the locations of Accessories, Games, Communications, Entertainment and System Tools from the locations of Windows' own shortcuts (Calculator, Solitaire and others), so this does not depend on the language of the installation media.
  - Programs such as browsers, mail, office and development programs are placed directly in "プログラム" (Programs).
- The shortcut target is `linux-launch.exe` (`session/linux-launch.c`), which starts the Linux program through `/usr/bin/env`. The icon is an .ico made from the icon theme.
- What was created is recorded in `C:\xp\linux-apps\state.json`. Only the items of apps that have disappeared are cleaned up (only shortcuts that point to programs in `C:\xp\linux-apps` are deleted).
- During the session, `session/linux-apps-watch.c` watches with inotify and starts `linux-apps.c` again every time a package is installed or removed.
