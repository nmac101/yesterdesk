# win7-control-panel: Windows 7 Control Panel and User Accounts

These patches serve two purposes:

- They support the Windows 7 Control Panel and its applets (Date and Time, Power Options, System, Display, Device Manager, Region and Language, Fonts, Internet Options and others).
- They connect Windows 7 "User Accounts" and user switching to Linux accounts.

## `dlls-external-start-menu-keys`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`). The button's pushed state applies with `YESTERDESK_NT_SHELL=win7`.

comctl32, win32u: in the Windows 7 shell, the Windows key (and Ctrl+Esc) opens the Start menu every time, and closes the Start menu if it is open.

Pushed state of the Start button:

- The taskbar puts the Start button into the pushed state, gives the Start button the focus, and treats the pushed state as "the menu is open".
- Before: in Windows 7, a button leaves the pushed state when it loses the focus (confirmed by hooking on the reference machine). The Wine button stayed pushed. The next key press then closed a menu that was not open. Every second key press did nothing. master had the same bug.
- The button now releases the pushed state on WM_KILLFOCUS.
- When the open menu receives the Windows key, it sends the task list without moving the foreground. This was fixed during the check of the import.

Foreground target (all shells):

- The task list of the Windows key and Ctrl+Esc (`win32u-external-task-list-keys`) gives the foreground to the visible top-level window among the shell hook windows (the taskbar).
- Before: SystemTray_Main, the hidden window of the ReactOS notification area (stobject), was registered first and received the foreground. After Esc closed the Start menu, Ctrl+Esc then reached no window until the user clicked.

When the Windows key counts as pressed alone:

- The Windows key counts as pressed alone only if the desktop has no other key or button event between the press and the release. The patch remembers, together with the press, the desktop's keystate_serial, which the server counts.
- Before: when Win+D activated a window of another process, the release went to that process. Only the press stayed recorded in the first process. A release that arrived there later looked like a lone Windows key, because D had been pressed twice and the toggle bit of that other key had returned to its original value. The Start menu then opened.

XP Start menu:

- A Windows key released inside the XP Start menu (DV2ControlHost) sends the task list without taking the foreground, as in Windows 7.
- Before: giving the foreground to the taskbar first closed the menu, and the taskbar then opened the menu again. The second press of the Windows key did not close the menu.

## `dlls-win7-devices-and-printers`

Scope: every program (no opt-in)

cfgmgr32, combase, kernelbase, ntdll, ole32, rpcrt4, setupapi, winspool: support for Windows 7 "Devices and Printers". The patch covers:

- The root of the device tree (`HTREE\ROOT\0`), and child, sibling and parent.
- The properties of the root (the computer's container). A device without a container belongs to the computer's container.
- The state of a device node.
- Class keys and class properties.
- The list of property keys.
- Private namespaces (boundary descriptors).
- Accepting CoSetProxyBlanket.
- CoDisconnectContext, CoCancelCall and WinSqmAddToStreamEx.
- NDR (Network Data Representation) correlation expressions (FC_EXPR).
- The contents of printer change notifications (rereading all entries).
- Server values (Architecture and others) on a print server handle.

Evidence: the properties of the root and of devices were confirmed on the reference machine. This was fixed during the check of the import.

- A private namespace is known by its name and its boundary, with the boundary's SIDs. Two namespaces with the same name and other boundaries are separate.
- `NAME\object` works only in a process that created or opened the namespace, and only until the process closes it.
- `CreateBoundaryDescriptorA`, `CreatePrivateNamespaceA` and `OpenPrivateNamespaceA` exist.
- Limit: a closed namespace lives until its last object is closed, also with `PRIVATE_NAMESPACE_FLAG_DESTROY`.
- Limit: the creator of a namespace is not checked against the boundary's SIDs.
- `CM_Get_DevNode_Status` gives `CR_NO_SUCH_DEVNODE` for a removed device.
- `CM_Locate_DevNode` finds every device of the registry. Before, it found only the devices that the process had already listed.

## `user32-win7-calculate-popup-position`

Scope: all

user32: makes `CalculatePopupWindowPosition` follow the rules measured on Windows 7 (work area, the way of moving the window that keeps the aligned edge, the way of avoiding the exclusion rectangle, `TPM_WORKAREA`, invalid flags).

Before: the Windows 7 volume flyout overlapped the taskbar.

Evidence: has tests. All 1260 measured combinations match.

## `win32u-win7-dialog-keyboard-cues`

Scope: Windows 7 shell (all server fields)

win32u, user32, server: in the Windows 7 shell, the dialog manager sends `UIS_INITIALIZE` to the top-level dialog after `WM_INITDIALOG`. `DefWindowProc` shows or hides the keyboard cues (focus rectangle, access key underlines) depending on whether the last input was a key or the mouse. The server remembers the type of the last input. `hide-keyboard-cues` extends this to every shell.

## `comctl32-win7-trackbar-focus-cues`

Scope: Windows 7 shell

comctl32: in the Windows 7 shell, the trackbar focus rectangle obeys `UISF_HIDEFOCUS`.

Before: a volume flyout opened with the mouse showed a dotted rectangle.

## `kernelbase-calendar-date-functions`

Scope: every prefix (Wine prefix); the formats apply to ja-JP

kernelbase, kernel32: adds the calendar functions that Windows 7 uses.

- Functions used by "Date and Time" (timedate.cpl): `ConvertSystemTimeToCalDateTime`, `ConvertCalDateTimeToSystemTime`, `UpdateCalendarDayOfWeek`, `GetCalendarDateFormat(Ex)`, `IsTimeZoneRedirectionEnabled`.
- 9 Vista calendar functions used by the month calendar (the clock flyout): AdjustCalendarDate, GetCalendarDaysInMonth, GetCalendarWeekNumber and others.
- Return values, argument order, ranges and errors are as measured on Windows 7.
- GetCalendarDateFormatEx and UpdateCalendarDayOfWeek work from year 1.
- The ja-JP date formats (no day of the week in the long date, short date `yyyy/MM/dd`), abbreviated month names ("1"), and the enumeration and abbreviated forms of Japanese eras are the same as in Windows 7. `gg` in GetDateFormat no longer makes the era appear twice.

Before: without these functions, timedate.cpl could not load and the flyout had no calendar.

Evidence: has tests.

## `wkscli-logoncli-forwarders`

Scope: every prefix

wkscli, logoncli: adds the DLLs that Windows 7 split out of netapi32, as forwards to netapi32 (the same way as samcli and srvcli).

Before: `NetGetJoinInformation` and `DsGetDcNameW`, which Windows 7 "Date and Time" delay-loads, failed.

## `ntdll-win7-module-activation-context`

Scope: Windows 7 shell

ntdll: in the Windows 7 shell, a DLL that has no manifest of its own keeps the activation context that was active when the DLL was loaded (behavior measured on Windows 7).

Before: the link in "Date and Time" (a Common Controls 6 SysLink) could not be created.

## `comctl32-win7-propsheet-page-font`

Scope: Windows 7 shell

comctl32: in the Windows 7 shell, each property sheet page is sized in units of the font of that page's own template (`DS_SETFONT` for Common Controls 6, `DS_SHELLFONT` for Common Controls 5). This rule was measured on Windows 7.

Before: a page with a font larger than the sheet's font was cut off.

## `shell32-win7-cpl-messages`

Scope: Windows 7 shell

shell32: in the Windows 7 shell, `Control_RunDLL` sends messages to an applet in the same order as Windows 7:

- `CPL_STARTWPARMSW` only when there are parameters.
- If the result is 0, `CPL_STARTWPARMSA`.
- If neither opens the applet, `CPL_DBLCLK`.

## `shlwapi-win7-registry-ordinals`

Scope: every prefix

shcore, shlwapi: adds shlwapi ordinals 630 and 631 of Windows 7, with the behavior measured on Windows 7.

- Ordinal 630 is `SHRegGetBoolValueFromHKCUHKLM`. If HKCU has the value, that value alone decides. Otherwise HKLM decides. Otherwise the default applies. The values are "1"/"yes"/"true" and "0"/"no"/"false".
- Ordinal 631 is `SHRegSetValue`.

Before: "Date and Time" uses ordinal 630 to decide whether to add the "Internet Time" tab. Ordinal 630 led to a different function, and the tab did not appear.

## `win32u-win7-caption-frames`

Scope: Windows 7 shell

win32u, uxtheme: in the Windows 7 shell, while visual styles are active, top-level windows with a caption (dialogs, message boxes) of programs built for Vista or later (subsystem version 6 or higher) get a frame of sizing-frame width, even without WS_THICKFRAME. The width is 8 pixels including padding, and 30 at the top.

- Old programs, and all programs in the Classic style, keep the dialog frame (3 pixels).
- The widened frame does not resize the window (HTBORDER).

Evidence: the values are as measured on Windows 7 with probes linked as 6.1 and 4.0, for the window rectangle, client area and AdjustWindowRectEx of windows of each style.

## `user32-win7-title-bar-info`

Scope: Windows 7 shell

user32, uxtheme, win32u: in the Windows 7 shell, DefWindowProc answers `WM_GETTITLEBARINFOEX`.

- In Windows 7 Basic, the answer holds the drawn positions of the buttons (31x17) and their states (visible 0x8, disabled 0x1, absent 0x8000). The title bar starts to the right of the icon and is 1 pixel lower than the caption.
- In the Classic style, the answer holds the title bar and states of `GetTitleBarInfo`, plus a rectangle per button: the SM_CXSIZE rectangle enlarged by 1 pixel.
- `GetTitleBarInfo` starts at the frame when there is no system menu.

Before: DefWindowProc did not answer (all values 0).

Evidence: the results are the same as on a real Windows 7 machine (`tests/title-bar-info.c`).

## `uxtheme-themed-frame-hit-test`

Scope: XP and Windows 7 shells

uxtheme, win32u: in the XP and Windows 7 shells, while styles are active, makes the frame hit testing match real Windows.

Resizable windows, at the caption:

- XP resizes where the style's "sizing template" (CAPTIONSIZINGTEMPLATE; in Luna it follows the rounded corners) applies.
- Windows 7 resizes a tool window by the sizing template. It resizes other windows outside the margins of the sizing template, and the margins decide whether the point is a corner.

Other frame areas:

- The left and right frames below the caption have no corners.
- The corners of the bottom frame are 18 and 17 px.
- On a fixed frame, the frame beside the caption also counts as caption.
- The corners of a thick frame without WS_BORDER are counted from the actual frame width.
- The title bar of `GetTitleBarInfo` is shifted by caption height −1 only when an icon is drawn (the window has WS_SYSMENU and does not have WS_EX_DLGMODALFRAME).

Before: Classic hit testing applied. The corners extended 29 px down the left and right frames, and the area beside the icon on the bottom row of the caption was HTNOWHERE.

Evidence: the hit-test maps are identical, row by row, to those of real XP and Windows 7 machines (`tests/frame-hit-test.c`).

## `shell32-win7-rundll-window`

Scope: Windows 7 shell

shell32: in the Windows 7 shell, does the following for a Control Panel applet, as measured on Windows 7 "Date and Time":

- Makes a hidden "RunDLL" window, which has the applet's icon, the owner of the applet.
- Sets the applet's icon as the small icon of #32770 (the icon appears in the caption).
- Adds WS_EX_APPWINDOW to the top-level window below the hidden window (the window appears on the taskbar).

## `powrprof-power-plans`

Scope: all (only a Windows 7 prefix has the data)

powrprof: implements the power plan functions that Windows 7 Power Options uses.

- Functions: reading and writing with `PowerEnumerate`, `PowerReadACValueIndex` and others; `PowerGetActiveScheme` and `PowerSetActiveScheme`; name, description, unit, range and choices; `PowerRestoreIndividualDefaultPowerScheme`.
- The values are in the registry under `Control\Power`, as in Windows 7 (the defaults in `PowerSettings` and the plan values in `User\PowerSchemes`). Names and units are read from the user's powrprof.dll.mui.
- `PowerReadACValue` and `PowerReadDCValue` return the `SettingValue` of the "possible value" that the plan's index selects, with its type. The plan personality is the REG_BINARY GUID of the default plan ("favorite plans" on the Power Options page).
- A plan that is changed for the first time is first copied to `User\Default\PowerSchemes`. "Restore default plan" restores from that copy.

Before: most functions were stubs, and the advanced settings were empty.

## `shell32-win7-power-options`

Scope: Windows 7 sessions

shell32: in a Windows 7 session, "Power Options" without arguments (`control powercfg.cpl`) opens the powercpl.dll page in the Control Panel window if that page is registered. Otherwise it opens as `powercfg.cpl,,3` (advanced settings).

Before: it tried to open a page in the Windows 7 Control Panel window, and nothing appeared.

## `netjoin-licensing-check`

Scope: all

netjoin: adds netjoin.dll and `NetpDomainJoinLicensingCheck`, which Windows 7 netid.dll (the "Computer Name" tab of System Properties) imports. As measured on Windows 7 Professional, the function returns 0 regardless of the arguments and writes nothing.

Before: netjoin.dll did not exist, and the tab did not appear.

## `netapi32-name-validate`

Scope: all

netapi32: implements `NetpwNameValidate`.

- It judges the following as measured on Windows 7: the forbidden characters for each name type (1 to 13), the length limits, empty names, names that consist only of dots and spaces, and the flags.
- It returns 0 for a valid name, `ERROR_INVALID_NAME` for an invalid name, and `ERROR_INVALID_PARAMETER` for an unknown type or flag.

Before: the function was a stub, and OK in the Windows 7 "Computer Name/Domain Changes" dialog crashed.

## `ntdll-win7-system-properties-comctl32`

Scope: Windows 7 sessions

ntdll: in a Windows 7 session, Windows 7's own programs also use Windows 7 Common Controls 6.

- "Windows 7's own programs" are .exe files that are not Wine's and that are in the Windows directory, in `C:\w7`, or in Windows NT and Microsoft Games under Program Files.
- The "Windows 7 DLLs" of `ntdll-external-win7-comctl32` are likewise limited to the same places and to System under Common Files. Reason: .NET Windows Forms uses the manifest of its own DLL for the whole program, and creating a button with Windows 7 Common Controls crashed.
- The sheet and the pages of System Properties (`SystemProperties*.exe`), including pages created by netid.dll, which has its own manifest, use the same Common Controls.
- Calculator, Paint, WordPad and the games installed into the prefix work.
- `C:\windows\Temp` and `C:\windows\Installer` are excluded. Reason: installers that run as administrator extract their own UI programs there, and those programs crashed with Windows 7 Common Controls.

Before:

- The sheet used Wine's Common Controls and the pages used Windows 7 Common Controls. Wine's PropertySheetW crashed when it tried to copy the pages.
- Calculator exited after calling ordinal 392, which Wine's comctl32 does not have.

## `ntdll-win7-comctl32-builtin-programs`

Scope: Windows 7 shell

ntdll: a program that loads comctl32 as builtin (a Wine program in a Windows 7 session, for example control.exe) keeps Wine's Common Controls 6, even when a Windows 7 DLL asks for Common Controls 6.

Before: `ntdll-external-win7-comctl32` redirected to the Windows 7 one, Wine's version 5 was loaded, there was no Edit, and the mouse "Hardware" tab was empty.

## `user32-win7-stretch-keeps-alpha`

Scope: Windows 7 sessions

user32: in a Windows 7 session, when `LoadImage` loads a 32-bit bitmap at a different size and the mode is not `HALFTONE`, it shrinks the bitmap by repeating pixels and keeps the alpha (as measured on Windows 7).

Before: the alpha was lost. The pictures in the Windows 7 Control Panel window (shell32's DirectUI) became transparent, and the window was empty.

## `slc-genuine-local`

Scope: all

slc: adds the following functions, which the Windows 7 "System" page (systemcpl.dll) imports. The types follow the SDK (software development kit) documentation.

- `SLIsWindowsGenuineLocal`.
- `SLGetSLIDList`, `SLGetPKeyInformation` and `SLGetProductSkuInformation` (they return `SL_E_RIGHT_NOT_GRANTED`, like Wine's other licensing queries).
- `SLRegisterEvent` and `SLUnregisterEvent` (success).

Before: the functions were missing or were stubs that raised exceptions, and the page's window crashed.

## `control-win7-system-page`

Scope: Windows 7 sessions

control: in a Windows 7 session, if Windows 7 systemcpl.dll exists, `control system` opens the "System" page (`shell:::{BB06C0E4-D293-4f75-8A90-CB05B6477EEE}`) in explorer.exe, as Windows 7 does. "Properties" of "Computer" in the Start menu launches `control system`.

Before: the command was passed to `Control_RunDLL`, and nothing opened.

## `rundll32-shell32-entry-points`

Scope: Windows 7, ReactOS and Windows 2000 sessions

rundll32: in Windows 7 and ReactOS sessions, when an entry point that Wine's shell32 does not have is requested, rundll32 runs the same command line again with a copy of Wine's rundll32 that the prefix places. The copy's name makes it use the shell's own DLLs.

- The missing entry points include `Options_RunDLL` (Control Panel "Folder Options", and Windows 7 "Taskbar and Start Menu").
- Windows 7 uses `C:\w7\w7-rundll32.exe` (64-bit, `w4w win7 stage`).
- ReactOS uses `C:\ros\ros-rundll32.exe` (32-bit, `w4w reactos stage`).
- Why a copy: Wine environment variables cannot switch the DLLs, because a child process does not keep the Windows-side environment in its Unix environment.
- In a Windows 2000 session, all shell32 entry points run with `C:\win2k\win2k-rundll32.exe` (32-bit, `win2k.py`). This matches XP's rundll32 using XP's shell32. Windows 2000 "System" crashed with Wine's shell32.

Before: "entry point not found", and nothing opened.

## `shell32-win7-applet-name`

Scope: Windows 7 shell

shell32: in a Windows 7 session, the name in a Control Panel item's `"file.cpl",name` only selects the applet. The name is not passed to the applet as an argument.

Before: "Advanced power options" received the name as an argument, tried to open a page in the Windows 7 Control Panel window, and nothing opened. Without the argument, the advanced settings of `shell32-win7-power-options` open.

## `setupapi-bidi-localized`

Scope: all (new functions only)

setupapi: provides `pSetupIsBiDiLocalizedSystem(Ex)` (whether the language reads right to left), which returns FALSE.

Before: devmgr.dll of the Windows 7 mouse and keyboard "Hardware" tabs imports the function, and startup stopped.

## `comctl32-win7-listview-double-buffer`

Scope: Windows 7 shell

comctl32: in a Windows 7 session, a list view with `LVS_EX_DOUBLEBUFFER` paints its background when it draws, even without an erase.

Before: the list view drew over the previous contents of the window, and the Sound level meters became a dark color.

## `win32u-shell32-win7-applet-position`

Scope: Windows 7 shell

win32u, shell32: in a Windows 7 session, Control Panel items (Date and Time, Mouse and others) open at the default position, as on a real machine. Each one is offset 39px to the right and 25px down, and the position wraps back when it passes 1/4 of the work area.

Before: the items opened at the top left of the screen.

## `setupapi-input-devices`

Scope: devices: XP, ReactOS, Windows 7 and Windows 2000 shells. Functions: all.

setupapi, cfgmgr32, newdev, advapi32, shell32: shows the Linux mouse and keyboard on the mouse and keyboard "Hardware" tabs, as devices with the hardware IDs and properties measured on Windows 7.

- The devices are matched against the shell's msmouse.inf, keyboard.inf and input.inf.
- The patch provides the functions that the Device Manager pages use (class and device properties, hardware profiles, class install parameters, `SetupDiLoadDeviceIcon` and others).

Before: the list was empty, and the properties stopped at an unimplemented function.

- `SetupDiLoadClassIcon` accepts a NULL `LargeIcon` and gives the index of the mini-icon.
- `SetupDiGetClassBitmapIndex` gives the documented index of the class. For another class it gives 18 and `ERROR_NO_DEVICE_ICON`.

## `dtpb-unhandled-parent`

Scope: Windows 7 shell

user32, uxtheme, comctl32: in Windows 7, `DrawThemeParentBackground` returns S_FALSE only when the parent leaves both WM_ERASEBKGND and WM_PRINTCLIENT to DefWindowProc. Themed check boxes and radio buttons paint with the WM_CTLCOLORSTATIC brush only in that case (measured on Windows 7). A new hook from DefWindowProc to uxtheme makes the decision.

Before: the controls always painted with the brush, and gray bands appeared on the plan rows of Power Options.

For every program, DrawThemeParentBackgroundEx uses the same answer for its flags. Without flags, S_OK means that the parent handled WM_PRINTCLIENT. DTPB_USEERASEBKGND also accepts a parent that painted on WM_ERASEBKGND. DTPB_USECTLCOLORSTATIC fills with the parent's brush or COLOR_BTNFACE only when the parent did not paint. DTPB_WINDOWDC takes the origin of the DC as the window's. Before, the brush covered what the parent had painted (`tests/parent-background-ex.c`).

## `shell32-win7-control-rundll-fields`

Scope: Windows 7 shell

shell32: in Windows 7, `Control_RunDLL` reads "file.cpl,applet,parameters" by position. This was measured on Windows 7.

- The third field of `desk.cpl,Advanced,@Advanced` is passed to the applet even though it starts with @.
- A space may follow .cpl, as in the command that opens a .theme: `desk.cpl desk,@Themes /Action:OpenTheme /file:"%1"`.

Before:

- @ was read as an applet number, and the Screen Resolution page opened.
- Nothing opened for a .theme.

## `shell32-display-html-extensions`

Scope: Windows 7 shell

shell32: adds the "Display Control Panel HTML Extensions" class that Windows 7 themeui uses ({3FC0B520-...}, IBasePropPage and IObjectWithSite). The method order comes from public symbols. The class adds no page.

Before: the class did not exist, and Window Color and Appearance did not open.

## `shell32-win7-open-control-panel`

Scope: Windows 7 shell

shell32: in Windows 7, provides the Open Control Panel object ({06622D85-...}, `IOpenControlPanel`, documented in the SDK).

- The object opens the item with the given name (System.ApplicationName) in a shell window under "All Control Panel Items" (`,,2` of desk.cpl → Personalization).
- `Control_RunDLL` turns desk.cpl with no arguments, or with 3 or 4, into the Display "Screen Resolution" page.
- Evidence: measured on Windows 7. desk.cpl itself opens Window Color and Appearance.

## `control-win7-name`

Scope: Windows 7 shell

control: in the Windows 7 shell, `control /name name [/page page]` opens through the Open Control Panel object (`shell32-win7-open-control-panel`), as Windows documents.

- The flyout's "Open Network and Sharing Center" uses this command.
- `control /applet number "file" parameters` runs the applet in this process. Only `shell32-win7-cp-item-commands` uses this form.

## `kernelbase-win7-intl-cpl`

Scope: every program

kernelbase: adds the functions that Windows 7 "Region and Language" (intl.cpl) asks of kernel32.

- Policy check: NlsCheckPolicy reads the value of `Software\Policies\Microsoft\Control Panel\International`, from HKCU first and then HKLM.
- Change notification: does nothing and succeeds.
- Language attributes: GetUILanguageInfo/RtlGetUILanguageInfo.

## `shcore-create-thread-with-handle`

Scope: every program

shcore, shlwapi: adds `SHCreateThreadWithHandle` (shlwapi ordinal 615, documented). It is the same as `SHCreateThread`, and it gives the caller the handle of the created thread.

- Windows 7 "Window Color and Appearance" (themeui) sets metrics, fonts, icon spacing and flat menus with `SystemParametersInfoW` from a thread created with this function.
- Evidence: confirmed on the reference machine with a record of themeui's imports.

Before: the ordinal was missing. "Apply" showed "Please wait", wrote only the color scheme in the registry, and the metrics did not change.

## `dwmapi-win7-theme-apply`

Scope: 64-bit programs (Windows 7 themeui.dll)

dwmapi: makes the 64-bit DwmpRestartComposition (ordinal 103) and DwmpSetAssessmentUsage (ordinal 120) return S_OK. There is no Desktop Window Manager, so there is nothing to do. The functions do not read their arguments.

Before: Windows 7 Personalization calls these functions when it applies a theme, and it closed at a stub.

## `shell32-win7-cp-item-commands`

Scope: Windows 7 shell

shell32: in the Windows 7 `IOpenControlPanel::Open` (`shell32-win7-open-control-panel`), items whose class has `Shell\Open\Command` (Sound, Mouse, Keyboard, Region and Language, Date and Time) run that command. If there is a page, " ,page" is appended. This behavior was examined on Windows 7 on the reference machine.

.theme and .themepack files:

- Pages that start with `?` and `/Action:` of desk.cpl run with `C:\w7\w7-control.exe`.
- `w4w win7 stage` places `C:\w7\w7-control.exe`. It is a copy of Wine's control.exe that uses the Windows 7 DLLs.

Before:

- All of these items opened in the Control Panel window. "Sounds" and "Change mouse pointers" in Personalization became a window with a warning sign.
- themeui creates a class that only the Windows 7 shell32 has, and rundll32 crashed for a slide show theme.

## `shell32-win7-applet-wait-answers`

Scope: every program (no opt-in)

shell32: answers messages while it runs a Windows 7 applet with `w7-control.exe` and waits for it.

Before: theme application stalled 2 seconds for each window that did not answer (6 seconds when opening a .theme).

## `control-win7-theme-file-page`

Scope: every program (no opt-in)

control: when it opens a .theme or .themepack, it first opens Personalization and then passes the file to desk.cpl. When the application of the theme finishes, it sends `WM_THEMECHANGED` to Personalization.

Before: the bottom row (background, color, sounds) kept the previous theme, and the list did not scroll to the selected theme.

## `shell32-win7-desktop-icons`

Scope: Windows 7 shell

shell32: adds Windows 7 "Desktop Icon Settings" ("Change desktop icons" in Personalization). desk.cpl adds this page by asking the object of `shell32-display-html-extensions` for `IShellPropSheetExt`.

- The template and strings come from Windows 7 shell32.dll.mui.
- The page writes, with the same values as the reference machine: the show/hide switches (`HideDesktopIcons\NewStartPanel` and `ClassicStartMenu`), icon changes and restoring the default (`Explorer\CLSID\{CLSID}\DefaultIcon` in HKCU; Full and Empty for the Recycle Bin), and the permission for themes to change the icons.
- The page then refreshes the desktop with F5.

## `shell32-win7-pick-icon`

Scope: Windows 7 shell (elsewhere it stays a stub)

shell32: in the Windows 7 shell, `PickIconDlg` (documented) shows the Windows 7 "Change Icon" dialog (dialog 1060 of shell32.dll.mui).

- A list of the icons in the file, with the current icon selected (a negative number is a resource ID).
- Browse (the filter is string 9020).
- A notice for a file with no icons (8721).
- "Restore Defaults" is not shown. This is the same as when the dialog is opened from "Desktop Icon Settings" on the reference machine.

Before: the function was a stub, and nothing appeared.

## `win32u-uxtheme-win7-metrics-as-given`

Scope: Windows 7 shell

win32u, uxtheme: in the Windows 7 shell, returns window metrics in the same form as Windows 7.

`SPI_GETNONCLIENTMETRICS`:

- Programs with subsystem version 6 or higher get the full structure, with the frame and the padded border separate (1 and 4 in Windows 7 Basic).
- Old programs get the sum as the frame.
- Evidence: confirmed on the reference machine with 6.1 and 5.2 probes.

Fonts:

- A font set with `SPI_SET*` is returned unchanged, including the bytes after the name.
- Personalization compares the values that a theme sets with these values byte by byte.
- Before: the Windows 7 Basic and High Contrast themes became an "unsaved theme" when Personalization was reopened right after applying them (also after logging in again).
- uxtheme's restoring of saved metrics accepts both forms.

`GetSystemMetrics`:

- In the same way, programs with version 6 or higher get SM_CXFRAME without the padding (4 in Basic), and SM_CXPADDEDBORDER as the padding (4).
- Old programs get 8 and 0. The frame thickness stays 8 in both cases.
- Before: all programs got 8 and 0.

Evidence: the results are the same as on a real machine (`tests/frame-metrics.c`).

## `comctl32-win7-sheet-button-pressed`

Scope: Windows 7 shell

comctl32: in the Windows 7 shell, informs the callback of a Common Controls 6 property sheet of the pressed button with `PSCB_BUTTONPRESSED` (3, documented).

- OK and Apply: after the table's page accepts `PSN_KILLACTIVE`, and before `PSN_APPLY`.
- Cancel button: after `PSN_QUERYCANCEL`, and before `PSN_RESET`.
- Evidence: this order was confirmed on the reference machine with a message hook and `tests/sheet-button-pressed.c`.
- The patch adds `PSCB_BUTTONPRESSED` to prsht.h.

Before: Windows 7 "Screen Saver Settings" writes the settings at this point, so pressing OK and Apply saved nothing.

## `dlls-win7-window-color-preview`

Scope: Windows 7 shell

user32, win32u: in the Windows 7 shell, draws the preview of "Window Color and Appearance" the same way as Windows 7.

- `DrawMenuBarTemp`, when a program calls it, lays out the items again every time, draws a Classic menu bar in the menu bar color, and does not modify the rectangle passed in. Wine's drawing of the non-client area is unchanged.
- `DrawCaptionTempW`, when there is neither a window nor an icon, draws no icon and leaves no space for one.
- `LoadImageW` does not load system icons and cursors without `LR_SHARED` (documented; error 1813).

Evidence: all of these were confirmed on the reference machine with `tests/preview-temp.c`.

Before: when the title bar was made taller, the menu bar overlapped the title bar of the active window, the menu used the theme's gray items, and the default icon appeared in the title bar.

## `win32u-refit-frames`

Scope: shell sessions (the small icon rule: Windows 7 shell)

win32u: in shell sessions, when `SPI_SETNONCLIENTMETRICS` changes the metrics, refits the frames of all open windows, including windows of other processes.

- The position and the client area size stay, and the window changes size. This is the same as Windows 7 on the reference machine, XP and Windows 2000. It happens even without `SPIF_SENDCHANGE`, and also for windows that do not pass `WM_SETTINGCHANGE` to DefWindowProc (`tests/ncm-frames.c`).
- The window's thread receives `WM_WINE_NCMETRICS` and rereads the metrics and menu font that it remembers.
- Small icon (`SM_CXSMICON`): unlike XP, in Windows 7 it stays 16 even when the menu buttons become larger (confirmed on the reference machine). The Windows 7 shell does not use XP's rule.

Before: open windows kept the old frame until they were restarted. After changing the style in XP's Display Properties, the metrics did not change until the next logon (#43).

## `win32u-win7-reload-sys-colors`

Scope: Windows 7, XP, ReactOS and Windows 2000 shells

win32u: in the Windows 7 and Windows 2000 shells, other processes also reread the system colors that `SetSysColors` changed.

- The threads of all top-level windows reread the colors on `WM_WINE_SYSCOLORS` and then receive `WM_SYSCOLORCHANGE`.
- The brushes and pens of the changed colors are updated without being deleted.

Before: Personalization sets the theme colors from another process (explorer /factory). Even after switching to Windows Classic, the desktop kept the color from logon time (the black of the Windows 7 theme) until the next logon.

## `win32u-win7-other-process-children`

Scope: Windows 7 and Windows 2000 shells

win32u, winex11: in the Windows 7 shell, shows on screen what a child window placed into another process's window draws, and keeps it when the parent repaints. The case is the preview in Screen Saver Settings: the window of a screen saver started with `/p`.

- The child window draws directly on the X window of the parent's top-level window. The driver therefore flushes the drawing when it releases that DC (device context) (`X11DRV_ReleaseDC`). It does not flush when it creates a GC (graphics context) from `winex11-external-gc-flush`.
- The child's process notifies the top-level window with `WM_WINE_SURFACEREGION`. The top-level window then removes the area of the other process's child window from the clip of its own surface (the same as for a child with a pixel format).
- Evidence: on the reference machine, a `WS_CLIPCHILDREN` parent does not paint over the child, either in WM_PAINT or with GetDC (`tests/foreign-child.c`).

Before: in the preview of "Blank" (which paints black only once), the picture of the desktop that the dialog draws in the preview window appeared.

## `user32-win7-pointer-scheme`

Scope: Windows 7, XP, ReactOS and Windows 2000 shells

user32, win32u: in the Windows 7 shell, loads the system cursors (`LoadCursor(NULL, IDC_ARROW)` and others) from the scheme files (.cur and .ani) in `HKCU\Control Panel\Cursors`, once per process.

- Aero files and empty values give the user32 cursors as before (the session's X cursor theme).
- Scheme changes apply immediately to running programs too: `SPI_SETCURSORS` succeeds, and `WM_SETTINGCHANGE` (SPI_SETCURSORS) is sent regardless of the flags (the mouse dialog passes only `SPIF_SENDCHANGE`).
- user32 holds each shared system cursor of the process in one handle, whether the cursor comes from a scheme file or is built in. On the notification, user32 loads the cursors whose values changed and swaps the new picture into that handle (`NtUserCallTwoParam_ReplaceCursor`; the driver recreates the X cursor).
- `LoadCursor(NULL, IDC_ARROW)` returns the same handle as before with the new picture, as on the reference machine. This includes animated cursors (`tests/scheme-cursors.c`).

Before: a scheme chosen in "Mouse Properties" or by a theme was only saved and did not appear.

## `control-shell32-rundll32-external-applets-from-run`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

control, shell32, rundll32: in a Windows 7 shell session, `control`, `control printers`, `ncpa.cpl` and `sysdm.cpl` from "Run" open the Windows 7 screens.

- `Control_RunDLL` initializes COM.
- `ShellExecute` passes shell folder names (`::{…}`) to the shell's explorer.
- `sysdm.cpl`, which has no applet, runs the `SystemProperties*.exe` of the tab.
- In every shell, a rundll32 that waits for another rundll32 answers messages.

Before:

- Wine's Control Panel opened, or nothing appeared.
- A DDE (Dynamic Data Exchange) query of Windows 2000 `ncpa.cpl` stopped at the waiting rundll32, and opening took 30 seconds.

## `shell32-external-open-folders-dde`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

shell32: when a program opens a folder with `ShellExecute`, the folder opens in a shell window. Folders also open by folder ID list (XP) and by `::{…}` name (XP, 2000, ReactOS).

Before: it failed on XP (30). The DDE topic was not registered, and even with a topic the show mode and ID of the command were empty.

Evidence: `tests/open-folders.c`.

## `shell32-win7-programs-and-features`

Scope: shell32: Windows 7 shell; the other DLLs: every program

shell32, advapi32, winsta: in the Windows 7 shell, makes Windows 7 "Programs and Features" (appwiz.cpl) usable.

- `appwiz.cpl` opens the Control Panel page. The Windows 7 SP1 appwiz.cpl has no applet.
- Commands such as `appwiz.cpl install_gecko`, which Wine's mshtml and mscoree use, are passed to Wine's appwiz.cpl.
- Group policy applications (`GetManagedApplications`, documented, and `GetLocalManagedApplicationData`) answer that there are none.
- `WinStationGetTermSrvCountersValue` (the structure is from winsta.h of phnt) answers one session.

Before: both functions were missing, and the window crashed when the page opened or an uninstall started.

## `ntdll-winsta-win7-switch-user`

Scope: Windows 7 shell (`WinStationDisconnect`: external-shell sessions)

ntdll, wineboot, winsta: implements "Switch user" of the Windows 7 Start menu.

- The workstation version information gets VER_SUITE_SINGLEUSERTS.
- The shared data gets VER_SUITE_TERMINAL and console session 1 (values measured on a real machine).
- `WinStationDisconnect` locks the screen and switches to the logon screen.

## `netapi32-win7-user-accounts`

Scope: listing and password change: Windows 7 shell (when a provider exists); level 0: every program

netapi32: in the Windows 7 shell, serves the account functions that Windows 7 "User Accounts" uses for "Manage another account" and for password changes.

- `NetQueryDisplayInformation` level 1 (sorted by name) returns data from the account provider (`netapi32-local-accounts`).
- `NetUserChangePassword` checks the old password with the provider's `AccountProviderLogonUser` (PAM, Pluggable Authentication Modules, of the session user) and sets the new password with level 1003.
- `NetUserModalsGet` level 0 returns the Windows defaults (minimum length 0, maximum age 42 days, no history).

## `advapi32-win7-logon-user`

Scope: Windows 7 shell (when a provider exists)

advapi32: in the Windows 7 shell, `LogonUserW` for a local account is checked with the account provider. An empty password gives `ERROR_ACCOUNT_RESTRICTION`, and a wrong password gives `ERROR_LOGON_FAILURE`. "User Accounts" tries an empty password to see whether the account has a password.

Before: the function was a stub that always succeeded, and every account appeared to have no password.

`LogonUserA` passes the domain. Before, it passed the user's name as the domain.

## `ole32-win7-elevation-moniker`

Scope: Windows 7 shell

ole32: in the Windows 7 shell, the elevation moniker "Elevation:Administrator!new:{CLSID}" (CoCreateInstanceAsAdmin, documented) creates the class in-process.

- In a process other than the shell, the token is made elevated by the loader's method, the same as for a program that requests elevation in its manifest ("User Account Control Settings" checks this).
- The Linux side (polkit) asks for the administrator password.
- If `BIND_OPTS2` has `CLSCTX_ACTIVATE_32_BIT_SERVER`, the class is created in the 32-bit dllhost.exe (used to uninstall 32-bit programs in "Programs and Features"; before, this gave an error).

Before: the result was MK_E_SYNTAX, and links with a shield did nothing.

## `samlib-win7-account-provider`

Scope: Windows 7 shell (when a provider exists)

samlib: in the Windows 7 shell, when a provider exists, implements the SAM (Security Account Manager) functions that shacct.dll uses, on top of LookupAccountName/Sid and NetUserGetInfo.

- Covered: connect, domains, mapping between names and RIDs (relative identifiers), queries of classes 21, 28 and 29, and setting of class 28. The structures are from ntsam.h of phnt.
- The password hint and picture are stored in `HKLM\Software\yesterdesk-nt\SAM\<RID>`.
- Unused functions return STATUS_NOT_IMPLEMENTED instead of aborting.

## `userenv-win7-delete-profile`

Scope: Windows 7 shell

userenv: in the Windows 7 shell, `DeleteProfileW` succeeds. It does not delete the home directory (account deletion also keeps the home directory).

Before: "User Accounts" deletes the profile before the account, and it stopped there when the profile deletion failed.

## `winsta-win7-console-session`

Scope: sessions: Windows 7 shell; FreeMemory: every program

winsta: in the Windows 7 shell, `WinStationEnumerateW` and `WinStationQueryInformationW` return one "Console" session of the session user (WinStationInformation; the structure is from winsta.h of phnt). The patch also implements `WinStationFreeMemory`. "User Accounts" checks whether an account is logged on before it deletes the account.

## `winbio-no-units`

Scope: every program

winbio: behaves as a computer without biometric devices (0 units and providers, a session gives WINBIO_E_INVALID_UNIT, no credentials).

Before: "User Accounts" tried to delete the fingerprint credentials before deleting an account, and the shell crashed on a stub.

## `vaultcli-no-service`

Scope: every program

vaultcli: behaves as a client without the Credential Vault service (a vault is not found, ERROR_NOT_FOUND).

Before: Windows 7 vaultcli.dll crashes without the service, and opening "Credential Manager" ended the shell.

## `setupapi-win7-device-manager-classes`

Scope: the comctl32 selection: Windows 7 shell; the rest: every program (no opt-in)

setupapi, win32u: in the Windows 7 "Device Manager", shows icons and translated names for device types.

- Creates the image list with Windows 7 comctl32.
- Does not erase the names and icons of the display and monitor types when the screen is rescanned.

## `setupapi-external-linux-devices`

Scope: shells only (`yesterdesk_nt_external_shell`)

setupapi: Device Manager lists disk drives, DVD/CD-ROM drives, processors, ports, USB controllers, sound cards and batteries, with the names that Linux has. setupapi reads a class only when a program lists it, at most once a second. Devices that are gone are removed. Display adapters and monitors already came from win32u, mice and keyboards from `setupapi-input-devices`.

Before: None of these classes had a device.

Evidence: 9 devices before and 52 after on a computer with 32 processors, none twice. Listing all classes takes 5 ms the first time and 1.2 to 2.5 ms after that (0.5 ms before).

The devices have no driver keys, so their Driver pages show no driver. The class names are English where the prefix has none. For Windows 7's own names and icons, add the CDROM, Processor, USB, MEDIA and Battery GUIDs to `namedClasses` in `w4w/internal/extractwin7/extractwin7.go`.

## `control-folders`

Scope: external-shell sessions

control: `control folders` opens "Folder Options".

Before: nothing opened.

## `samlib-users-and-groups`

Scope: sessions with an account provider

samlib: the users, and the groups of `BUILTIN` with their members, can be listed and changed (`SamEnumerateUsersInDomain`, `SamEnumerateAliasesInDomain`, `SamOpenAlias`, `SamGetMembersInAlias`, `SamQueryInformationAlias`, `SamAddMemberToAlias`, `SamRemoveMemberFromAlias`).

The accounts are those of the account provider (`samlib-win7-account-provider`).

Before: these functions were refused. The logon screen of Windows 7 then showed no users.
