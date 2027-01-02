# wine-fixes: general Wine fixes

These patches make Wine match documented Windows behavior, and add functions that Wine lacked. They apply in every shell and also to ordinary Wine programs. This file also contains the patches imported from LunaticOS and the patches added for the Windows 2000 shell (including the ones for user-defined characters (EUDC)).

## `uxtheme-theme-sys-color-index`

Scope: every program (no opt-in)

uxtheme: maps the color index of `GetThemeSysColor` to the theme's color.

## `uxtheme-optional-font-dc`

Scope: every program (no opt-in)

uxtheme: lets the caller omit the device context (DC) in `GetThemeFont`.

## `uxtheme-applied-system-font-size`

Scope: every program (no opt-in)

uxtheme: applies the theme's fonts to the system by character height (in pixels).

## `uxtheme-font-attribute-tokens`

Scope: every program (no opt-in)

uxtheme: reads space-separated font attributes of a theme.

## `uxtheme-disabled-scrollbar-arrows`

Scope: every program (no opt-in)

uxtheme: draws the scroll bar arrow in its disabled form when only one side is disabled.

## `uxtheme-empty-window-theme`

Scope: every program (no opt-in)

uxtheme: makes `SetWindowTheme` accept empty strings.

## `uxtheme-shared-theme-images`

Scope: every program (no opt-in)

uxtheme: lets only one thread at a time load and transfer shared theme images.

## `win32u-nc-right-click-hit-test`

Scope: every program (no opt-in)

win32u: uses `WM_NCHITTEST` to judge the position where a right click on a caption is released.

## `win32u-mouse-leave-over-other-windows`

Scope: every program (no opt-in)

win32u: during `TrackMouseEvent` tracking, searches all windows for the window under the cursor. When the cursor moves to another window that overlaps the tracked window, Wine sends `WM_MOUSELEAVE`.

Before: tracking did not end when the cursor was on the taskbar that lay above the desktop icon list. The Windows 7 shell woke up 25 to 175 times per second even while idle.

## `wineboot-skip-protected-startup-items`

Scope: every program (no opt-in)

wineboot: does not launch files in the Startup folder that are both hidden and system files (the `desktop.ini` that gives the folder its name).

Before: Wine enumerated even hidden files and opened `desktop.ini` in Notepad. Because of this, wineserver did not exit after a Wine prefix (prefix) update (`wineboot -u`), and the preparation of a Windows 7 shell session timed out.

## `ntdll-basic-information-zero-attributes`

Scope: every program (no opt-in)

ntdll: does not change the attributes when `FileAttributes` in `FILE_BASIC_INFORMATION` is 0.

Before: Wine wrote 0, so just setting a time (`SetFileTime` and similar functions call it this way) removed the hidden, system and read-only attributes. The Windows 7 shell sets the time after it sets the attributes of a known folder. Therefore the mark on Links disappeared and `desktop.ini` was no longer read.

Windows: the documentation says that 0 leaves the attributes unchanged.

## `ntdll-unix-process-handles`

Scope: every program (no opt-in)

ntdll: after launching a Unix program, closes the handle of the executable file and the file descriptor (fd) of the current directory.

Before: every launch leaked one handle and two fds. On an EeePC, `xptray` held 6224 fds after 2 days.

Source: LunaticOS 0155.

## `dlls-window-property-cache`

Scope: every program (no opt-in)

dlls: answers `GetProp` from a per-process cache (32 entries) while the window's properties have not changed.

- wineserver keeps a serial number of the properties in the window's shared object. This changes the server protocol.
- Before: subclassed controls call `GetProp` on every message, so one repaint of the notification area made 27 server requests.

Source: LunaticOS 0156.

## `opengl32-batch-immediate-mode`

Scope: every program (no opt-in)

opengl32: collects immediate mode calls (`glVertex`, `glTexCoord`, `glColor` and others between `glBegin` and `glEnd`) in a per-thread buffer and sends them together in one unix call.

- Before: under WoW64 each call crossed between 32-bit and 64-bit. On a CPU without FSGSBASE each crossing was a system call.
- Evidence: in Half-Life Alpha, `arch_prctl` went from 361,000 calls per second to 10,000.
- `WINE_OPENGL_BATCH=0` disables the batching.

Source: LunaticOS 0157.

## `ole32-clipboard-window-thread-exit`

Scope: every program (no opt-in)

ole32: recreates the hidden window of the OLE clipboard if that window disappeared together with the thread that created it.

Before: the XP Explorer calls `OleFlushClipboard` when it closes a folder window. After that, copying did not work in the shell process, and Paste stayed grayed out.

Source: LunaticOS 0161.

## `gdi32-uniscribe-script-cache-race`

Scope: every program (no opt-in)

gdi32: keeps the list of Uniscribe font caches intact when threads race.

Before: a freed cache stayed in the list, an exception occurred while a lock was held, and other threads that draw text stopped. Explorer froze when several folder windows repainted after a disk image was ejected.

Source: LunaticOS 0165.

## `server-release-clip-on-thread-exit`

Scope: every program (no opt-in)

server: releases the cursor clip when the foreground thread exits (the same as `set_foreground_input`).

Before: when a program exited while it had captured the mouse, the invisible window that winex11 uses for clipping stayed above the desktop, and clicks no longer arrived.

Source: LunaticOS 0166.

## `shcore-reg-set-path-size`

Scope: every program (no opt-in)

shcore: `SHRegSetPathA` and `SHRegSetPathW` write the size of the path in bytes (including the terminator).

Before: the functions passed the number of characters as the number of bytes, so only half of the path was written. The image file icon that XP's `shimgvw.dll` registers became "shimgv", and `.jpg`, `.png`, `.bmp` and `.gif` files had the unknown-file icon.

Source: LunaticOS 0167.

## `msi-component-from-descriptor`

Scope: every program (no opt-in)

msi: implements `MsiProvideComponentFromDescriptorA` and `MsiProvideComponentFromDescriptorW` (they were stubs).

- Before: documents of programs installed with MSI (Office XP and others) could not be opened from Explorer or from the "Run" dialog.
- Limitation: the patch does not install a missing component on the spot.

Source: LunaticOS 0191.

## `combase-surrogate-needs-appid`

Scope: every program (no opt-in)

combase: does not launch a DLL surrogate for a class that has no AppID.

Before: a process that does not see the other registry view (the XP Explorer, which `wow64-external-xp-shell-native` does not tell about WoW64) returned a failure but still launched `dllhost.exe` and left it running. On an Atom N550 this cost 11 to 16 MB and about 1 second of CPU time.

Source: LunaticOS 0192.

## `combase-32-bit-surrogate-from-64-bit`

Scope: all (when a 64-bit program asks for 32-bit only)

combase: when a 64-bit program requests a 32-bit server (`CLSCTX_ACTIVATE_32_BIT_SERVER`, without the 64-bit flag), creates the class registered on the 32-bit side in a 32-bit surrogate (`dllhost`).

- The Windows 7 Control Panel's `IOpenControlPanel` is created this way. It has an AppID with `DllSurrogate`, and on Windows it also runs in the SysWOW64 `dllhost`. With this patch the user can move to "ディスプレイ" (Display) and "画面の解像度" (Screen Resolution).
- Before: Wine searched only the 64-bit side and reported "not registered".

## `win32u-menu-start-end-events`

Scope: every program (no opt-in)

win32u: emits `EVENT_SYSTEM_MENUSTART` and `EVENT_SYSTEM_MENUEND` in the menu loop.

- The purpose is to let the proxy notice a program that froze with its menu open. During that time the program has captured the mouse, so clicks do not reach the window manager (WM).

Windows: documented behavior.

Source: LunaticOS 0201.

## `ntdll-query-information-by-name`

Scope: every program (no opt-in; only adds what was missing)

ntdll: adds `NtQueryInformationByName` and `FileStatLxInformation`, which report the Unix mode, owner and group of a file (a Windows 10 API).

`advapi32-tree-reset-security` of advapi32 uses them.

Source: LunaticOS 0160.

## `ntdll-run-encoding`

Scope: every program (no opt-in)

ntdll: implements `RtlRunEncodeUnicodeString` and `RtlRunDecodeUnicodeString`.

Before: the functions were stubs, and the wizard for adding an account crashed.

Source: LunaticOS 0180.

## `shcore-isos-editions`

Scope: every program (no opt-in)

shcore: `IsOS` answers the edition from the product type and the suite mask.

Before: on every NT version it returned TRUE for all of Datacenter, Server, Professional and so on, and the XP logo screen saver showed the leftover "Whistler Data Center" picture.

Evidence: `tests/os-edition.c`.

Source: LunaticOS 0204.

