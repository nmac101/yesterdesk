# The session of Windows 7

## Session

With `"shell": "win7"` in session.json (`~/.config/yesterdesk-nt/win7-session.json`), the supervisor behaves as follows.

### Startup

- The supervisor starts `C:\w7\w7-explorer.exe` and uses `w4w win7 stage`. The Welcome screen is the Windows 7 one (see "Cursors and logon screen" below).
- The supervisor sets `YESTERDESK_NT_SHELL=win7`. The Wine patches made only for Windows 7 take effect only when this variable is set (`server-external-stored-dacl`, `ntdll-external-win7-readonly-folders`, `dlls-external-win7-start-button`, `shell32-external-win7-notify-icon`, and part of `dlls-external-win7-keys-folder-windows`).
- Autostart: the session starts the programs in the Run keys (all users 64-bit and 32-bit, and the user) and in the "Startup" folder 1 time at each logon (Wine `wineboot-win7-session-info`; before the patch, only RunOnce ran). Sticky Notes that are open at logoff open again at the next logon.

### Linux windows and tray icons

- Linux windows group into one taskbar button per application (`WM_CLASS`), because the proxy gives the windows an AppUserModelID.
- For an application that is in the Start menu:
  - The jump list shows that application's title and icon.
  - The user can pin it with "タスク バーにこのプログラムを表示する" (Pin this program to taskbar) and start it from the pinned button.
  - `session/linux-apps.c` writes the name, command and icon to `C:\xp\linux-apps\relaunch.tsv`. The proxy attaches them to the same window properties as the Windows 7 shell32 uses (the AppUserModel RelaunchCommand, RelaunchIconResource and RelaunchDisplayNameResource). Before this, the title was "proxy".
- Linux tray icons (StatusNotifierItem and XEmbed) appear in the Windows 7 notification area (Wine `shell32-external-win7-notify-icon`).

### About box, sound and input

- "About" (`ShellAbout`) opens the Windows 7 version in every program (Wine `comctl32-win7-shell-controls-in-programs`, `kernelbase-win7-about-version`). If the registry has no user name, `w4w win7` puts the login name there.
- Sound: as in the XP shell, the session plays the sound scheme sounds at logon, logoff and shutdown (power off and restart) (`session/playsound.c`).
  - The first logon after boot plays the Windows 7 startup sound (from `imageres.dll`). It does not play if "Play Windows Startup sound" is turned off in "Sound".
  - The second and later logons play the logon sound.
- Message boxes and MessageBeep play the scheme sounds (Wine `message-beep-sound-scheme`; before the patch, the X bell).
- Japanese input is fcitx5 + Mozc, the same as in the XP shell. The input mode (such as "あ" (hiragana)) appears in the notification area. In Wine applications, conversion happens inside the window.
- Shortcuts that Windows applications create in the Start menu appear under "All Programs".

### File open and save dialogs

- Windows applications (64-bit and 32-bit) get the Windows 7 dialog.
  - The Windows 7 shell32 and explorerframe draw the list.
  - The dialog frame is Wine's comdlg32, changed to the same size, layout and font as Windows 7.
  - The top row has back and forward, the breadcrumb address bar (the ▸ of each folder lists the folders inside it, and clicking an empty spot lets the user type), refresh and the search box. They are drawn with the same components as on a real machine (Wine `comdlg32-external-win7-item-dialog`).
- Search filters the current folder by name. A real machine searches the Windows Search index, but the prefix has no such index.
- The folder that opens first is the "Documents" folder. A real machine opens the Documents library; the library list needs Windows Search components.
- Applications that use the old-style dialog, such as Notepad, also get the Windows 7 list (Wine `comdlg32-view-activate`, `comctl32-foreign-imagelists`).
- Linux applications (GTK 3, GTK 4, Qt) use their own dialogs.
- In both kinds of dialog, "Documents" (`H:`) is the Linux home directory, and files with Japanese names can be opened and saved.

### Keys

The Windows key, Ctrl+Esc (also from Linux windows), Win+R, Win+E and Alt+Tab work.

### Taskbar

- Right-clicking the taskbar and opening "Properties" lets the user change "Use small icons" (a taskbar 30 px high) and "Taskbar buttons" (Always combine, hide labels / Combine when taskbar is full / Never combine), as on a real machine.
  - "Apply" or "OK" changes the taskbar immediately. Maximized windows (both Wine and Linux windows) also readjust to the new work area (Wine `winex11-external-workarea-refresh`, `win32u-broadcast-notify-strings`, `user32-dm-reposition`).
  - The settings stay in the prefix registry (`TaskbarSmallIcons` and `TaskbarGlomLevel` under `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced`) and remain in the next session.
  - The buttons of Linux windows also become labeled buttons.
