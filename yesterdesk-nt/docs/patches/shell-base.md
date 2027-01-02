# shell-base: Foundation for external shells

These patches cover:

- the `YESTERDESK_NT_EXTERNAL_SHELL` check
- APIs (application programming interfaces) that XP components call
- showing and switching windows in external-shell sessions
- programs that do not respond
- the screen saver and screen locking
- the session's environment variables
- a prefix (Wine prefix) shared by all shells

## `services-xp-scm-readiness`

Scope: every program (no opt-in)

services: signals the SCM (Service Control Manager) ready event that XP's explorer waits for.

## `setupapi-no-dock-station`

Scope: every program (no opt-in)

setupapi: answers that there is no docking station.

## `wuaueng-shutdown-update-check`

Scope: every program (no opt-in)

wuaueng: answers "no updates" to the update check at shutdown.

## `user32-destroy-reasons`

Scope: every program (no opt-in)

user32: adds `DestroyReasons`.

## `user32-sys-colors-temp`

Scope: every program (no opt-in)

user32: adds `SetSysColorsTemp`, which sets temporary system colors and brushes for the calling process only. `GetSysColor` and `GetSysColorBrush` return them.

XP's Display Properties uses `SetSysColorsTemp` to draw the color scheme preview (AshesTom).

`win32u-sys-colors-temp` makes the temporary colors also reach the things that win32u draws (`DrawCaptionTemp` and others).

## `winmm-expand-sound-paths`

Scope: every program (no opt-in)

winmm: expands environment variables in the sound paths of `PlaySound`. XP's sound settings use `%SystemRoot%\media\...`.

With this patch, XP's startup, logoff, error and other sounds play (AshesTom).

For a file name without a path (Windows 2000's sound settings use `chord.wav`), winmm opens the file from Media in the Windows directory if it is not found elsewhere. This is the same as Windows.

## `kernelbase-geo-friendly-name`

Scope: every program (no opt-in)

kernelbase: returns the English country name for `GEO_FRIENDLYNAME` and `GEO_OFFICIALNAME` of `GetGeoInfo`.

With this patch, XP's "地域と言語のオプション" (Regional and Language Options) opens (AshesTom).

## `include-external-shell-check`

Scope: —

include: adds the opt-in check and the check for the kind of the session's shell (XP, Windows 7, ReactOS, Windows 2000).

The code reads the environment variable only once per source file and remembers the result.

Before: the code read it thousands of times to draw one window frame, and that took about one third of the time of a resize.

## `explorer-external-shell`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

explorer: leaves the shell window and the endpoint to the external shell.

## `kernelbase-xp-shell-module-alias`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

kernelbase: resolves the name explorer.exe to the renamed XP shell.

kernelbase tells the Windows 7 shell that its own name is explorer.exe, because the Start menu's list of frequently used programs appears only under the name explorer.exe.

## `ntdll-external-comctl32-search`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

ntdll: makes programs load comctl32 from next to the executable file.

## `wow64-external-xp-shell-native`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`), XP's explorer only

wow64: does not tell the XP shell that it is running under WOW64 (the 32-bit-on-64-bit Windows layer).

## `user32-external-session-request`

Scope: `YESTERDESK_NT_SESSION_REQUEST`

user32: notifies the session of logoff and shutdown requests.

## `win32u-external-hold-unpainted-surface`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: does not put a newly shown top-level window on the screen until the window has finished painting (300 ms at most).

Before: XP's Start menu was painted after a white rectangle. It was white for 44 to 148 ms on an Atom N550.

Other behavior:

- While win32u holds a window back, winex11 does not make the X background of a visible popup black, and shows the screen underneath. Before: the screen turned black for a moment (about 35 ms) on Win+D.
- winex11 also does not give an X background to the other top-level windows. The positions of windows restored with Win+D or from the taskbar therefore do not turn black for a moment. This was widened during the check made when the change was imported.

Source: LunaticOS 0152

## `winex11-external-fading-popup-background`

Scope: external-shell sessions

winex11: a popup that fades in (a layered window) shows the screen until it has painted. This extends the X background rule of `win32u-external-hold-unpainted-surface` to layered popups.

Before: tips of the Windows 7 taskbar appeared as a black box for one frame.

Evidence: the tips were filmed at each change in a fresh Windows 7 session. Before, the tips of the Start button and of Show Desktop were black at their first appearance, and the tip of the volume icon was black each time.

## `win32u-external-shell-wallpaper-change`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: the process that sets the wallpaper or the pattern asks the external shell's desktop (Progman) to repaint.

Before: changing the theme in Display Properties did not change the desktop wallpaper until the next logon.

Other behavior:

- win32u also sends `WM_SETTINGCHANGE` (`SPI_SETDESKWALLPAPER`) to the shell window. XP's desktop, when it has no wallpaper, draws a wallpaper for the first time only after it receives this message.
- When only the position (`WallpaperStyle`) changes with the same picture, win32u counts again, `PaintDesktop` reads the wallpaper again, and the change appears immediately.

Source: LunaticOS 0153

## `user32-external-xp-shell-icon-file`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`), XP sessions

user32: reads the icons of `%SystemRoot%\explorer.exe` from XP's explorer (`C:\xp\xp-explorer.exe`).

Before: applying a theme turned the My Computer icon into the blank icon of Wine's explorer.

Source: LunaticOS 0154

## `user32-hung-windows`

Scope: `SwitchToThisWindow` applies to external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`). `EndTask` applies to all of Wine.

user32: keeps XP's taskbar from stopping on a program that does not respond.

`SwitchToThisWindow`, with the opt-in:

- A call for another thread's window makes the request without waiting.
- user32 reports a thread that does not answer `WM_NULL` within 200 ms to the proxy (`YesterdeskNtHungWindows`).
- A call made as Alt+Tab brings the window to the foreground regardless of the foreground rules.

`EndTask`:

- user32 implements `EndTask`.
- Before: `EndTask` was a stub, and "閉じる" (Close) on a taskbar button made XP's explorer crash.
- With the opt-in, the proxy shows "プログラムの終了" (End Program).

Wine's Task Manager:

- It ends tasks with `EndTask`.
- It does not list the proxy's ghost windows as items.
- It asks for icons with `SMTO_ABORTIFHUNG`.

Source: LunaticOS 0200

## `winex11-external-screen-saver-setting`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`): XP, Windows 7 and Windows 2000 sessions