## `uxtheme-theme-sys-metrics-of-handle`

Scope: every program (no opt-in; the DPI (dots per inch) part applies to the XP shell)

uxtheme: `GetThemeSysColor` and the other `GetThemeSys*` functions read the values of the theme file that the handle belongs to (the same as Windows).

Before: XP's Display Properties opens the visual style that it is about to apply with `OpenThemeDataFromFile`, reads its 31 colors, and after `SetSystemVisualStyle` writes them with `SetSysColors` and to `Control Panel\Colors`. Wine returned the values of the currently applied theme. Therefore switching from "Windows クラシック" (Windows Classic) back to "Windows XP" wrote the classic colors, and dialogs and menus stayed gray even under Luna.

In the XP shell, the functions also return the same values as XP when the DPI is not 96:

- `GetThemeSysFont96` and `GetThemeSysSize96` (ordinals 19 and 18) return the 96 DPI values. Before, Wine forwarded them to the ordinary functions, and applying "Windows XP" at 120 DPI made the title font -21.
- `GetThemeSysFont` first converts the style's points to 96 DPI pixels and then scales up.
- `GetThemeSysSize` scales up according to the DPI.
- A dimension that is not in the style's `[SysMetrics]` takes XP's fixed value, not the session's value: sizing frame 1, button width 18, menu bar height 19.

Evidence: `tests/theme-sys96.c`.

## `gdi32-bidi-format-controls`

Scope: all

gdi32: the language processing of `ExtTextOutW` does not draw bidirectional formatting control characters (LRM, RLM, embeddings, isolates). This is the same as the Windows language pack (LPK).

Before: the LRM that the Windows 7 month calendar inserts before numbers appeared as a visible glyph in fonts such as Meiryo.

## `comctl32-taskdialog-resource-title`

Scope: all

comctl32: when a task dialog takes its title from a string resource, copies only the length that `LoadStringW` counted (strings in a string table are not null-terminated).

Before: the following strings were appended to the title of the error of the Windows 7 "日付と時刻" (Date and Time).

## `comctl32-listview-tile-view`

