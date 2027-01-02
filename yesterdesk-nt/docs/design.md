# Key points of the design

This document collects, by topic, the main decisions of yesterdesk-nt and their reasons.

## Rules we keep

- **We do not modify binaries that come from Windows.** XP's explorer.exe and DLLs are used exactly as extracted from the ISO. Differences are absorbed by Wine (patches) and by our own components around it (WM (window manager), proxy, session).
- **We do not disassemble Microsoft binaries.** We investigate behavior with recordings of public API calls (Wine's `+relay` and similar), public documentation, and our own probes that run on real XP (C programs in `tests/`).
- **We do not use leaked Windows source code.** The complete rules are in [AGENTS.md](../AGENTS.md).
- **We do not put Microsoft files in the repository.** We do not include XP pixels or strings either; we include only measured rules and numbers. Strings and images are read at run time from the user's ISO.
- **We do not change the behavior of ordinary Wine apps.** Changes for the XP shell are limited to opt-in (`YESTERDESK_NT_EXTERNAL_SHELL`) ([patches.md](patches.md)).

## Which components come from XP

### explorer.exe: XP

explorer.exe is the taskbar, the Start menu and the desktop itself.

### shell32, browseui, shdocvw, shlwapi: XP

Wine's browseui does not implement features that XP's explorer uses (ordinal 107 and others), and these DLLs must be used as a set of the same generation.

### browselc, shdoclc, linkinfo, msgina, mydocs: XP (resources and some functions)

They provide the Japanese menus and text, shortcuts, the logoff and shutdown dialogs, and icons.

### comctl32: XP's v6 (only in the XP shell processes)

XP explorer's toolbar does not work with Wine's comctl32. Buttons and similar controls use Wine's themed implementation under another name (patches `comctl32-external-start-button` and `comctl32-external-themed-shell-controls`).

### uxtheme: Wine

Wine's uxtheme draws the user's Luna theme file. The XP theme service is not installed.

### user32.dll (as data): XP (icons only)

The default app icons and message box icons become XP's. The file is placed at `C:\xp\res\user32-xp.dll` and only its resources are read (patch `user32-external-xp-system-icons`; the cursors are also extracted from it).

### kernel32, ntdll, user32, gdi32 and others: Wine

These are the base that makes things run on Linux.

### mshtml: Microsoft's in the programs that need it; disabled elsewhere

- Gecko is not used.
- mshtml is disabled through the registry, not through an environment variable, because an environment variable overrides the per-program settings.
- In an XP session it is Internet Explorer 6's, in iexplore.exe, wmplayer.exe, XP's explorer and the programs of `IEHosts` (`w4w/internal/xpprefix`): hh.exe, mshta.exe, rundll32.exe and XP's accessories that open HTML Help in their own process.
- In a Windows 7 session it is Internet Explorer 8's, in the programs of `appDefaults` (`w4w/internal/win7/parts.go`).
- The programs of `IEHosts` use XP's urlmon, wininet, mlang, itss and msxml3 too. A mix fails: XP's itss crashed with Wine's urlmon, and Wine's msxml3 calls functions that XP's urlmon lacks.
- XP's engine is therefore in the system directory as well. The registry keeps Wine's urlmon, wininet, mlang and itss for every other program.
- In XP's explorer, urlmon, wininet and mlang remain Wine's (IE's urlmon lacks things that Wine's DLLs call).
- XP wizards (Add Network Place, photo printing) use this mshtml.
- Programs that the user installs have no HTML engine, so their `.chm` help opens without its pages when they show it in their own process.

### mscoree: Wine (disabled only while a prefix is created or updated)

- .NET 5 and later have their own runtime, but Wine loads its DLL through mscoree.
- At registration, Wine asks to install Wine Mono, so `w4w` disables mscoree while it creates or updates a prefix.
- .NET 10 requires Windows 7 or later. So in the XP, 2000 and ReactOS prefixes, set the Windows version of the installer and of the program that uses .NET 10 to Windows 10 in winecfg.
- .NET Framework programs do not run without Wine Mono.

### Scope of the XP DLLs

**Only the xp-explorer.exe process** uses the XP DLLs (AppDefaults). If the whole session used the XP DLLs, even Wine's own management processes and the recovery path would depend on the XP DLLs.

## Wine prefix

- Installed apps, the desktop and documents should be the same in every shell. Therefore the sessions of all shells run in one prefix (`.local/shared`).
  - The per-shell prefixes (`.local/shells`) are templates; no session runs in them.
  - At a login that switches shells, only the differences between the two templates are swapped (`w4w shared`, [architecture.md](architecture.md)).
  - The Windows version of a given shell is also reported only to that shell's programs (patch `ntdll-program-windows-version`).
- A dedicated template is made for the XP shell. We write ourselves only the COM (Component Object Model) registrations and registry values that we have confirmed to be necessary (registry profile in `w4w/internal/registry`). We do not copy the registry of a real XP wholesale.
- When Wine's version changes, Wine updates the prefix and writes the registrations back. Therefore `w4w stage` checks the update mark and installs the XP DLLs and registrations again.
- The prefix is 64-bit (WoW64). The XP DLLs are placed in `syswow64`, and the registrations for the XP shell are written only to the 32-bit side.

## Other shells (ReactOS, Windows 7)

The same Wine, bridge and supervisor as for the XP shell can also run other Windows-family shells. Each shell gets a dedicated template prefix, and only that shell's processes use that shell's DLLs (the same "override isolation" as for XP).

- **ReactOS** ([reactos.md](reactos.md)): ReactOS is free software, so it is downloaded from an official release. The registrations are written by the `DllRegisterServer` of ReactOS's own DLLs.
- **Windows 7** ([windows7.md](windows7.md), experimental):
  - The 64bit shell is used (the prefix is WoW64, so it can run as 64bit).
  - The registrations (DirectUI, property system, known folders and others) are too many to verify one by one and write by hand as for XP. Therefore we install what the **component manifests (WinSxS) of the files used** register. We do not copy the registry of an installed Windows.
  - Wine behavior that is only for Windows 7 takes effect only when `YESTERDESK_NT_SHELL=win7`, so that it does not affect the XP and ReactOS shells.
  - As an exception, so that apps get file dialogs in the Windows 7 form, apps also use the DLLs that the dialog loads (10 DLLs such as shell32). Wine's own programs keep Wine's DLLs, and an app that does not work well can be switched back to Wine's DLLs (see "どのプログラムが Windows 7 の DLL を使うか" (Which programs use the Windows 7 DLLs) in [windows7.md](windows7.md)).

## Integration with Linux apps (bridge)

- **The WM does not draw frames.** Wine draws the XP frame of a Linux window on a Win32 window that proxy.exe creates. The reason is to draw a real XP frame with Wine and the user's theme instead of imitating the XP look ourselves ([architecture.md](architecture.md)).
- **The XP taskbar treats Linux windows as Win32 windows.** For this, the proxy holds a proxy window for each Linux window.
- **The WM and the proxy run only on events.** Earlier they checked periodically, and the frame lagged behind. They now wake on X events, inotify and Win32 WinEvent, which brought the delay to about 11 ms.
- The WM is written in C (`bridge-wm/wm.c`, libxcb).
- **The WM moves the frame and the Linux window together.** When the movement went through the proxy, at each step of a drag the frame moved first and the vacated area looked black. The WM receives the request to move one of the two and moves the other in the same processing.
- **The X server is made to remember the contents of Wine windows (Composite).** This prevents a lower window from looking black, when it is exposed, until its process redraws it. The frames of Linux windows get the same treatment only while they move (recreating the image at every size change would make resizing several times slower). No compositing manager for shadows or transparency is used.
- **The screen is presented in step with the monitor refresh (`bridge-wm/frames.c`).**
  - If X draws directly on the displayed screen, the edges of moving windows shift partway (tearing).
  - This does not change the look of windows, and `_NET_WM_CM_Sn` is not claimed.
  - It is not used on a virtual machine because it increases the CPU load there (`tear_free`).
  - picom 12.5 lost track of state because of windows that Wine creates only briefly, and the desktop stayed black.
- **On a virtual machine, X is made to draw in memory (ShadowFB).** On a virtual machine without a GPU, X reads back from the virtual graphics card's memory every time a window moves, and this is slow (`scripts/setup.sh`).

## Japanese input

- fcitx5 and Mozc are used. fcitx5 connects to Wine through XIM (X Input Method), and to GTK and Qt through their respective input modules.
- The supervisor manages startup and environment variables, and im-config is not used. This avoids affecting other sessions.
- The input mode is indicated by showing the fcitx5 icon in the XP notification area.
- As with XP's IME (Input Method Editor), text being composed appears inside the input field (XIM on-the-spot).
  - fcitx5 offers on-the-spot to XIM users only when `~/.config/fcitx5/conf/xim.conf` has `UseOnTheSpot=True`, so the supervisor writes it (unless the user has decided otherwise).
  - Wine passes the bottom edge of the caret line to fcitx5, and the candidate window appears below it (patch `winex11-external-xim-spot`).
  - xterm and similar programs stay over-the-spot as before.
- fcitx5 earlier than 5.1.13 (Debian 13 has 5.1.12) can leave an arrived request unprocessed until the next communication, and a Wine app that received focus froze in `XCreateIC`. The WM wakes fcitx5 by sending a meaningless message 0.15 seconds and 1 second after a focus change.

## Login screen

- The greeter is our own (C, cairo, Pango, GDK-Pixbuf). It does not run XP's logonui.exe or msgina.dll and only reads their resources (images and strings). The reason is to avoid running Microsoft code where passwords are handled.
  - The exception is Yesterdesk's own login screen, which runs the real LogonUI.exe of XP and of Windows 7 ([LOGIN-SCREEN.md](../../yesterdesk-shared/login/LOGIN-SCREEN.md)). It runs as a user without rights, in a Wine folder that only root can change.
- Text is drawn imitating GDI's placement, and the layout matches numbers measured on real XP screens.

## DPI

- As in XP, one value, `LogPixels`, decides the DPI (dots per inch). XP has no DPI virtualization and every app draws itself larger, so we stop Wine's image scaling (which blurs) and make the XP shell processes system DPI aware (patch `win32u-external-xp-dpi`).
- Things for which XP has its own rules, such as icon and cursor sizes, were measured on a real XP set to 96 to 216 DPI.
- Linux apps receive the same DPI through `Xft.dpi` and others.

## How we compare with real XP

- A VM (virtual machine) with real XP (Japanese SP3 and English SP3) is used as the reference. We compare public API values and screen pixels.
- We measure only numbers such as dimensions, colors and rules; XP's pixels themselves are not put in the repository.
- The tests are in `tests/`. The same probe runs on both real XP and Wine, and the results are compared ([testing.md](testing.md)).
- For controls and message boxes, the same window is shown on both real XP and the XP session, the pixels are compared, and the Wine side is made to match XP (patch `win32u-external-xp-bitmap-metrics`; the 5 patches from `win32u-external-xp-menu-bar` to `user32-external-xp-message-boxes`; for Windows 7, the 7 patches from `winex11-external-win7-shadow-rounding` to `win32u-external-win7-linked-fonts`).