winex11: in XP and Windows 7 sessions, keeps whether to use the screen saver, and the wait time, in the registry instead of in the X server.

Before: the choice made on the "スクリーン セーバー" (Screen Saver) tab of Display Properties (in Windows 7, the screen saver settings) got mixed with X's screen blanking.

The session starts the screen saver.

Source: LunaticOS 0158

## `user32-lock-work-station-request`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`), when `YESTERDESK_NT_LOCK_REQUEST` is set

user32, win32u: `LockWorkStation` asks the session to lock the screen by writing to the file that `YESTERDESK_NT_LOCK_REQUEST` points to.

Before: `LockWorkStation` was a stub.

Win+L is delivered to neither the shell nor programs.

Source: LunaticOS 0159

## `user32-external-whole-frames`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32, win32u: prevents the classic frame from being visible for a moment when switching windows.

Before: win32u draws the classic frame, and user32 draws the theme frame over it (`uxtheme-external-window-frames`). Between the two drawings, another thread of the same process put the window on the screen.

Behavior:

- For `WM_NCPAINT`, `WM_NCACTIVATE`, `WM_SETTEXT` and `WM_SETICON`, the window is not put on the screen until both drawings are finished (300 ms at most) (`tests/nc-activate-flash.c`).
- For changes of the title and the small icon, only the Luna title bar is drawn. Before, the whole frame was drawn twice (`tests/caption-change.c`).

Source: LunaticOS 0203

## `win32u-external-desktop-no-fullscreen-clip`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: does not treat XP's desktop as a full-screen program, and does not confine the cursor.

Before: at login, winex11 showed an invisible clipping window over the desktop and grabbed the pointer. The window stayed after the right-click menu released the pointer, and clicks on the desktop stopped arriving.

The patch excludes the windows of the shell window's thread (Progman, and the WorkerW of Win+D).

Source: LunaticOS 0205

## `ntdll-external-xp-no-stream-files`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`): XP and Windows 2000 sessions

ntdll: in XP and Windows 2000 sessions, rejects a name that has a stream (`Thumbs.db:encryptable`) as an invalid name, the same as a file system without streams (FAT) does.

Before: Wine allows `:` in names, so each time XP's shell32 wrote thumbnails, an empty `Thumbs.db:encryptable` was created in the Linux folder. This was fixed during the check made when the change was imported.

## `win32u-external-display-change-broadcast`

Scope: `YESTERDESK_NT_EXTERNAL_SHELL`