Scope: all (programs that use Wine's comctl32)

comctl32: implements the tile view of the list view (`LV_VIEW_TILE`).

- To the right of a large icon, the view shows the label and, in gray, `cLines` lines of subitems from the item's columns (`LVIF_COLUMNS`, `LVM_SETTILEINFO`).
- It implements the size, line count and margins of `LVM_[GS]ETTILEVIEWINFO`, and the selection and hot states of the Explorer theme.
- Windows: the positions are as measured in the Windows 7 "サウンド" (Sound) dialog.
- Before: `LVM_SETVIEW` failed, and the list in "サウンド" (Sound) showed only clipped icons.
- Adding an item does not redo the whole layout. The header and scroll bars are set only when they change, and only the width of the added item is measured. 1000 items in details view went from 940 to 140 ms, and 300 items in tile view went from 490 to 37 ms, both together with `uxtheme-external-open-theme-without-server`.

Evidence: `tests/list-add-items.c`.

## `comctl32-vertical-trackbar-channel`

Scope: all

comctl32: `TBM_GETCHANNELRECT` of a vertical trackbar returns the rectangle in horizontal coordinates (x and y swapped), the same as Windows.

The Windows 7 volume mixer uses this to size its meters. The patch includes a test.

## `comctl32-propsheet-lastchanceapply`

Scope: all (Wine's comctl32 6)

comctl32: a Common Controls 6 property sheet sends `PSN_LASTCHANCEAPPLY` to each page after "OK" and "Apply".

- Windows: as measured on Windows 7.
- The advanced settings of the Windows 7 Power Options write their values only at that notification.
- Before: Wine did not send it, and changes were not saved.

## `comctl32-propsheet-fusion-context`

Scope: all (pages that have the flag)

comctl32: creates a `PSP_USEFUSIONCONTEXT` property page in the page's activation context.

Before: Wine used the process's context. The advanced settings of the Windows 7 Power Options, opened from `rundll32`, had no SysLink, and the sheet closed immediately.

## `comctl32-propsheet-frame-own-context`

Scope: all (Common Controls 6; behavior changes only for a caller whose context does not contain version 6)

comctl32: creates the frame of a Common Controls 6 property sheet in the activation context of version 6's own manifest. The pages keep the caller's context.

Before: Wine created the frame in the caller's context. For XP's `desk.cpl`, which calls `PropertySheet` without a context, the frame's tabs came from XP's comctl32 5. XP's themeui treated them as version 6 tabs and crashed.

## `user32-align-rects`

Scope: all

user32: implements `AlignRects`.

- The function moves the primary rectangle to the origin and moves the other rectangles with it.
- Without flag 1, it aligns the rectangles to an 8-dot grid.
- Without flag 2, it attaches rectangles that overlap or are separated from the primary rectangle to the nearest edge.
- It always returns TRUE.
- Windows: as measured on Windows 7.
- Before: the function was a stub that returned FALSE, and selecting a value in the Windows 7 "画面の解像度" (Screen Resolution) did not enable "適用" (Apply).

## `user32-set-display-config`

Scope: all

user32: implements `SetDisplayConfig` for a supplied configuration (`SDC_USE_SUPPLIED_DISPLAY_CONFIG`).

- For each path, it checks the source mode (size, position, color depth, orientation, and the path's refresh rate if the new size has it) with `CDS_TEST`.
- With `SDC_APPLY`, it stores the modes with `CDS_NORESET` (also `CDS_UPDATEREGISTRY` for `SDC_SAVE_TO_DATABASE`) and then changes them all at once.
- The patch also adds the `SDC_*` constants.
- Before: the function was a stub that did nothing, and "適用" (Apply) in the Windows 7 "画面の解像度" (Screen Resolution) changed nothing.

Flags and arguments that the documentation excludes give `ERROR_INVALID_PARAMETER`. Before, they gave success.

## `ntdll-rtl-registry-user`

Scope: all

ntdll: makes `RTL_REGISTRY_USER` mean the current user's key (`\Registry\User\<SID>`).

- The Windows 7 `Display.dll` writes the text size (`LogPixels`) with `RtlWriteRegistryValue(RTL_REGISTRY_USER, ...)`. On Windows 7 the value goes to `HKCU\Control Panel\Desktop\LogPixels`.
- Before: Wine opened the nonexistent key `\Registry\User\CurrentUser` and failed.

The patch includes a test.

## `combase-hbitmap-inproc-unmarshal`

Scope: all

combase: `HBITMAP_UserUnmarshal` reads the handle of an in-process call as the 32-bit value that `HBITMAP_UserMarshal` wrote.

Before: on 64-bit it read 8 bytes, went past the end of the buffer, and the call failed. The rating line on the Windows 7 "システム" (System) page stayed at "取得しています" (retrieving).

## `wow64win-set-window-long-ptr`

Scope: 32-bit processes under WoW64

wow64win: `SetWindowLongPtr` in a 32-bit process writes 4 bytes into the window's extra bytes, except for `GWLP_HINSTANCE` and `GWLP_WNDPROC`.

- Windows: the same as 32-bit Windows.
- Before: Wine wrote 8 bytes, `DWLP_DLGPROC` of a dialog erased `DWLP_USER`, and XP's Network Connections dialog crashed.

## `gdi32-uniscribe-fallback-baseline`

Scope: all (only characters that Uniscribe draws with a fallback font)

gdi32 (Uniscribe): when missing characters are drawn with a fallback font, aligns them to the baseline of the string (also with `TA_TOP` and `TA_BOTTOM`).

Before: Wine drew them at the same y as the string. In an edit control (`TA_TOP`), Japanese text (MS Gothic) next to FixedSys, the default font of Notepad on Japanese XP, was shifted upward.

## `dwmapi-composition-capable`

Scope: every program

dwmapi: implements the private ordinal 106 `DwmpIsCompositionCapable` (S_OK and FALSE, as measured on Windows 7).

Before: it was a stub, and Personalization in Windows 7 crashed the shell's Control Panel.

## `shlwapi-property-bag`

Scope: every program

shlwapi: implements the remaining `SHPropertyBag_` functions (documented in the SDK) on top of `IPropertyBag`.

Before: they were stubs, and the Windows 7 "ウィンドウの色とデザイン" (Window Color and Appearance) (themeui) crashed `rundll32`.

## `uxtheme-enum-theme-properties`

Scope: every program

uxtheme: implements ordinal 69 `EnumThemeProperties`.

- The name and the structures come from Microsoft's public symbols. The output matches the values measured on Windows 7.
- Before: Wine's build assigned ordinal 69 to `GetThemeMetric`, and themeui crashed inside uxtheme. `GetThemeMetric` is now exported by name only.
- The patch also fixes a crash that happened when a Windows 7 theme that is not in use was opened (for example the previews on settings screens), because Wine read it as an XP theme.

Evidence: `tests/theme-file-class.c`.

## `oleaut32-expand-typelib-path`

Scope: every program

oleaut32: expands a `REG_EXPAND_SZ` path of a type library ("%SystemRoot%\system32\shgina.dll"), the same as Windows.

Before: Wine did not expand the path and could not read the library (error 3).

## `user32-mui-icons`

Scope: every program (only files that have no icon but have a MUI (Multilingual User Interface) file)

user32: extracts the icon of a file without icons from its MUI file (UI language, or en-US if there is none).

The icon of Windows 7's `icardres.dll` exists only in the MUI file. It is the "Windows CardSpace" icon in the Control Panel.

## `win32u-font-file-info`

Scope: every program

win32u: makes the path and size from `GetFontFileInfo` the same as Windows.

- Windows: a file on a drive is reported with its DOS path. The required size covers up to the NT path and its terminating NUL. Measured on Windows 7 SP1 x64.
- Before: `fms.dll` of the Windows 7 Fonts folder takes the path length from that size. The last character was missing, and the font was not found.

## `comctl32-treeview-checkbox-notify`

Scope: every program

comctl32: a tree view with check boxes sends `NM_TVSTATEIMAGECHANGING` and `TVN_ITEMCHANGING/ITEMCHANGED` to its parent when a check changes (the same as Windows Vista and later).

Before: without these notifications, OK could not be pressed in the Windows 7 "入力言語の追加" (Add Input Language) dialog even after checking a box.

## `ntdll-gsbase-restored`

Scope: all (x86-64)

ntdll: on x86-64, restores the GS base even after a 16-bit program (the SimCity 2000 setup) loads `%gs`.

Before: it crashed on a CPU without FSGSBASE (Atom N550).

Source: LunaticOS 0206.

## `comctl32-wizard-proptitle`

Scope: all

comctl32: in a `PSH_PROPTITLE` wizard, for a page without a title, uses the page's title as the window title, the same as XP.

Before: "ショートカットの作成" (Create Shortcut) was titled "Wizard".

Source: LunaticOS 0213.

## `riched20-empty-face-name`

Scope: all

riched20: when `CFM_FACE` of `EM_SETCHARFORMAT` is an empty name, uses Arial, the same as XP's RichEdit (the format bar of a new document in WordPad).

Source: LunaticOS 0214.

## `riched20-line-spacing`

Scope: all

riched20: applies the paragraph's line spacing (`\sl`) to the line height. "At least" and "exactly" put the extra space above the text, and a multiple puts it below.

Windows: measured with XP's RichEdit.

## `riched20-cjk-line-breaks`

Scope: all

riched20: wraps Japanese and Chinese text between characters. The line-start and line-end prohibition rules (kinsoku) are the same as XP's RichEdit.

## `user32-winhlp32-context-popups`

Scope: all

user32, comctl32, shlwapi, winhlp32: shows the explanation of a control in a popup for "?", F1 and right-click "ヘルプ" (Help) in dialogs (`HELP_WM_HELP` and `HELP_CONTEXTMENU` of WinHelp; `PopupContext`, `PopupId` and `PopupHash` of winhlp32).

The patch also fixes garbled characters in Japanese help files. If there is no help file, nothing is shown.

## `msxml3-load-dispatch`

Scope: all

msxml3: accepts a DOMDocument (`IDispatch`) as the argument of `load`.

XP's "ネットワーク プレースの追加ウィザード" (Add Network Place Wizard) uses this to read the transfer manifest.

Windows: documented behavior.

Source: LunaticOS 0217.

## `msxml3-dtd-default-attributes`

Scope: all

msxml3: returns an attribute for which the DTD declares a default value as an attribute of the element, even if the element does not have it (the same as MSXML; libxml2's `XML_COMPLETE_ATTRS`).

Before: Windows 7's WordPad crashed because `getQualifiedItem` returned S_OK without a value on its settings XML.

Evidence: `tests/msxml-dtd-defaults.c`.

## `comctl32-wizard-watermark-repaint`

Scope: all

comctl32: in a Wizard97 wizard, repaints so that the watermark picture of the welcome page does not remain beside and below the next page.

Source: LunaticOS 0218.

## `urlmon-unc-intranet`

Scope: all

urlmon: when `UNCAsIntranet` of `ZoneMap` is on (the default), puts the URL of a UNC file in the local intranet zone.

In My Network Places, `\\laptop\Public` is listed under "ローカル ネットワーク" (Local Network), not "インターネット" (Internet).

Source: LunaticOS 0219.

## `combase-rpcss-cross-process-calls-one-surrogate`

Scope: all (calls to objects passed to another process; launching local servers and surrogates)

combase, rpcss: answers a call from another process in the context of the other process, not in the context where the object was first marshaled (another apartment of the same process). This is the same as Windows.

- Before: an `HBITMAP` was passed as a bare handle, and the theme pictures in Windows 7 Personalization were black.
- rpcss no longer removes the registration of a DLL surrogate (`REGCLS_SURROGATE`) after one use. Simultaneous launches wait for the first server on a named mutex per class.
- Before: a `dllhost.exe` was launched for each theme and stayed running.

## `comctl32-listview-early-positions`

Scope: all (list views that set positions before drawing)

comctl32: keeps the positions of items that `LVM_SETITEMPOSITION` placed before the first paint.

- Windows: the same as Windows 7. On the reference machine, positions set before the view was shown were the same after painting.
- Before: the first paint rearranged all items, and the 5 icons in the Windows 7 "デスクトップ アイコンの設定" (Desktop Icon Settings) were in one row.

## `user32-wallpaper-pictures`

Scope: all (wallpapers that are not .bmp; bitmaps behave as before)

user32: also displays a wallpaper that is not a bitmap (images that WIC (Windows Imaging Component) reads, such as JPEG).

- Windows: the same as Windows Vista and later (documented).
- Before: the Windows 7 "デスクトップの背景" (Desktop Background) converts the chosen image to `TranscodedWallpaper.jpg` and sets it as the wallpaper. The desktop stayed a solid color, and no preview appeared on selection.

## `uxtheme-v4-documentation`

Scope: all (format 4 themes)

uxtheme: implements `GetThemeDocumentationProperty` for format 4 themes (Windows Vista and 7).

- From the documentation class of the `RMAP` resource, it answers only the 4 names that `uxtheme.h` defines (ThemeName, DisplayName, ToolTip, author). For other names it returns `ERROR_UNKNOWN_PROPERTY`.
- Windows: the same as Windows 7 on the reference machine.
- Before: Wine tried to read `themes.ini`, which format 4 does not have, and crashed. Windows 7 Personalization closed when an Aero theme was applied.

Evidence: `tests/theme-documentation.c`.

## `kernelbase-indirect-string-environment`

Scope: every program (only paths that contain "%"; these failed before)

kernelbase: expands environment variables in the module path of `SHLoadIndirectString` ("@%systemroot%\system32\main.cpl,-1020").

Before: the Windows 7 "マウスのプロパティ" (Mouse Properties) reads the names of pointer schemes this way. The names were empty, and the list showed only entries of " (システム設定)" (system scheme).

## `win32u-screen-saver-secure`

Scope: every program

win32u: implements `SPI_GETSCREENSAVESECURE` and `SPI_SETSCREENSAVESECURE` (documented; `ScreenSaverIsSecure` in `HKCU\Control Panel\Desktop`).

"再開時にログオン画面に戻る" (On resume, display logon screen) in the Windows 7 "スクリーン セーバーの設定" (Screen Saver Settings) reads and writes this value. Before, the calls failed and the change was not saved.

## `user32-ordinal-2000`

Scope: every program (only the Windows 7 shell32 imports the ordinal)

user32: adds ordinal 2000, a nameless export of the Windows 7 user32 that the Windows 7 shell32 imports. The function takes no arguments and returns TRUE.

- Windows: on the reference machine it returned TRUE under every theme, with and without a wallpaper, and the desktop list view stayed transparent.
- Before: winebuild assigned this ordinal to `LoadIconA`, which returned 0. After a theme without a wallpaper, the desktop became a solid-color list view, and choosing a theme with a wallpaper did not bring the wallpaper back.
- The cause was found by logging shell32's imports in the desktop process.

Evidence: `tests/desktop-listview.c`.

## `user32-expand-icon-file-names`

Scope: every program

user32: expands environment variables in an icon file name (`%SystemRoot%\system32\...`) before searching for the file.

- Windows: on the reference Windows 7 machine, `ExtractIconExW` and `PrivateExtractIconsW` return icons for the unexpanded name.
- Before: icons such as the one of Windows 2000's "プログラムのアクセスと既定の設定" (Set Program Access and Defaults) were the generic icon.

Evidence: `tests/expand-paths.c`.

## `setupapi-addreg-view-flags`

Scope: every program (lines without the flags behave as before)

setupapi: `AddReg` and `DelReg` write to the registry view given by `FLG_ADDREG_64BITKEY` (0x1000) and `FLG_ADDREG_32BITKEY` (0x4000), the same as Windows.

- Before: when a 32-bit process processed an INF, everything went into `Wow6432Node`.
- With the patch, the defaults that a Windows 2000 prefix takes from the setup INFs (`IniFileMapping` and others) also go into the 64-bit view. The screen saver chosen in "画面のプロパティ" (Display Properties) goes into the user's registry instead of `system.ini`, and the session launches it.
- A `DelReg` line deletes the value regardless of the other flags (measured on Windows 2000). Wine skipped lines without `FLG_ADDREG_DELREG_BIT`, so the `font.inf` of Windows 2000 and XP could not delete the previous `LogPixels`, and the DPI did not change.

## `win32u-enumerate-linked-charsets`

Scope: every program (`DEFAULT_CHARSET` enumeration behaves as before)

win32u: when one character set is enumerated, also returns a font for a character set that the font gets through font system linking (`FontLink\SystemLink`).

- Windows: the same as measured on Japanese XP SP3. Tahoma has no Japanese code page, but asking for `SHIFTJIS_CHARSET` returns Tahoma regular and bold. With `DEFAULT_CHARSET`, only the font's own character sets are returned, as before.
- Before: Windows 2000's "画面のプロパティ" (Display Properties) warned "言語設定に不適切なフォント" (font unsuitable for the language settings) every time the default color scheme "Windows スタンダード" (Windows Standard, with Japanese Tahoma) was selected.

## `user32-loadtransparent-rle`

Scope: every program (no opt-in)

user32: `LoadImage` with `LR_LOADTRANSPARENT` reads the first pixel of a run-length encoded bitmap (`BI_RLE8`, `BI_RLE4`) as the color of the first run (in absolute mode, its first pixel), the same as Windows.

Before: Wine read the first byte of the bits (the run length) as the pixel and replaced the color of another palette entry. The computer picture on the "全般" (General) tab of Windows 2000's "システムのプロパティ" (System Properties) (RLE4 with a magenta background, loaded with `LR_LOADTRANSPARENT` and `LR_LOADMAP3DCOLORS`) appeared on a magenta square.

## `urlmon-shell-zone-names`

Scope: Windows 2000, XP and Windows 7 shells (ReactOS and unmodified Wine keep Wine's translations)

urlmon: returns the names and descriptions of the standard zones (0 to 4) from the registry, the same as Windows.

- The prefix puts in the names from the urlmon.dll of the installation media (Windows 2000 and XP: `REGINST`; Windows 7: `urlmon.dll.mui`).
- Before: Wine used its own translations ("マイ コンピューター" (My Computer), "制限済みサイト" (Restricted Sites)), and the names in Internet Options differed from XP and Windows 7.

## `user32-listbox-setfont-integral-height`

Scope: always (same behavior as Windows)

user32, comctl32: on `WM_SETFONT`, a list box that keeps its height at an integral multiple of the item height readjusts to the new item height.

- Windows: behavior measured on XP.
- Before: the height stayed at the 18 px of the system font, and the empty AM/PM field of Windows 2000's "日付と時刻" (Date and Time) stuck out in white below the frame of the time field.

## `opengl32-single-buffered-front-present`

Scope: always (same behavior as Windows)

opengl32: treats a single-buffered context that does not call `glDrawBuffer` as drawing to the front buffer, and shows it on screen at `glFlush` (the same as Windows).

Before: nothing was displayed, and Windows 2000's "3D パイプ" (3D Pipes) was completely black. The XP version is double-buffered and was not affected.

## `win32u-sizing-from-pointer`

Scope: always (same behavior as Windows)

win32u: during window resizing, computes the rectangle of each step from where the pointer grabbed the frame, not from the rectangle that `WM_SIZING` returned for the previous step. `WM_MOVING` carries over the previous rectangle.

- The pointer can also move a window that lies outside the work area (such as the taskbar) outward from the work area.
- Windows: behavior measured on XP.
- Before: the taskbar, which sets its height in units of rows, did not grow taller with a slow drag and never became shorter (Windows 2000 and XP).

Source: the problem that 0214 in yuyukkuri's PR #14 found.

## `win32u-gradient-fixed-step`

Scope: always (same behavior as Windows)

win32u: advances the rectangle gradient of `GradientFill` in steps truncated to 16.16 fixed point, the same as Windows.

- Evidence: measured on XP with 6 gradients and 1271 pixels; all match.
- Before: Wine interpolated exactly, and was 1 brighter in places.

Source: the problem that 0180 and 0201 of PR #14 found.

## `user32-icon-color-count`

Scope: always (same behavior as Windows)

user32: among icon images of the same size and depth, chooses the one with more colors (`bColorCount`) for color and the one with fewer for monochrome, regardless of order.

- Windows: measured on XP in 36 cases; all match.
- Before: Wine chose the first one, so FreeCell's 8-color image was selected.

Source: the problem that 0176 of PR #14 found.

## `user32-icon-shrink-average`

Scope: always (same behavior as Windows)

user32: when shrinking an icon, takes the average weighted by the area of the source pixels (every pixel matches XP at 2:1). Enlarging is unchanged.

Before: stretching with `BLACKONWHITE` crushed the colors, and the small icons of FreeCell and Minesweeper, which have only 32×32 images, became black shadows.

Source: yuyukkuri's PR #14.

## `win32u-caption-gradient-edges`

Scope: always (same behavior as Windows)

win32u: in the classic title bar gradient, makes the solid color behind the icon as wide as the bar height, and extends the gradient to 2 pixels before the buttons.

- Evidence: measured on XP with `SetWindowTheme`; also matches the Windows 2000 measurement of 0177 in PR #14.
- Before: both ends were 2 pixels to the left.

## `gdi32-eudc`

Scope: always (works only when a user-defined character font is registered)

gdi32, win32u, wow64win: `EnableEUDC` loads the user-defined characters (EUDC) font registered for the process's ANSI code page (`HKCU\EUDC`, `SystemDefaultEUDCFont`).

- Disabling and then enabling rereads the font even if it is the same file, so shapes saved in the Private Character Editor appear in that process (0203 of PR #14).
- The patch adds `GetEUDCTimeStamp(ExW)`.
- Before: `EnableEUDC` only returned FALSE, and saving in the Private Character Editor failed with "EnableEUDC() Error" (0185 of yuyukkuri's PR #14).

## `win32u-eudc-glyph-substitution`

Scope: always (same as above: only when a user-defined character font is registered)

win32u: draws the characters U+E000 to U+F8FF with the user-defined characters font.

- The glyphs are fitted to the cell height of the base font. Code points that have no user-defined character keep the base font.
- Drawing, widths, ABC widths and string extents all go through the same substitution.
- Initialization uses `pthread_once`.

Source: 0190 of PR #14.

## `comctl32-treeview-width-after-custom-draw`

Scope: —

comctl32: after the custom draw of a tree view item (`CDDS_ITEMPREPAINT`), measures the text width again if the width was cleared for remeasurement.

Before: the management console (MMC 1.2) of an unmodified Windows 2000 SP4 asks for the callback text of the item at that point. Wine cleared the width because of this, drew the text into a 4-pixel frame, and no names appeared in the trees of Computer Management and Event Viewer.

## `win32u-drawcaptiontemp-pushed-dither`

Scope: —

win32u: `DrawCaptionTemp` with `DC_INBUTTON` and `DC_ACTIVE` (a pressed button) fills a checkerboard of the button face and highlight colors, regardless of the DC's text and background colors.

- The Windows 2000 taskbar is an owner-drawn tab control and draws the active button this way. The DC holds the tab control's face color and black, so Wine showed plain gray.
- Evidence: on a Windows 2000 SP4 virtual machine (VM), the same checkerboard appeared with 4 different settings of the DC colors.

## `kernelbase-compare-string-stop-on-null`

Scope: every program (no opt-in; same behavior as Windows)

kernelbase: with `NORM_STOP_ON_NULL` (0x10000000), `CompareString` ends each string at the first null within its length.

- Windows: the same as measured on XP SP3 and Windows 7 SP1.
- Before: Wine accepted and ignored the flag, and compared even the bytes after the null.
- `StrIsIntlEqual` of the XP and Windows 7 shlwapi compares with this flag. The XP Start menu checks `UserAssist` value names with it.

## `win32u-scroll-corner-size-grip`

Scope: XP, Windows 7 and Windows 2000 sessions

win32u, user32, uxtheme: implements the size grip in the scroll bar corner.

- At the bottom-right corner of a resizable window (for a child window, when it reaches the corner of the parent's client area), Wine draws the same grip as Windows and makes the hit test return `HTBOTTOMRIGHT`. A child's grip resizes the top-level window.
- With `WS_EX_LEFTSCROLLBAR`, the grip is drawn mirrored at the bottom left. The hit test is `HTBOTTOMLEFT` on Windows 7 and `HTHSCROLL` on Windows 2000 and XP. The XP style draws no grip on the left.
- The grip of `DrawFrameControl` also has the same shape as Windows. It matches real Windows 2000, XP and 7 pixel for pixel at sizes 4 to 48 pixels.
- Before: Wine only filled the corner 1 pixel narrower, and pressing the grip did nothing.

## `server-hook-counts-removed-hooks`

Scope: every program

server: does not subtract a hook that was removed during chain execution from the count a second time at thread exit.

Before: the hook count of a thread became negative, wineserver stopped on an assert, and registry changes not yet written out at the end of the session were lost. Changing the font size in "画面のプロパティ" (Display Properties) and restarting reverted the change.

## `user32-themed-caption-button-widths`

Scope: XP and Windows 7 sessions

user32, uxtheme: while a visual style is active, derives the caption button widths returned to programs from the style.

- XP: `SM_CXSIZE`, `SM_CXSMSIZE` and `iCaptionWidth` of `NONCLIENTMETRICS` come from the style's caption height and small button width (on real XP, 25 and 17 at 96 DPI, and 31 and 21 at 120 DPI).
- Windows 7: `SM_CXSIZE` and `iCaptionWidth` come from the caption height and the aspect ratio of the style's close button image (28x17). `SM_CXSMSIZE` comes from the small caption height and the small close button image (35 and 20 on real Windows 7 Basic, independent of the configured width).
- Before: choosing a theme in "個人設定" (Personalization) made the width 21, and the Windows 7 Basic buttons became square.
- Tool windows also get the small caption, frame and close button drawn with the style, as on real XP and Windows 7 (13x13 in XP Luna, 16x16 in Windows 7). The corners are square, and no icon is drawn. The hit test of the close button matches that size, and the rest of the caption is `HTCAPTION`. Before, Wine drew a classic gradient caption and frame; on XP a large close button picture lay on it, and the hit area was 25 px wide.
- The saved values do not change, and the `Classic*` functions of uxtheme return them.

## `comdlg32-item-dialog-default-title`

Scope: every program (no opt-in)

comdlg32: when `IFileDialog::SetTitle` receives an empty title, uses the default title ("開く" (Open), "名前を付けて保存" (Save As), "フォルダーの選択" (Select Folder)).

- Before: .NET Windows Forms passes an empty title even for programs that set no title, so the title bar was empty.
- A save dialog without a set title is also titled "名前を付けて保存" (Save As), not "保存" (Save).

## `oleacc-std-accessible-proxy`

Scope: every program (no opt-in)

oleacc: implements `CreateStdAccessibleProxyA/W`, which creates the standard accessible object of a given class instead of the window's class.

Before: it was a stub, and XP Explorer crashed when `srchctls.dll`, which draws the balloon of Search Companion, called it.

## `browseui-autocomplete-class`

Scope: prefixes that registered the class this way

browseui: when asked for the autocomplete class, hands out shell32's class.

The XP Explorer prefix registers this class to `browseui.dll`, the same as XP (XP's search input box uses it). Other programs get Wine's autocomplete as before.

## `ntdll-query-registry-table-end`

Scope: every program (no opt-in)

ntdll: ends the table of `RtlQueryRegistryValues` at an entry that has no function and no `SUBKEY` or `DIRECT` flag, whatever its name.

- Windows: measured on XP.
- Before: XP's `query.dll` does not set the name of the last entry, so a search for contained text ended in an exception and found nothing.

## `win32u-registry-link-reopen`

Scope: every program (no opt-in)

win32u: when repointing an existing registry link, opens the link itself, not the link target.

Before: after the primary monitor was unplugged, Wine read the unplugged monitor's values as the position and size of the remaining monitor, and the taskbar stayed at its old position.

## `winex11-unplugged-primary`

Scope: every program (no opt-in)

winex11: does not treat the CRTC of an unplugged monitor (which remains until it is removed) as the primary monitor.

Before: Wine could not read the monitor list, and `WM_DISPLAYCHANGE` did not arrive.

## `winex11-wm-state-deleted`

Scope: every program (no opt-in)

winex11: does not take a `WM_STATE` that was deleted before it was read as the window's state.

Before: restoring several Linux windows at the same time often left windows without frames.

## `kernelbase-replacefile-keep-attributes`

Scope: every program

kernelbase: a file swapped in by `ReplaceFile` keeps the attributes of the original file.

- Windows: combinations of hidden, system and temporary were measured on Windows 7 SP1.
- Before: the file got the new file's attributes. Shortcuts that the Windows 7 shell writes to a hidden temporary file and then swaps in ("ショートカット" (Shortcut) under "新規作成" (New)) became invisible.

Evidence: `tests/replace-attributes.c`.

## `server-keep-window-dpi`

Scope: every program (no opt-in)

server: fixes a problem where the whole screen could be repainted every time a program was launched.

Before: when the driver set the desktop size without a DPI, the server remembered a DPI of 0. The size then looked like 0 to the next program, which set it again. Whether this happened depended on the startup order of the session.

## `win32u-track-mouse-leave-over-other-window`

Scope: every program (no opt-in)

win32u: when `TrackMouseEvent` is requested while the cursor is over another window, sends `WM_MOUSELEAVE` immediately.

- Before: after `win32u-mouse-leave-over-other-windows` made Wine search all windows for the window under the cursor, the "not inside the tracked window" check no longer matched.
- The Windows 7 Start button stayed lit when the pointer left it quickly, or after the Start menu was closed while the system was under load.

## `quartz-vmr7-null-notify`

Scope: every program (no opt-in)

quartz: the default surface allocator of VMR-7 (Video Mixing Renderer) accepts `AdviseNotify(NULL)` (removing the notification).

Before: XP's Windows Media Player 9 calls it while opening a video, and reading NULL crashed the player on every video.

## `quartz-graph-built-by-other-thread`

Scope: every program (no opt-in)

quartz: when a filter is added to a graph without a thread (`CLSID_FilterGraphNoThread`) from a thread other than the creator, creates the filter on the same shared thread as a graph with a thread.

Before: Windows 2000's Windows Media Player opens files on a thread that exits quickly, so the video window disappeared with it, and only a white rectangle was visible.

## `quartz-late-cant-cue`

Scope: every program (no opt-in)

quartz: starts the graph also when a filter answers "cannot cue" (`VFW_S_CANT_CUE`) only after the pause.

Before: Wine only stopped waiting and did not start the graph. In XP's Windows Media Player 9, MP3 and WMV stayed at "再生中" (playing) and did not advance from 0 seconds.

## `ole32-single-writer-storage`

Scope: every program (no opt-in)

ole32, coml2: implements creation of a direct-mode compound file with a single writer that allows readers (`STGM_DIRECT_SWMR`), and `IDirectWriterLock`.

- Before: Windows 7's Sticky Notes could not create this file and exited right after starting.
- Evidence: the results were compared with Windows 7 with a two-process probe.

## `kernel32-unregister-recovery-callback`

Scope: every program (no opt-in)

kernel32: implements `UnregisterApplicationRecoveryCallback` (it only returns S_OK; registration also does nothing).

Before: Windows 7's Sticky Notes crashed on closing.

## `msdrm-window-protected`

Scope: every program (no opt-in)

msdrm: implements `DRMIsWindowProtected` (answers that no window is protected).

Before: Windows 7's Snipping Tool crashed right after taking a snip.

## `win32u-surrogate-pairs`

Scope: every program (no opt-in)

win32u, winex11, gdi32: computes the width of and draws a surrogate pair (characters U+10000 and above) as one character.

- Before: Wine looked up a font for each half, so the result was always "□□" (the "𠮷" in file names, the "1/x" key of the Windows 7 Calculator).
- A character that is in no font becomes a single "□".

## `kernelbase-get-file-mui-path`

Scope: every program (no opt-in)

kernelbase: implements `GetFileMUIPath` (the location of a file's per-language file).

- Before: it was a stub.
- The Windows 7 management console uses it to open the console of the language in use (`ja-JP\services.msc`).
- Evidence: 87 kinds of calls give the same results as Windows 7.

## `services-query-failure-actions`

Scope: every program (no opt-in)

sechost, services: answers "none" to a query for a service's "回復" (Recovery) settings.

- Before: the query failed, and the properties did not open in the Windows 7 "サービス" (Services).
- Limitation: saving and executing the settings are still not done, as before.

## `shell32-link-window`

Scope: every program (no opt-in)

shell32: ordinals 258 and 259 (`LinkWindow_RegisterClass`, `LinkWindow_UnregisterClass`) register and unregister "Link Window", a text control with links (uses the SysLink of comctl32 6 under another name).

Before: they returned TRUE without registering, and the first explanation of XP's On-Screen Keyboard and its About box failed with "ダイアログが作成できません" (cannot create the dialog).

## `comctl32-syslink-other-attributes`

Scope: every program (no opt-in)

comctl32: treats a SysLink link as a link even if it has attributes other than `href` and `id`.

## `win32u-drawcaptiontemp-return`

Scope: every program (no opt-in)

win32u: `DrawCaptionTemp` returns whether the text (`DC_TEXT`) fits in the width (FALSE if it does not fit).

- Before: it always returned FALSE, and the Windows 2000 taskbar considered every button's title truncated.
- Evidence: `tests/drawcaptiontemp-return.c` confirmed the same values as on a Windows 2000 SP4 VM.

## `advapi32-installapplication`

Scope: all

advapi32: `InstallApplication` (the public API that installs software deployed by Group Policy) returns `CS_E_PACKAGE_NOTFOUND` when there is no deployment.

- Windows: the same value as `tests/install-application.c` on Windows 7.
- Before: it was unimplemented, and Windows 7's Explorer crashed when opening a file with no association.

## `kernelbase-user-classes-root`

Scope: all

kernelbase: shows the user's `HKCU\Software\Classes` overlaid on `HKLM\Software\Classes` in `HKEY_CLASSES_ROOT`.

- Windows: documented behavior.
- Reads and enumeration take the user's entries first. Values are written to the user's key if it exists. New keys are written to `HKLM`.
- Before: Wine showed only `HKLM`, so Windows 7's "この種類のファイルを開くときは、選択したプログラムをいつも使う" (Always use the selected program to open this kind of file) had no effect the next time.
- COM class lookup is handled by `combase-ole32-user-classes`.

Evidence: the results of `tests/classes-root.c` are the same as on Windows 7.

## `combase-ole32-user-classes`

Scope: all

combase, ole32: also uses COM classes registered only for the user (`HKCU\Software\Classes`).

- Before: they opened only `HKLM` themselves. They now leave this to the registry functions (`kernelbase-user-classes-root`).
- Windows Vista and later do not show the per-user entries to elevated administrator programs, but this patch makes no such distinction.

## `comctl32-dsa-deleteitem`

Scope: all

comctl32: makes the return value of `DSA_DeleteItem` TRUE or FALSE, and shrinks the array, in steps of the growth increment, only when the surplus exceeds the increment. The memory of an array that became empty remains.

- Before: deleting the last item shrank the array to size 0. XP's shell32 still reads that item, and it crashed on "一覧からプログラムを選択する" (Select the program from a list) for a file with no association.

Evidence: the values of `tests/dsa.c` are the same as on XP.

## `shell32-shell-link-data-blocks`

Scope: all

shell32: saving a shortcut (`.lnk`) keeps the extra data blocks and flags that were read.

- The patch also fixes a bug that wrote a relative path without its flag and corrupted the file.
- It implements add, get, remove and `SetFlags` of `IShellLinkDataList`.
- Windows: measured on XP SP3 and Windows 7 SP1.

Evidence: `tests/link-blocks.c`.

## `quartz-reuse-spare-filters`

Scope: all

quartz: during automatic filter connection, does not discard a filter that could not connect to one pin, and reuses it for the next pin.

- Windows: measured on XP SP3.
- Before: XP's Windows Media Player 9 remembers the video renderer that was created first, so recreating it made AVI files such as Cinepak play audio only.

Evidence: `tests/graph-callback.c`.

## `ddraw-surface-desc-without-draw-texture`

Scope: all

ddraw: `SetSurfaceDesc` does not fail when it sets a format that cannot be used for drawing, such as 8-bit (the same handling as at creation).

Before: the visualizations of XP's Windows Media Player 9 were completely black.

## `winegstreamer-avi-decoded-formats`

Scope: all

winegstreamer: also offers formats other than I420 for AVI video that GStreamer decodes (MPEG-4 v2, Xvid, H.264, Motion JPEG and others).

- Before: Windows Media Player's video renderer did not accept I420, and only audio played.
- Video that is uncompressed in the file has only one format, the same as Windows.

## `services-query-dependencies`

Scope: all

services, sechost: `QueryServiceConfig` returns the service's dependencies (they were always empty).

## `wbemprox-service-dependencies`

Scope: all

wbemprox: answers service dependencies through WMI (`Win32_DependentService`; `AssocClass`, `ResultClass` and `Role` of `ASSOCIATORS OF`). `IWbemServices` can be passed to another thread.

The "依存関係" (Dependencies) tab of the properties in the Windows 7 "サービス" (Services) uses this.

## `kernelbase-PathIsValidChar-letters`

Scope: all

kernelbase: `PathIsValidCharA` and `PathIsValidCharW` return 1 for letters (A to Z, a to z) with any class.

- Windows: measured on Windows 8.1.
- Before: they returned the class value itself (484 for 484), and 0 for class 0.
- The Windows 8.1 shell32 calls them with 484 for each character of a path and expects 1.

Evidence: `tests/path-valid-char.c`.

## `server-dump-deleted-keys`

Scope: every program (no opt-in)

server: does not crash when the object list written out on SIGHUP contains a registry key that was deleted while still open.

Before: wineserver crashed when a session was forcibly ended (for example with `loginctl terminate-session`).

## `comdlg32-documents-folder`

Scope: every program (no opt-in)

comdlg32: a file dialog opens in "マイ ドキュメント" (My Documents) if the working folder has no file of the selected type.

Before: it considered files of every type (even when "すべてのファイル" (All Files) was not selected), so Notepad's first "名前を付けて保存" (Save As) opened in the home folder.

Source: LunaticOS L0052.

## `ntdll-battery-energy-units`

Scope: all

ntdll: reads the charge level of batteries that report capacity in Wh (sysfs `energy_full`, `energy_now`, `power_now`; ThinkPad, Let's Note and others).

Before: it read only `charge_*`, and `GetSystemPowerStatus` always reported 100% for such batteries.

## `comctl32-rebar-size-colors-cursors`

Scope: all

Four fixes of the rebar control:

- `RB_SIZETORECT` returns the resulting height with `RBSTR_CHANGERECT`.
- A color scheme change updates the band colors.
- The height of a band without `cyIntegral` is kept between the minimum and the maximum.
- A shared cursor is not destroyed.

Source: LiberNT.

## `comctl32-listview-header-hit-test`

Scope: all

A list view answers `LVHT_NOWHERE`, not "above", for a point on its header. It does not divide by 0 when the text height is 0.

Source: LiberNT.

## `comctl32-repaint-focus-timers`

Scope: all

This patch makes four fixes:

- A status bar repaints the trace of where it was after it moves.
- A tree view does not draw the focus rectangle when hiding it is requested.
- The tooltip timer of a deleted tool is stopped.
- The "今日" (Today) action of the calendar releases the mouse capture first.

Source: LiberNT.

## `comctl32-v6-listbox-typed-prefix`

Scope: all

In a sorted list box, characters typed in succession are searched for as the prefix of a string. An open combo box does not close when you type. `LB_SETTOPINDEX` rejects out-of-range values, and a list that opens upward keeps its height.

Source: LiberNT.

## `comdlg32-printdlg-freed-printer`

Scope: all

The print dialog does not double-free the information of a printer that cannot be opened. It frees the `DEVMODE` of page setup in the correct way.

Source: LiberNT.

## `comctl32-themed-button-ideal-size`

Scope: every program (no opt-in)

comctl32: adds the theme's content margins to `BCM_GETIDEALSIZE` of a themed button, the same as Windows.

Before: only 1 pixel above, below, left and right of the text was added, so the button height in the Windows 7 task dialog (Paint's "保存しますか?" (Do you want to save?)) was 17 pixels instead of 23.

## `dlls-thread-execution-state`

Scope: all; what the X11 driver tells the session: external-shell sessions

wineserver, ntdll, kernel32, winex11: a program that calls `SetThreadExecutionState` with `ES_SYSTEM_REQUIRED` keeps Power Options' standby away, with `ES_DISPLAY_REQUIRED` the monitor's power saving. Neither keeps the screen saver away, as on Windows ("This function does not stop the screen saver from executing"). Programs refuse that with `dlls-external-screen-saver-question`.

- Each thread has its own state, and the function returns the one before. `ES_USER_PRESENT`, and `ES_AWAYMODE_REQUIRED` without `ES_CONTINUOUS`, fail.
- In the session, the driver writes what is held to the root window's property `_YESTERDESK_NT_AWAKE` (a window of the holder, the `ES_` flags held, those asked for once). `session/idle-watch.c` follows it and owns the selection `_YESTERDESK_NT_IDLE_WATCH` while it runs. If the holder's window goes, nothing is held.
- Without that selection the driver calls `XResetScreenSaver`, which holds off the screen saver too: X has one idle time. For this, wineserver repeats the message every 30 seconds while something is held. It has no timer when nothing is.

Before: the value was only stored, one for the whole process, and the monitor went off in the middle of a film.

Evidence: `tests/execution-state.c`, `tests/awake-state.sh`, `tests/idle_watch.py`.

## `ntdll-processor-current-speed`

Scope: all

ntdll: `CurrentMhz` of `ProcessorInformation` is the processor's clock of the moment (cpufreq's `scaling_cur_freq`).

Before: it was the highest clock, the same as `MaxMhz`. It still is where Linux has no cpufreq file for it.

Evidence: `tests/processor-speed.c`.

## `win32u-mouse-leave-hit-transparent`

Scope: every program (no opt-in)

win32u: a window that answers `WM_NCHITTEST` with `HTTRANSPARENT` at the mouse position counts as left. A `TrackMouseEvent` request from a window that the mouse is not over no longer ends the tracking of another window.

Windows: "If the mouse is not over the specified window or area, a leave notification is generated immediately and no further tracking is performed" (`TRACKMOUSEEVENT`).

Before: after the pointer moved from a Windows 7 taskbar item to the empty part of the taskbar, the item stayed lit and its tip stayed open, also after the pointer had left the taskbar.

Evidence: `+win,+message` traces, and pictures of the taskbar after five ways to leave an item.

## `win32u-popup-menu-exclude`

Scope: all

win32u: a menu opened with TrackPopupMenuEx does not cover the rectangle of TPMPARAMS when there is room beside it. The rules are those measured for CalculatePopupWindowPosition.

Before: the menu of a toolbar button near the bottom of the screen covered the button.

Evidence: `tests/popup-exclude.c`.

## `dlls-power-requests`

Scope: all

wineserver, kernel32: `PowerCreateRequest`, `PowerSetRequest` and `PowerClearRequest` keep the system or the display awake, through what `dlls-thread-execution-state` has.

- A request is counted for each type and ends with its last handle, also when the program is killed.
- `PowerRequestExecutionRequired` is as `PowerRequestSystemRequired`. The away mode holds nothing.

Before: all three reported success and did nothing.

Evidence: `tests/power-request.c`, `tests/awake-state.sh`.

## `wtsapi32-session-notifications`

Scope: all; the message: external-shell sessions

wtsapi32: windows registered with `WTSRegisterSessionNotification` get `WM_WTSSESSION_CHANGE` when the screen is locked and unlocked.

- The registrations are counted in the window's property `YesterdeskNtSessionNotify`. `session/screen.c` runs `linux-desktop.exe --session lock` (or `unlock`), which posts the message to the windows that have it.
- The other events do not come.

Before: registering succeeded, and no message came.

Evidence: `tests/power-notify.c`, `tests/power-notify.sh`.

## `user32-win32u-power-setting-notifications`

Scope: all; changes: external-shell sessions

user32, win32u: windows registered with `RegisterPowerSettingNotification` get `PBT_POWERSETTINGCHANGE` with the value of now, and again when it changes.

- Known are the power source, the battery's percentage, the power plan's personality and the display (always on). Only the first two are followed: a property of the window has the last value, and `linux-desktop.exe --power status` sends the new one.
- Not told: a change of the plan, the display's going off, services, `PowerSettingRegisterNotification`.

Before: no message came, and the structure could not go from one process to another.

Evidence: `tests/power-notify.c`, `tests/power-notify.sh`.

## `powrprof-platform-role`

Scope: all

powrprof: `PowerDeterminePlatformRole` is the ACPI profile of `/sys/firmware/acpi/pm_profile`; without it, mobile with a battery and desktop without one.

Before: always desktop.

Evidence: `tests/power-notify.c` (`role`).

## `win32u-defer-not-topmost`

Scope: every program (no opt-in)

win32u: in a `DeferWindowPos` batch, a window that is not topmost and goes after a topmost window goes under all the topmost windows. It does not become topmost. `SetWindowPos` alone is as before.

Before: with Task Manager open, every window was topmost after Show Desktop was pressed twice, because Explorer restores the windows in such a batch. New windows then opened behind them.

Evidence: the calls of Explorer in a `+win` trace, and `tests/defer-topmost.c`. Not compared with a real Windows.

## `shell32-app-paths-quoted`

Scope: every program (no opt-in)

shell32: a value of `App Paths` may have quotes and variables (`REG_EXPAND_SZ`). The variables are expanded and the quotes are taken off.

Before: a Wine program could not start `wordpad`, because XP's `WORDPAD.INF` writes `"%ProgramFiles%\Windows NT\...\WORDPAD.EXE"`.

Evidence: `tests/app-path.c`, and `wordpad` in an XP session.

## `secur32-old-client-protocols`

Scope: every program (no opt-in)

secur32: a client that names no protocol newer than TLS 1.0 gets TLS 1.0 to 1.2, as far as they are enabled.

Before: Internet Explorer 6 asked for SSL 2 and SSL 3, and no `https` page opened.

Windows: XP offers only what the program names. The difference is on purpose, because no present site takes SSL 3.

Evidence: `tests/old-https.c`, and Internet Explorer 6 in an XP session with a local server.

## `wintrust-https-policy`

Scope: every program (no opt-in)

wintrust: `WinVerifyTrust` with `HTTPSPROV_ACTION` builds the certificate chain and checks it with `CERT_CHAIN_POLICY_SSL`. The checks that the program turns off in `HTTPSPolicyCallbackData` stay off.

Before: the two functions were stubs, and every certificate was accepted without a warning.

Evidence: `tests/old-https.c`. In an XP session, Internet Explorer 6 opens a page with a trusted certificate, and shows its security alert for an unknown authority and for a wrong name.

## `win32u-track-mouse-keeps-hover`

Scope: every program (no opt-in)

win32u: a `TrackMouseEvent` call only for `TME_LEAVE` adds to an active `TME_HOVER` request for the same window and area. Only `TME_CANCEL` ends the request.

Before: each call replaced the one before it. The clock of Windows 7 showed no tip with the date, because `DefWindowProc` asked for `WM_NCMOUSELEAVE` after the taskbar had asked for `WM_NCMOUSEHOVER`.

Evidence: `tests/track-hover.c`, a `+relay` trace of the taskbar, and Microsoft's page on `TRACKMOUSEEVENT`.

## `shell32-computer-display-name`

Scope: every program (no opt-in)

shell32: number 752 is `SHGetComputerDisplayNameW`. It gives the name of the computer, without its description.

Before: nothing had the number, and Windows XP's `LogonUI.exe` ended.

Evidence: `LogonUI.exe` starts. The name and the parameters are from ReactOS's `shell32.spec`.

## `win32u-narrow-shape-strips`

Scope: every program (no opt-in)

win32u: a strip of a window's shape that starts and ends in the same 8 pixels keeps its inside.

Before: the strip kept the pixels after its right edge in place of its own. The tip of XP's balloons was cut out, and a mirrored triangle stood beside it.

Evidence: `tests/window-shape.c` shows a triangle, and `tests/window-shape.py` compares it with the shape that the X server has.

## `ntdll-library-references-while-unloading`

Scope: every program (no opt-in)

ntdll: a library that is loaded again while another one is being unloaded takes its dependencies again.

Before: the library had already released them, and its next release dropped them a second time. The Windows 7 `devmgr.dll` loads and frees `SysClass.dll` ten times while it is unloaded, so `SHLWAPI.dll` disappeared and `mmc.exe` (Device Manager) crashed when it was closed.

Evidence: `tests/unload-references.c`, and a `+module` trace of `mmc.exe`.

## `user32-shell-font-dialogs`

Scope: every program (no opt-in)

user32: a dialog from an extended template with `DS_SHELLFONT` and the font "MS Shell Dlg" uses "MS Shell Dlg 2", which is Tahoma.

Before: it used Microsoft Sans Serif. Most dialogs of Windows XP and 7 are such dialogs, for example "About Windows".

Windows: an old template, or one with only `DS_SETFONT`, keeps its font.

Evidence: `tests/dialog-font.c` gives the same 16 lines on Windows 7 SP1.

## `rundll32-error-boxes`

Scope: external-shell sessions

rundll32: a message box says when the library or its function is missing.

Before: only a line in the log.

The first sentence is in English in every language. Setup runs without the box, because nobody is there to close it.

## `winver-title`

Scope: every program (no opt-in)

winver: the title is "About Windows". The Windows 7 session has the real `winver.exe`.

## `riched20-set-rect-and-caret`

Scope: every program (no opt-in)

riched20: after `EM_SETRECT` the text starts at the left edge of the rectangle, also with a selection bar, and the caret follows.

Before: in WordPad, the text started 8 pixels to the right of the margin, and the caret of a new document stood at the left edge of the window.

Remaining difference: Windows lays the text out for the target device (`EM_SETTARGETDEVICE`), so the spaces between its letters differ a little.

Evidence: `tests/richedit-rect.c` on Windows 7 SP1 and in the session.

## `rpcrt4-uuid-without-adapter`

Scope: every program (no opt-in)

rpcrt4: `UuidCreateSequential` returns `RPC_S_OK` also on a computer without a network adapter.

Before: it returned `RPC_S_UUID_LOCAL_ONLY`. Explorer of Windows 7 then left out the picture of the details pane and of the preview pane.

Windows: without an adapter, the node of the UUID is random and has the multicast bit.

Evidence: `UuidCreateSequential` on Windows 7 SP1 without an adapter, and `tests/uuid-sequential.c`.

## `dinput-joy-config-access`

Scope: every program (no opt-in)

dinput: `SetCooperativeLevel`, `Acquire` and `Unacquire` of `IDirectInputJoyConfig8` work.

Before: they failed, and Microsoft's Game Controllers (`joy.cpl`) closed at once.

Not done: the other methods of the interface that Wine has as stubs.

Evidence: `joy.cpl` of Windows XP and of Windows 7 opens.

## `msi-own-helper-program`

Scope: every program (no opt-in)

msi: custom actions in a DLL and the `MSIServer` service run in `winemsiexec.exe`, which is built from the source of Wine's `msiexec.exe`.

Before: they ran in `msiexec.exe`, with a protocol of Wine (`-Embedding`). With Microsoft's `msiexec.exe` in place, such an installation waited for ever.

Evidence: a package with such an action, installed with the `msiexec.exe` of Windows XP and of Windows 7.

## `ntdll-windows-7-is-no-server`

Scope: every program (no opt-in)

ntdll: a program whose Windows version is set to `win7` gets the product type `VER_NT_WORKSTATION`.

Before: `VER_NT_SERVER`, because `win7` and `win2008r2` were exchanged. System Information said "Windows Server 2008 R2".

Evidence: "OS Name" in Microsoft's System Information.

## `drivers-names-of-windows`

Scope: every program (no opt-in)

hidclass.sys and others: Device Manager shows these devices with names of Windows, for example "HID-compliant device" and "USB Root Hub".

Before: "Wine HID device", "Wine USB bus driver" and similar names.

## `riched20-target-device`

Scope: every program (no opt-in); tabs, `YESTERDESK_NT_SHELL=win7`

riched20: measures text and breaks lines as Windows does.

- Font sizes, indents, tabs, spacing and the line width are rounded to the nearest pixel.
- `EM_SETTARGETDEVICE` uses its device: one of another resolution than the screen's breaks the lines by its own text widths. The text keeps the screen's widths.
- The space after a word hangs past the margin.
- Text after a bullet lines up with the lines below.
- A new zoom no longer keeps the old letter widths.

Before: Calibri 11 in WordPad was 14 pixels high instead of 15, so "Hello World 123" was 90 pixels wide instead of 98. Words that just fitted went to the next line.

Windows: measured with `msftedit.dll` of Windows 7 SP1 at 96 DPI, without a target, with the screen, and with a 600 DPI printer.

Evidence: `tests/richedit-target.c` passes on Windows 7 and here (134 checks).

## `rpcrt4-endpoints-with-objects`

Scope: every program (no opt-in)

rpcrt4, rpcss: `RpcEpResolveBinding` finds an endpoint that was registered with object UUIDs.

Before: `RpcEpRegister` stored the pointers of the UUID vector and not the UUIDs, and the object of the binding was not sent.

Windows: an endpoint without an object answers for every object.

Evidence: `LogonUI.exe` of Windows 7, which registers its interface with such a UUID.

## `kernelbase-access-masks-and-messages`

Scope: every program (no opt-in)

kernelbase, kernel32: `QuerySecurityAccessMask`, `SetSecurityAccessMask` and `PrivCopyFileExW` exist. `FormatMessage` refuses a buffer of more than 64K.

Before: Microsoft's `cacls.exe` ended at the missing functions.

## `sechost-control-service-ex`

Scope: every program (no opt-in)

sechost: `ControlServiceExW` exists. Microsoft's `sc.exe` of Windows 7 uses it.

## `setupapi-published-infs`

Scope: every program (no opt-in)

setupapi: `SetupEnumPublishedInfW` lists the published INF files. `pnputil -e` uses it.

## `advapi32-timed-shutdown`

Scope: every program (no opt-in)

advapi32, wineboot: `InitiateSystemShutdown(Ex)` and `InitiateShutdown` count down, and `AbortSystemShutdown` stops them.

Before: stubs.

Not done: shutting down another computer, and showing the message.

## `wbemprox-processes-and-names`

Scope: every program (no opt-in)

wbemprox: `Win32_Process` has `CSName`, its times, `SessionId`, `WorkingSetSize` and `Terminate`, which `tasklist` and `taskkill` use. The system, the disks, the sound device and the BIOS have the names of Windows or of the hardware.

Before: System Information showed "The Wine Project" and similar names.

## `winsta-session-name`

Scope: every program (no opt-in)

winsta: `WinStationNameFromLogonIdW` exists. `tasklist` uses it.

## `cabinet-no-limit`

Scope: every program (no opt-in)

cabinet: 0 for the largest size of a cabinet or folder means no limit, as in Windows.

Before: `makecab` failed.

## `schedsvc-empty-list`

Scope: every program (no opt-in)

schedsvc: `SchRpcEnumTasks` gives an empty list if there are no tasks.

Before: it failed, and so did `schtasks`.

## `credui-prompting-needed`

Scope: every program (no opt-in)

credui: `SspiIsPromptingNeeded` exists. `schtasks` of Windows 7 uses it.

## `user32-oem-in-place`

Scope: every program (no opt-in)

user32: `CharToOemBuffW` works if the source is also the destination.

Before: it failed, and some console programs printed nothing.

## `server-names-of-redirected-files`

Scope: every program (no opt-in)

server: a file that a Linux shell opened for a program (`wine prog.exe > file`) has the name `\??\unix\PATH`.

Before: it had no name, and Microsoft's console programs wrote nothing to it.

Limit: the bytes of the path are not decoded as UTF-8.

## `user32-extract-icon-none`

Scope: every program (no opt-in)

user32: `PrivateExtractIconExW` clears the caller's icon handles first, so a file without icons gives no handles.

Before: the handles were uninitialised memory. XP's Add or Remove Programs drew a huge empty row for such a program.

Evidence: `tests/expand-paths.c`, and the program list in the XP session.

## `user32-microsoft-winhlp32`

Scope: all programs, when `C:\windows\winhlp32.exe` is Microsoft's.

user32: `WinHelp` starts Microsoft's `winhlp32.exe` with its documented options (`-P`, `-N`, `-K`, `-W`) and moves the popup to the control.

Before: it sent a message that only Wine's winhlp32 understands, so Microsoft's showed nothing.

Windows: sends a message of its own, which is not documented.

Limit: `HELP_COMMAND`, `HELP_MULTIKEY` and `HELP_SETWINPOS` do nothing, because the command line has no option for them.

Evidence: `tests/context-help.c`.

## `shlwapi-inverse-cmap`

Scope: every program (no opt-in)

shlwapi: `SHGetInverseCMAP` gives the table of 32768 palette indexes, or its address if the size is that of a pointer.

Before: it was a stub that gave an invalid address.

Evidence: `tests/ie-calls.c`.

## `uxtheme-glyph-only-parts`

Scope: every program (no opt-in)

uxtheme: a part with an image glyph and no sizing type draws only the glyph, at its own size.

Before: the glyph was also stretched over the rectangle as a background, so the arrows in the toolbar of Internet Explorer 8 were distorted.

Evidence: the arrow beside the Help button has the same pixels as in Windows 7 SP1.