- Quick Launch: as on a real machine, right-click the taskbar, choose "Toolbars" → "New toolbar", and select `%APPDATA%\Microsoft\Internet Explorer\Quick Launch`. The toolbar then appears on the taskbar.
  - Turning off "Show text" and "Show title", unlocking the taskbar and moving the toolbar to the left gives the form used up to Vista.
  - Right after the move to the left, the Quick Launch band takes the remaining width and the running applications are pushed to the right end, as on a real machine. Dragging the grip of the running applications band to the left restores the normal width (saved at logoff).
  - The folder contains "Show desktop" and "Switch between windows", as for the Windows 7 default user. The prefix places them only once, from files extracted from the ISO. EXTRACT_VERSION 6.
  - The toolbar is saved at logoff and remains in the next session.
  - The second use of "Show desktop" restores the windows, and the last used window returns to the front (Wine `win32u-external-other-process-placement`).
  - The folder selection dialog has "フォルダー:" (Folder:) and "フォルダーの選択" (Select Folder), as on a real machine. It expands typed text such as `%APPDATA%` and accepts the typed folder (Wine `comdlg32-item-dialog-windows-browser`, `comdlg32-external-win7-item-dialog`).
- Pinning: right-clicking a taskbar button and choosing "タスク バーにこのプログラムを表示する" (Pin this program to taskbar) keeps both Windows and Linux applications on the taskbar, and the user can start them from there (they remain after logoff).
  - The default pin is Explorer (a real machine also pins Internet Explorer and Windows Media Player. Here Internet Explorer is in the Start menu only, because web links open in the Linux browser).
  - A real machine adds the default pins at the first logon. Therefore `w4w win7 stage` puts `C:\w7\taskbar-pin.exe` (`session/taskbar-pin.c`; it runs the "タスク バーに表示する" (Pin to Taskbar) verb `taskbarpin`) into RunOnce only 1 time, and the pin is added at the next logon.
  - The pinned Explorer opens the Libraries window, and that window groups into the pinned button.
  - "Explorer" under "Accessories" in the Start menu also exists, as on a real machine (`apps/shortcuts.json`). Both open the shell (`C:\w7\w7-explorer.exe`).
- The bright glow in the empty area of the task list (with large icons) is the same as on a real machine (the Windows 7 TaskBand2 component; it does not appear with small icons).
- The window list shown when pointing at a taskbar button looks the same as on a real Windows 7 Basic. The project answers the shell that there is no desktop composition (Wine `dlls-external-win7-keys-folder-windows`).

### Folder windows

- Folders open in Windows 7 folder windows, both from Windows applications and from Wine's own programs (`wine explorer C:\PATH`, `wine start C:\PATH`) (Wine `dlls-external-win7-open-folders`).
- The heights of the address bar and search box of folder windows are the same as on a real machine (Wine `uxtheme-min-part-size`).
- The navigation pane is the same as on a real machine:
  - Downloads, Desktop and Recent Places under "Favorites" (`user-profile.exe` of the prefix creates these links, with Japanese names, in the Links folder).
  - An icon for each library (Wine `xmllite-random-access`).
- `user-profile.exe` also makes the Windows 7 shell32 create the default libraries (Documents, Pictures, Videos, Music).
- When Downloads is a link to a Linux folder, the project does not put a desktop.ini there, so its icon is an ordinary folder.
- Places that show icons at a size other than the original, such as the details pane, shrink them by area averaging, as Windows 7 does (Wine `windowscodecs-fant-scaling`).

### Controls, fonts and window appearance