win32u: in an external shell, notifies all windows with `WM_DISPLAYCHANGE`, the same as Windows, when the screen mode changes outside Wine (`xrandr`, the Linux display settings, plugging or unplugging a monitor).

Before: Wine notified only the desktop window, and ReactOS's taskbar stayed at the previous screen width and position.

When a program changes the mode, windows are notified twice. The shell window treats this the same as one notification.

## `win32u-shell-standard-smoothing`

Scope: the XP, Windows 7 and Windows 2000 shells (with standard smoothing, or when smoothing is off)

win32u: in shell sessions, the prefix's setting takes priority over the fontconfig and X settings also when "標準" (Standard) smoothing is selected, the same as with ClearType.

Reason: the fontconfig of a session that logged on with ClearType keeps its subpixel order. Before: turning ClearType off in Windows 7's ClearType Text Tuner still left programs started afterwards with ClearType.

When font edge smoothing is off in the prefix:

- This is the case `FontSmoothing` 0, which is the Windows 2000 default.
- win32u draws text that does not specify a quality without smoothing, whatever fontconfig has selected.
- The sizes of MS UI Gothic that have embedded bitmaps use those bitmaps.
- Before: with smoothing off, fontconfig's choice stayed, so the text in the Windows 2000 taskbar and title bars was drawn with smoothing that had gray fringes.

The ReactOS prefix has smoothing off, but win32u still leaves the choice to fontconfig there, as before.

## `winex11-external-child-of-other-process`

Scope: external-shell sessions

winex11: in external-shell sessions, places a child window of another process's window (the preview in the screen saver settings; `.scr /p`) shifted by the size of the frame that Wine draws.

Before: the preview was shifted up and to the left of the monitor picture by the size of the frame.

## `user32-shell-desktop-pattern`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32: the desktop that the shell draws in its own process (`PaintDesktop`) also uses a pattern that another process set. The wallpaper was already read again before this patch.

Before: a pattern selected in Windows 2000's "画面のプロパティ" (Display Properties) appeared only in the preview.

Source: the problem was found by 0212 of PR #14 by yuyukkuri.

## `winex11-external-minimized-no-net-active`

Scope: external-shell sessions

winex11.drv: does not send `_NET_ACTIVE_WINDOW` for a window that is minimized in Win32.

Before: when Wine later re-activated an active window that Win+D (`SW_SHOWMINNOACTIVE`) had minimized, the WM (window manager) restored the window, as EWMH (Extended Window Manager Hints) specifies. The next Win+D then did not restore all windows.

## `server-external-starting-program-foreground-lock`

Scope: external-shell sessions

server, winex11.drv: a starting program cannot take the foreground if, after the program was created, the user pressed a key or button in another process. This is Windows' foreground lock.

A "starting program" is one that was created within the last 30 seconds and has never had the foreground.

winex11 maps the windows of such a program without activating them.

Before: when the user pressed the Start button right after starting a program, the program's first window took the X focus and closed the Start menu.

## `win32u-external-minimize-activates-next`

Scope: external-shell sessions

win32u: when the active window is minimized, activates the next window in Z order.

When the taskbar has the foreground, win32u does this when the top window is minimized, and passes the foreground as an internal change.

Before: the minimized window stayed active, and the keyboard reached no window.

## `server-external-hotkey-user-input`

Scope: external-shell sessions

server: gives the thread that receives a hotkey (`WM_HOTKEY`) the user input of that key's time, and records the key press as belonging to that thread's process.

Windows: a process that received a hotkey can set the foreground.

Before:

- ReactOS's Show Desktop (Win+D) gives the foreground to the desktop after it minimizes the windows.
- After a program had been activated from the taskbar, wineserver refused this request.
- The minimized program stayed in the foreground, no X window had the focus, and the second Win+D arrived nowhere.

## `winex11-external-foreign-active-window`

Scope: external-shell sessions

winex11.drv: when the WM activates a window that does not belong to Wine (a Linux window), winex11 does not give the Win32 foreground to the desktop window.

Before:

- In a Windows 7 X11 session, the proxy made a Linux window's frame the foreground window, and then Wine took the foreground away from it.
- The foreground was then the desktop window #32769, and there was no active window.
- Pressing the taskbar button of the active Mousepad did not minimize it.

## `winex11-external-pointer-leave`

Scope: shell sessions

winex11.drv: in shell sessions, when the pointer leaves a Wine window for a Linux window (`LeaveNotify`), sends a mouse move to that position.

Reason: X does not send Wine the movements over other clients' windows.

Before:

- The cursor stayed over the window that the pointer had left.
- The tooltip of an XP Quick Launch button stayed open over xterm. Even after a short hover, the tooltip opened after the pointer had left.

With this patch, the window that the pointer left receives `WM_MOUSELEAVE` and the tooltip closes, the same as on Windows (#43).

## `win32u-external-alpha-zero-layered`

Scope: external-shell sessions

win32u: in external-shell sessions, gives an empty shape to a layered window whose constant opacity is 0 (`LWA_ALPHA` of `SetLayeredWindowAttributes`). Nothing is drawn, and clicks go to the window underneath.

Before: the session's window manager does not provide `_NET_WM_WINDOW_OPACITY`, so the toolbar of Magnifier stayed after Magnifier shrank to the magnifying glass.

Opacity values 1 to 254 remain opaque.

Source: PR #44

## `ntdll-external-session-environment`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

ntdll: keeps the session's variables even when the shell rebuilds the environment variables (when an installer changed PATH and sent `WM_SETTINGCHANGE "Environment"`).

The session's variables are:

- `WINE*`
- `YESTERDESK_NT_*`
- the Linux variables that the supervisor listed in `YESTERDESK_NT_SESSION_VARIABLES`
- variables that the XP and 2000 shells do not know, such as `ProgramFiles(x86)`

Before: until the next logon, the background of XP's notification area icons turned black, and programs did not start from "ファイル名を指定して実行" (Run).

A variable that is deleted from the registry disappears.

## `ntdll-external-unix-dotnet-root`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

ntdll: passes a `DOTNET_ROOT` that was set for Linux .NET (also `DOTNET_ROOT_X64` and similar) to Windows programs as `WINE_HOST_DOTNET_ROOT`.

Before: the variable was passed unchanged, so Windows .NET applications searched only the Linux folder and reported that the runtime was not installed.

Linux applications receive the original value. A value that specifies a Windows path is passed unchanged.

## `win32u-external-activate-below-topmost`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: when choosing the window to activate after a window is closed (or minimized), puts ordinary windows before tool windows such as the taskbar and the desktop.

Before: closing a Task Manager that is set to stay always on top selected the taskbar, and no window became active. Pressing Alt+F4 next then showed "コンピュータの電源を切る" (Turn Off Computer).

## `win32u-end-menu-of-minimized-window`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: when a window is minimized, closes the menus that the window (including its child windows) opened.

Before: pressing Win+D with a menu open left only the menu on the desktop, and the next menu could not open.

Evidence: we confirmed on Windows 7 SP1 that the menu closes on Win+D, and does not close when another window only opens (Win+E).

## `ntdll-program-windows-version`

Scope: external shells (with a shared prefix)

ntdll: separates the Windows version shown to the user's applications (`ProgramVersion` in `HKCU\Software\Wine`) from the shell's version (`Version`).

- Programs in the `ShellPaths` folders get the shell's version.
- Other programs, and msiexec, get `ProgramVersion`.
- The per-application settings (AppDefaults) take priority.
- `w4w shared` writes the value. If the value does not exist, nothing changes.

## `win32u-external-layered-shadow`

Scope: external-shell sessions

win32u: on X11 without compositing, does not draw the translucent shadow of `UpdateLayeredWindow` windows.

Before: the shadow was a black band (Windows 7's Sticky Notes, and the ribbon menus of Paint and WordPad).

Pictures that are translucent as a whole (the icon being dragged) are drawn as before.

## `win32u-winex11-external-active-window-on-top`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u, winex11: a window that becomes active also goes to the top of the Win32 Z order. This excludes the window's own dialogs. The desktop window is not affected.

Before: only the window manager raised the window on the screen, and the Win32 order stayed old. The order of windows restored with Win+D changed.

winex11 no longer guesses the order from `Expose`, `EnterNotify` and `LeaveNotify` and moves windows. winex11 corrects the order only from actual mouse moves and clicks.

## `win32u-external-foreground-event`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

win32u: sends `EVENT_SYSTEM_FOREGROUND` also when a window that had remained its thread's active window returns to the foreground.

Before: the session's proxy did not learn of the click, and Win+D sometimes restored windows in an old order.

## `server-external-last-press-foreground`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

server: in shell sessions, the process that received the last key or button press can change the foreground window for the next 10 seconds (Windows' `SetForegroundWindow` rule).

The desktop window is excluded.

Before: opening an already open folder again from "ファイル名を指定して実行" (Run) or from the Start menu did not bring the folder to the front.

Source: LunaticOS L0057

## `dlls-external-screen-saver-question`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32, winex11: a program can refuse the session's screen saver, and start it.

- When the waiting time is over, `session/screen.c` runs `linux-desktop.exe --saver SECURE XID`. It marks the active window with a property and sends it `WM_SYSCOMMAND` with `SC_SCREENSAVE` (and `SCF_ISSECURE` with a password). `DefWindowProc` takes the property away, and the screen saver starts. If the property is still there, the program refused.
- A Linux window in front, no window, a disabled one, and a program that does not answer in 2 seconds do not keep the screen saver away.
- On Windows 7, a password required by policy (`ScreenSaverIsSecure`) means that no program is asked. XP asks then too.
- After a refusal the window is asked again after the same waiting time.
- A program that sends the message itself starts the session's screen saver (the word `saver` in `lock-request`).

Before: the session started the screen saver without asking, also over a film.

Evidence: `tests/saver-question.sh`, `tests/screen_guard.py`.

## `ntdll-external-locale-data`

Scope: a prefix that has the file

ntdll: the regional data comes from `yesterdesk-locale.nls` in the prefix, if it is there. Setup makes that file from the user's own `locale.nls` (`w4w/internal/regional`).

Before: Wine's own data, from the CLDR. Almost every locale had other dates, day names or separators than Windows.

Evidence: 17 values of 206 locales are the same as on Windows 7 SP1.

## `kernelbase-external-system-messages`

Scope: `YESTERDESK_NT_SHELL=win7`, and the XP session

kernelbase: the system's error messages are those of the user's own Windows. Setup copies them to `messages.dll` (from `kernel32.dll`) and `netmsg.dll` in `C:\w7` or `C:\xp`.

Before: Wine's own sentences, for example "Module not found." in place of "The specified module could not be found.", and no network messages.

Evidence: 3844 of 3846 messages are the same as on Windows 7 SP1. The other two (15023, 15024) show `%1!s!` in place of `%1`, only with `FORMAT_MESSAGE_IGNORE_INSERTS`.

## `ntdll-program-version-of-winemsiexec`

Scope: sessions (`ShellPaths`)

ntdll: `winemsiexec.exe` gets `ProgramVersion`, like `msiexec.exe`, so that the custom actions of a package find the same Windows as its conditions.

## `shell32-xp-about`

Scope: 32-bit programs in the XP session.

shell32, kernelbase: `ShellAboutW` calls the one in XP's own shell32.dll (`C:\xp\native\shell32.dll`), which gets version 5.1.2600 "Service Pack 3" from `GetVersionExW`.

Before: `winver` and Help > About showed Wine's dialog with "Running on wine-11.0" and the list of Wine's authors.

Windows: the dialog is shell32's own, with XP's banner, version, build and owner.

Evidence: `winver`, Notepad, Calculator, Paint and Registry Editor in the XP session. Windows 7's About is unchanged.

## `control-xp-wine-appwiz`

Scope: sessions where `control.exe` starts Control Panel items in the shell's rundll32.exe.

control: `appwiz.cpl install_gecko` and `appwiz.cpl install_mono` stay in Wine's `control.exe`, which keeps Wine's appwiz.cpl.

Before: they would go to XP's appwiz.cpl, which does not know them.

Evidence: `+loaddll` shows the builtin appwiz.cpl for both commands.

## `kernelbase-xp-error-report`

Scope: 32-bit programs in the XP session.

kernelbase, faultrep: an unhandled exception goes to `ReportFault` of XP's faultrep.dll before a debugger starts. A debugger starts only when `ReportFault` asks for one or could not show its window. Wine's own `ReportFault` returns `frrvErrNoDW`, because it shows none.

Before: Wine's "Program Error" window and the "Wine Debugger" console opened.

Windows: XP shows the error reporting window of `dwwin.exe`.

Evidence: a program with a page fault shows XP's window and ends after Close. The policy `DWNeverUpload` removes the Send button.

## `shell32-assoc-getkey`

Scope: every program (no opt-in)

shell32: `IQueryAssociations::GetKey` returns the key of the class.

Before: it was a stub, and `OpenURL` of ieframe.dll said "Unable to open Internet Shortcut".

Evidence: `tests/ie-calls.c`. A `.url` file opens the Linux browser.