- The list view (Explorer theme) and the menu bar highlight the item under the mouse, as on a real machine. The menu bar text of a disabled window is gray (Wine `comctl32-external-win7-listview`, `win32u-themed-menus`).
- Japanese text in Tahoma (MS Shell Dlg 2) and similar fonts has the same size and glyph shapes as on a real machine. 8 pt dialog text is the 12 px bitmap of MS UI Gothic (Wine `win32u-external-win7-linked-fonts`).
- Text files show "テキスト ドキュメント" (Text Document) in the Type column (the MUI string of the Windows 7 Notepad; Notepad itself is Wine's).
- Alt+Tab has the Windows 7 Basic form.
  - The project draws it with the `AltTab` class of the Windows 7 theme (background, frame of the selected item, title font and color).
  - The size and arrangement match a real Windows 7 SP1 machine (7 items per row, and as many rows as fit in the work area).
  - "Desktop" is at the end of the first row. Selecting it minimizes all windows. Windows 7 can restore the windows after showing the desktop, but here the user restores each window individually.
- Window frames and caption buttons have the same size as in Windows 7 Basic (frame 8 px; minimize, maximize and close buttons 31x17; Wine `uxtheme-padded-border-caption-buttons`; compared pixel by pixel with Notepad at the same position and size on a real Windows 7 SP1 machine).
- Windows that cannot be resized, such as dialogs and message boxes, also have the same 8 px frame if they have a caption, as on a real machine (Wine `win32u-win7-caption-frames`; the widened frame cannot be used to resize the window).
- Windows of pre-Vista programs, and the Classic look, have the 3 px dialog frame, as on a real machine.
- Tool windows also draw a small caption with the style (square corners; the close button hit test is also the same as on a real machine). `WM_GETTITLEBARINFOEX` returns the button positions and states as on a real machine (Wine `user32-themed-caption-button-widths`, `user32-win7-title-bar-info`).
- The frame hit test (where grabbing resizes the window, and the extent of the corners) is also the same as on a real machine (Wine `uxtheme-themed-frame-hit-test`).
- For programs targeting Vista or later, `GetSystemMetrics` returns SM_CXFRAME as 4, without the padding, and SM_CXPADDEDBORDER as 4, as on a real machine. For older programs it returns 8 and 0 (Wine `win32u-uxtheme-win7-metrics-as-given`).
- Control Panel applets (such as "Date and Time") show the applet's icon in the caption and have a taskbar button, as on a real machine (Wine `shell32-win7-rundll-window`).
- Menus (menu bar and popup) are drawn with the Windows 7 theme (Wine `win32u-themed-menus`, `winex11-external-win7-shadow-rounding`). The item sizes, text positions and shadow are the same as on a real machine pixel by pixel (except the ClearType colors).
- As in the Windows 7 default, keyboard cues are hidden, and access key underlines appear only while the user is using a menu with Alt or F10.
- System icons (the default application icon; the error, warning, information and question icons of message boxes; the shield) are those of Windows 7. The project places the Windows 7 user32.dll at `C:\w7\res\user32-w7.dll` only as data, and Wine's user32 reads the icons from it (Wine `user32-external-win7-system-icons`). The project renames the file so that it is not confused with Wine's user32.
- Message boxes have the Windows 7 form (white background, a button strip at the bottom, right-aligned buttons). The pulsing of the default button and the glow of the progress bar are also the same as in Windows 7 (Wine `user32-external-win7-message-boxes`).
- The text in the right column of the Start menu is drawn only 1 time, as on a real machine (Wine `user32-external-dt-prefixonly`).
- The controls of Windows applications (Wine's Common Controls 6) match Windows 7 in drop-down lists, status bars, tabs, progress bars, edit frames, track bars, list views (details view, Explorer theme selection and column lines), the dotted focus rectangle and text positions (Wine `comctl32-external-win7-control-details`, `comctl32-external-win7-listview`).
- With multiple monitors, the wallpaper is drawn per monitor, as on a real machine (PaintMonitor of Wine `dlls-win7-shell-imports`).
- In a Japanese prefix, the project sets the default font of Notepad (Wine's) to "ＭＳ ゴシック" (MS Gothic) 12 point, the same as the Notepad of Japanese Windows 7 (it does not change a font that the user chose). Wine's default (System) has no Japanese characters, and on a Linux without Japanese fonts they appeared as boxes.

### Start menu search

- Typing in the Start menu search box searches programs and Control Panel items by name. Enter or a click on an item opens it.
- The box appears because of `CurrentVersion` in `HKLM\Software\Microsoft\Windows Search` (the project does not include the Windows Search service; w4w writes only the value).
- The `search:` and `search-ms:` protocols, and the explorerframe object that opens them, are the registration of the `microsoft-windows-search-explorer` component (`registry-settings.reg`).

### URLs

- URLs (http, mailto, search-ms: and so on) open through the desktop "Internet" folder (CLSID_Internet), as in Windows 7, whether they come from ShellExecute, "Run" or a link.
- http opens the Linux browser through winebrowser.
- Wine's ieframe provides the folder only in a Windows 7 session (Wine `dlls-win7-folder-window-modules`; before the patch, every URL gave "not found").

### Shutting down

"Shut down" in the Start menu, and "Log off" and "Restart" in the menu next to it, end the session. As in the XP shell, shutdown and restart run `shutdown_command` and `reboot_command` of session.json.

### Patches

The Wine patches added for the Windows 7 shell are in `wine/patches/win7-shell` and `wine/patches/win7-control-panel` ([patches.md](../patches.md)).
