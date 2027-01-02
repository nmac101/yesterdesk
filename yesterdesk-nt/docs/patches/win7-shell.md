# win7-shell: Windows 7 shell

These patches cover the following:

- Functions that the Windows 7 explorer, shell32 and others use and that Wine did not have, and fixes for behavior that differed from Windows (most of them work without opt-in).
- Windows 7 shell sessions.
- The look, matched pixel by pixel against a real Windows 7 SP1 machine (a reference VM (virtual machine)).
- Drawing the "Windows Classic" theme the same way as a real machine.

## `dlls-win7-shell-imports`

Scope: every program (no opt-in)

dlls: adds the functions that the Windows 7 explorer, shell32 and others import.

- ntdll: WinSqm*, ShipAssert, RtlSetEnvironmentVar.
- user32: CalculatePopupWindowPosition and others.
- kernel32: CheckElevation and others. GetDurationFormat and GetDurationFormatEx follow the documented format pictures (`tests/duration-format.c`).
- kernelbase: LoadStringByReference.
- winsta: WinStationIsSessionRemoteable.
- 64-bit oleaut32: the NDR64 names (NDR = Network Data Representation).
- rpcrt4: NdrStubCall3.
- gdi32: CreateBitmapFromDxSurface.

Behavior:

- The patch only adds functions. The behavior of functions that Wine already had does not change (NdrStubCall2 shares its body with NdrStubCall3).
- NdrStubCall3 calls with the DCE (Distributed Computing Environment) syntax. NDR64 is not supported. With a stub, the shell crashed when the user double-clicked the Recycle Bin on the desktop.
- PaintMonitor draws the wallpaper fitted to that monitor. Before, with two monitors, the second monitor was black.
- CreateBitmapFromDxSurface returns failure, because there are no shared DirectX surfaces. With a stub, explorerframe called it when the user clicked in a folder window and then pressed the Start button, and the shell crashed.
- WerpNotifyUseStringResource takes 1 argument also in 32-bit (measured on Windows 7 SP1). Before, a 32-bit program that showed a balloon crashed.

## `dlls-win7-start-menu`

Scope: every program (no opt-in)

user32, samlib: makes the Windows 7 Start menu open.

- Adds RegisterMessagePumpHook and UnregisterMessagePumpHook to user32. user32 passes its table of functions to the hook and uses the functions that the hook returns.
- As in ReactOS, registrations are counted per thread. Only GetMessage, PeekMessage, WaitMessage, GetQueueStatus and MsgWaitForMultipleObjectsEx of the registering thread go through the hook. DirectUser does its deferred layout and drawing inside the hook.
- Without these functions, creating the search box part failed and the whole Start menu was destroyed. Without routing through the hook, the icons in a folder window did not appear until input arrived.
- samlib: SamConnect returns failure (there is no SAM (Security Account Manager)). SamCloseHandle and SamFreeMemory return success.

## `apphelp-allow-perm-layer`

Scope: every program (no opt-in)

apphelp: adds AllowPermLayer (whether a compatibility mode layer may be used; FALSE for network paths and remote drives; the same as ReactOS).

Before: launching a program from the Windows 7 Start menu calls this function, and with a stub the shell crashed.

## `dlls-win7-folder-window-modules`

Scope: every program (no opt-in)

ieframe, dsrole, samcli, ntshrui: adds what Windows 7 folder windows need.

- Ordinals 158 and 159 in ieframe (SHRestricted2A/W; Windows 7 shdocvw forwards to them).
- New builtin dsrole.dll, samcli.dll (forwards to netapi32) and ntshrui.dll (it answers that there are no shared folders). Windows 7 shell32 and linkinfo delay-load them.
- The "Internet" folder (CLSID_Internet) in ieframe. Windows 7 shell32 parses and opens URLs with this folder. This applies to Windows 7 sessions only.

## `advapi32-saferiisexecutablefiletype`

Scope: every program (no opt-in)

advapi32: adds SaferiIsExecutableFileType, which Windows 7 ShellExecute calls.

Before: without the function, the process exited when it opened a file.

As documented, `bFromShellExecute` leaves .exe files out (`tests/saferi-file-type.c`).

## `xmllite-utf16-input`

Scope: every program (no opt-in)

xmllite: reads UTF-16 input larger than 16 KB.

Before:

- Only for UTF-16, xmllite did not empty the raw buffer that it had converted, and the third read copied the same 8 KB again.
- The UIFILE of a folder window, which Windows 7 DirectUI passes in UTF-16, was corrupted partway, and the Win+E window closed before it appeared.

Evidence: Wine's xmllite reader tests (2145 tests) pass.

## `xmllite-random-access`

Scope: every program (no opt-in)

xmllite: accepts XmlReaderProperty_RandomAccess.

Before: Windows 7 shell32 could not read libraries (*.library-ms), their icons became generic, and the folders were empty.

## `combase-surrogate-bitness`

Scope: every program (no opt-in)

combase: starts the DLL surrogate process (dllhost) with the bitness of the side where the class is registered.

Before: a 64-bit program always started the 32-bit dllhost in SysWOW64, even for a class registered on the 64-bit side. The Windows 7 thumbnail cache server could not be loaded.

## `ntdll-mui-files`

Scope: every program (no opt-in; only modules that have MUI (Multilingual User Interface) files)

ntdll: looks up resources in MUI files.

Lookup:

- For a module that has RT_MUI (a language-neutral module), ntdll searches `FOLDER\UI-LANGUAGE\FILE.mui` first, or en-US if that file does not exist. If the resource is not there, ntdll searches the module. This is the same as Windows. Windows 7 input.dll also holds its English dialogs itself.
- Manifests are excluded. They are not in MUI files, and they are looked up during process startup.
- The same applies to modules loaded as data files. A 64-bit DLL that a 32-bit process reads from sysnative also uses the MUI file beside it.

Reason: the Windows 7 shell DLLs can then be used as they are on the installation media, without writing resources into them.

Details:

- When a module is freed and another DLL is loaded at the same address, ntdll searches again. Before, "Devices and Printers" about 1 time in 3 showed the name "Device Center" and a simplified view. This was fixed during the check of the import.
- ntdll identifies a module by its PE (Portable Executable) header and does not ask wineserver for the file name at every lookup (25 → 0.2 µs; there were 205 lookups when Windows 7 Notepad started).
- When the module is unloaded, ntdll also closes the MUI file, as Windows does (`tests/mui-file-of-module.c`).

## `server-hkcu-software-shared`

Scope: every program (no opt-in)

server, kernelbase: shares HKCU\Software between 32-bit and 64-bit, as Windows does (only what is under Classes is separate).

- Before: when 64-bit software (the Windows 7 explorer) created HKCU\Software\Wow6432Node, 32-bit programs no longer saw the user's settings (Wine's X11 settings, theme).
- kernelbase handles the creation of several levels of keys at once in the same way. Before, a 32-bit program sometimes could not reopen HKCU\Software\A\B that it had created.

## `comdlg32-view-font-redraw`

Scope: every program (no opt-in)

comdlg32: in the Open and Save dialogs (XP style), redraws the file list after it sets Wine's dialog font on the list.

Before: the list was first drawn with the row height of another font (the icon title font). In a prefix where the heights differ (Meiryo in Windows 7), clicking a row selected the file below it.

## `comdlg32-item-dialog-windows-browser`

Scope: every program (no opt-in)

comdlg32: in the Vista-style dialog (IFileDialog), opens the folder that receives the default action (double-click, Enter), and builds the results from absolute ID lists (SHCreateShellItemArrayFromIDLists).

- Before: inside Windows 7 shell32 ("Browse" in "Run" of the Windows 7 shell), the dialog could not enter folders, and a selected file was returned as a desktop item.
- The dialog also expands environment variables in a typed name (`%APPDATA%\...`).
- The dialog builds the ID list of an existing item by parsing its path. Before, folder selection ("New toolbar" of the taskbar) rejected a typed folder, because Windows 7 shell32 treats a simple ID list as a file's ID list.

## `comdlg32-view-activate`

Scope: every program (no opt-in)

comdlg32: in the file dialog (old style), calls UIActivate on the view it created and so shows it. A view of Windows shell32 is created hidden.

Before: the list was empty with Windows 7 shell32.

## `shell32-other-shell-registrations`

Scope: every program (no opt-in)

shell32: omits items that only another shell's registration names.

- A desktop namespace extension is listed only if it has a server DLL, and, if the server is shell32 (or there is no server), only if this shell32 can create the class. Before, Windows 7 Libraries and Control Panel were listed with English names and could not be opened.
- For Desktop, Computer, Documents and Recycle Bin, shell32 uses its own translated name if LocalizedString cannot be read.

## `comctl32-foreign-imagelists`

Scope: every program (no opt-in)

comctl32: draws image lists of another comctl32 through IImageList (an HIMAGELIST is the list's IUnknown).

Before: icons of Windows 7 shell32's system image list did not appear in Wine's controls.

## `kernelbase-number-format-zero`

Scope: every program (no opt-in)

kernelbase: GetNumberFormat formats zero without a leading zero (LeadingZero 0) and without decimals as "0", and formats a negative number that looks like zero without a sign, as Windows does.

Before: the details pane of an empty folder showed " 個の項目" (" items", with no number).

## `windowscodecs-fant-scaling`

Scope: every program (no opt-in)

windowscodecs: implements Fant scaling (averaging by the area of the covered range).

Before: the Windows 7 shell uses Fant when it shrinks icons to sizes other than the original (details pane and others), and it got nearest-neighbor scaling.

## `win32u-broadcast-notify-strings`

Scope: every program (no opt-in)

win32u: for WM_SETTINGCHANGE and WM_DEVMODECHANGE sent to HWND_BROADCAST with SendNotifyMessage, copies the string to each receiving thread and sends it, as Windows 7 does.

- A message to a single window, and a broadcast with SendMessageCallback or PostMessage, still give ERROR_MESSAGE_SYNC_ONLY.
- The Windows 7 Taskbar Properties writes the settings and then announces "TraySettings" this way, and the taskbar rereads them.
- Before: the message was refused, so small icons and button grouping did not change until the shell was restarted.

## `user32-dm-reposition`

Scope: every program (no opt-in)

user32: implements DM_REPOSITION in DefDlgProc.

- It keeps a top-level dialog within the work area of its monitor. The right edge goes up to the right side of the work area, and the bottom edge up to 4 px above the bottom of the work area. Then the left and top edges are kept inside the work area.
- Evidence: measured on a real Windows 7 machine. ReactOS does the same.

Before: the buttons of the Windows 7 Taskbar Properties were hidden under the taskbar.

## `dlls-win7-magnifier`

Scope: Magnify.exe and Magnification API windows

magnification, user32: supports the Windows 7 Magnifier (Magnify.exe).

- The "Magnifier" window of the Magnification API reads the source area from the screen DC (device context), and draws it stretched by the transform's magnification. It does this at each MagSetWindowSource and every 30 ms. It also draws the pointer and inverts colors.
- A magnifier docked along a screen edge shifts the source area out of its own window.
- Magnify.exe started outside a job turns Win+U into a launch through the Ease of Access Center and exits. The patch therefore puts it into its own job.
- ShowSystemCursor and ordinal 2001 of user32 only return success (Wine has no mechanism to hide the pointer globally and no input transform).

Limitation: full screen and lens need desktop composition and cannot be used (PR #44).

## `server-external-stored-dacl`

Scope: external-shell sessions (`YESTERDESK_NT_SHELL=win7`, `win2k` and XP sessions)

server: stores the DACL (discretionary access control list) set on a file or folder in the extended attribute `user.wine.dacl`, and returns it when the security is read. The owner and group still come from the Unix owner.

- Windows 7 shell32 compares the DACL of the Recycle Bin folder with the DACL that it set, and reports that the Recycle Bin is corrupted if they differ.
- The DACL is also stored in XP sessions (the XP Recycle Bin compares in the same way). Windows 2000 shell32 compares like XP.
- DACLs of any size are read, and broken ones are ignored. The XP session support and large DACLs come from LunaticOS.

## `ntdll-external-win7-readonly-folders`

Scope: external-shell sessions (`YESTERDESK_NT_SHELL=win7`)

ntdll: stores the read-only attribute of a directory in the extended attribute `user.DOSATTRIB` without changing the Unix mode (the same format as Samba).

- Windows 7 makes Links, Favorites and Desktop read-only (the Attributes of the known folder; set in the first session at KF_FLAG_INIT).
- The shell reads desktop.ini only in a folder that is read-only or system.
- Before: Wine discarded this attribute, even the system attribute that the prefix had set was lost, and "Recent Places" in Favorites appeared as "RecentPlaces".

## `uxtheme-external-win7-taskbar`

Scope: partly external-shell sessions (`YESTERDESK_NT_SHELL=win7`)

uxtheme: lets the Windows 7 taskbar draw the notification area and clock itself.

- With `YESTERDESK_NT_SHELL=win7`, the patch does not apply `uxtheme-external-taskbar-background` (drawing only the notification area background in DrawThemeParentBackground) or `uxtheme-external-clock` (clock replacement). Reason: the Windows 7 notification area background is translucent, it became black, and the time appeared twice.
- Implements the following as documented: BP_PAINTPARAMS of BeginBufferedPaint (BPPF_ERASE, prcExclude, AlphaBlend with pBlendFunction), BufferedPaintClear, BufferedPaintSetAlpha.

- The excluded rectangle stays as it is on the target. BufferedPaintClear gives E_FAIL for a NULL buffer, BeginBufferedPaint fails without a place for the DC, and monochrome buffers have a black and a white (`tests/buffered-animation.c`).

## `dlls-external-win7-start-button`

Scope: external-shell sessions (`YESTERDESK_NT_SHELL=win7`)

win32u, winex11, comctl32: draws the Windows 7 Start button (a layered window owned by the taskbar) and the user picture of the Start menu.

Compositing:

- Translucent pixels are composited with the pixels that the owner window shows (a copy of its surface).
- Outside the owner, or where nothing is drawn yet, pixels with alpha below 128 are cut out, and the other pixels are un-premultiplied.
- The original image is remembered and composited again when the owner draws anew.
- Before: without a compositing manager, the edges became jagged and black.

Resizing:

- When the window grows on hover, the new image is drawn first, then the size is changed, and then the image is sent out.
- The window is not managed by the WM (window manager). After a resize, the driver synchronizes with X before it sends the image. Before, the newly extended area was black for a moment.

The Start button class of `comctl32-external-start-button` does not draw into a layered window.

## `winex11-win7-start-button-grows-with-image`

Scope: external-shell sessions (`YESTERDESK_NT_SHELL=win7`)

winex11: the Windows 7 Start button changes its size together with its image.

- explorer makes the button's window taller (54x40 to 54x54) one frame before it draws the image with the glow.
- The new size waits for the next image. Then the place, size, shape and image change at once. This uses the code of `win32u-winex11-external-live-border-drag`.

Before: when the pointer came onto the button, the button jumped up 7 pixels for one frame and showed black under it.

Evidence: measured with Windows 7 explorer. The button was filmed at each change: 8 of 8 hovers showed black for 17 ms before, and none of 450 pictures did after.

## `shell32-external-win7-notify-icon`

Scope: external-shell sessions (`YESTERDESK_NT_SHELL=win7`)

shell32: sends notification area icons in the format of the Windows 7 taskbar.

- The format is 1484 bytes: the XP form of `shell32-external-notify-icon`, the 32-bit balloon icon, and the module path of the calling process.
- Evidence: measured with Windows 7 shell32 and a decoy taskbar window.

Before: the XP form was rejected.

## `dlls-external-win7-keys-folder-windows`

Scope: partly external-shell sessions (`YESTERDESK_NT_SHELL=win7`)

dwmapi, combase, ole32: fixes for the Windows key and folder windows.

- On x64, DwmpActivateLivePreview (ordinal 113) returns S_OK. There is no composition, so there is no preview. With a stub, the shell crashed on the Windows key.
- DwmpRegisterThumbnail (124) returns E_NOTIMPL. Before, clicking a taskbar button crashed.
- With `YESTERDESK_NT_SHELL=win7`, the free-threaded marshaler passes along as is, within the same process, also an interface that cannot be obtained with QueryInterface, and returns it as is when it is extracted. Before, this gave a "file system error".
- Adds _User*64 (the NDR64 names) for HWND and others to x64 ole32 as ordinary functions.
- In the Windows 7 shell process (w7-explorer.exe), DwmIsCompositionEnabled returns FALSE, as in Windows 7 Basic. The window list shown when the user points at a taskbar button then has the BasicMenuMode look. With TRUE, it was black with the Aero glass image.

## `ntdll-external-win7-comctl32`

Scope: external-shell sessions (`YESTERDESK_NT_SHELL=win7`)

ntdll: in a Windows 7 shell session, gives Windows 7's comctl32 to Windows 7 DLLs.

- The shell (`w7-explorer.exe`) gets `C:\w7\comctl32.dll` beside it.
- In other programs, a DLL that is not Wine's gets `C:\w7\comctl32.dll` (32-bit: `C:\w7\wow64\comctl32.dll`) when it asks for it in the context of its own manifest.
- The program itself stays on Wine's Common Controls 6.

## `user32-external-dt-prefixonly`

Scope: external-shell sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

user32: implements DT_PREFIXONLY of DrawText (draws only the underline).

Before: the Windows 7 comctl32 list view calls DrawText with this flag for the underline after drawing an item name. "Control Panel" and other items in the Start menu were drawn twice and looked bold.

## `dlls-external-win7-open-folders`

Scope: partly (REG_EXPAND_SZ expansion always applies, the same as Windows)

combase, explorer, shell32: opens in the Windows 7 explorer the folders that Wine-side programs open, for example with `explorer C:\path` or `start C:\path`.

- The patch covers REG_EXPAND_SZ expansion of LocalServer32, waiting for the /factory server, and passing the file to a DelegateExecute verb.

Before: Libraries opened instead.

## `winex11-external-win7-shadow-rounding`

Scope: `YESTERDESK_NT_SHELL=win7`

winex11: in the Windows 7 shell, rounds the drop shadow color to the nearest value instead of truncating it (the same as a real machine's shadow, pixel by pixel).

## `comctl32-external-win7-control-details`

Scope: `YESTERDESK_NT_SHELL=win7` (tab focus: the whole external shell)

comctl32, user32: implements details of Windows 7 comctl32 6. All were measured on a real Windows 7 SP1 machine.

- Edit control frame (EP_EDITBORDER_*, hover and focus).
- Drop-down list (CBS_DROPDOWNLIST): only the button shape (CP_READONLY) and the arrow.
- Status bar height from the default font (24 px).
- Tabs: text position, width of the last tab, a click does not take the focus.
- Progress bar: the fill on top of the translucent bar.
- Trackbar: thumb of 19 px and its width, channel, tick marks.
- Text positions of group box, check box, radio button, list box and status bar.
- Phase of the DrawFocusRect checkerboard pattern.

## `comctl32-external-win7-listview`

Scope: `YESTERDESK_NT_SHELL=win7`

comctl32: implements the Windows 7 details-view list view and header. All were measured on a real Windows 7 SP1 machine.

- Row height (font + 4).
- Icon and text positions.
- Minimum header height (the theme's item height).
- The area right of the last item (HP_HEADERITEMRIGHT).
- The selected row and the row under the mouse in the Explorer theme (LVP_LISTITEM), and the column lines (LVP_COLUMNDETAIL).

## `user32-external-win7-system-icons`

Scope: `YESTERDESK_NT_SHELL=win7`

user32: reads the Windows 7 system icons (IDI_APPLICATION to IDI_SHIELD) from the Windows 7 user32.dll that the prefix places as data (`C:\w7\res\user32-w7.dll`). Icons are shrunk with the same pixel decimation as Windows 7.

## `user32-external-win7-message-boxes`

Scope: `YESTERDESK_NT_SHELL=win7`

user32, comctl32: implements the following, measured on a real Windows 7 SP1 machine:

- The Windows 7 message box (white background and button band at the bottom; placement of the icon, text and right-aligned buttons).
- The pulsing of the default button and the glow of the progress bar (both with a 2-second period).

## `win32u-external-win7-linked-fonts`

Scope: `YESTERDESK_NT_SHELL=win7`

win32u: matches the size and glyph shapes of Windows 7 linked fonts (for example Japanese text within Tahoma).

- The size is decided from the em of the base font. em 11 and 13 give 12 and 15 (measured on a real machine).
- A size that has embedded bitmaps is drawn with those bitmaps.

## `riched20-external-win7-gdi-layout`

Scope: partly external-shell sessions (`YESTERDESK_NT_SHELL=win7`)

riched20: fixes the text of the Windows 7 search boxes (Start menu, folder windows; a windowless RichEdit).

- Uses the default format that the host reports later (Meiryo 9pt). This part applies to the whole external shell.
- Measures and draws paragraphs without complex script characters (such as Arabic) with GDI.
- Creates the font with DEFAULT_CHARSET. Latin letters use that font, and Japanese uses font linking. The glyph shapes and positions are the same as on a real machine.

Before: Japanese appeared as squares or overlapping characters.

## `comdlg32-external-win7-item-dialog`

Scope: external-shell sessions (`YESTERDESK_NT_SHELL=win7`)

comdlg32: gives the item dialog (IFileDialog) of a Windows 7 shell session the Windows 7 form.

- A new control (navbar7.c) draws the top row (Back and Forward, breadcrumb address, Refresh, Search) with theme parts and with the images and strings of explorerframe.dll.
- 640x478, the message font, no details or preview pane, a size grip.
- Folder selection shows "フォルダー:" ("Folder:") and "フォルダーの選択" ("Select Folder").
- Search filters by name within the folder (Windows 7 searches the index).

## `user32-win7-single-line-line-feed`

Scope: `YESTERDESK_NT_SHELL=win7`

user32: in Windows 7, DrawText with DT_SINGLELINE does not draw line break characters (CR, LF) and does not count them in the width (measured on a real Windows 7 SP1 machine; `tests/text-line-feed.c`).

Before: the WordPad and Paint ribbons draw the second line of a label with only "\n", and squares appeared under "貼り付け" ("Paste") and "画像" ("Image") and after group names.

## `win32u-comctl32-win7-classic-start-button`

Scope: Windows 7 shell (only a tray window without alpha is made opaque)

win32u, comctl32: implements the Windows 7 Classic Start button.

- explorer sends WM_PRINTCLIENT to a layered Button, receives the picture in a 32 bpp DIB (device-independent bitmap), and shows it with UpdateLayeredWindowIndirect without alpha.
- The layered Start button draws on WM_PRINTCLIENT. It still does not draw on WM_PAINT, as in `dlls-external-win7-start-button`.
- When the tray window is updated without alpha, it is made opaque before it is combined with the taskbar. Before, GDI's alpha 0 made it transparent or black.
- The text of the Classic button is raised by 1 px. The focus rectangle is drawn from the left edge of the text, 3 px inside.
- Evidence: compared with a real machine pixel by pixel.

## `win32u-win7-marlett-mono`

Scope: Windows 7 shell

win32u: in the Windows 7 shell, does not smooth Marlett, neither with ClearType nor at any quality setting.

- Evidence: on a real machine, the same file under a different name gets ClearType. The decision is by name, not by gasp (marlct.exe, ctfont.exe).

Before: the arrows of the Classic Start menu had ClearType colors.

## `win32u-win7-start-menu-taskbar-click`

Scope: Windows 7 shell

win32u: when the Windows 7 Start menu is open and the user presses the taskbar button of the window that was in the foreground, that window returns to the foreground.

- The menu hides itself while the taskbar is being activated, and meanwhile does not activate the next window (confirmed by hooking the taskbar thread on a real machine).

Before: the window became active when the menu hid, and the button then minimized it.

## `comctl32-win7-classic-buttons`

Scope: unthemed buttons of the Windows 7 shell

comctl32: implements Windows 7 unthemed push buttons and split buttons.

- BCM_GETIDEALSIZE adds 5 px horizontally and 7 px vertically to the text and 1 px margin. A split button adds the split part even when cx is given (BS_DEFSPLITBUTTON adds 2 px more; measured with ideal.exe on a real machine).
- The split part is 1 px wider than the symbol. The height of the Marlett arrow is that width. The text is centered in the whole frame of the push part.

Before: the shutdown button of the Start menu was 5 px narrower, and the arrow and text were off by 1 px.

## `user32-external-win7-control-class-version`

Scope: Windows 7 shell

user32: gives the classes of the Windows 7 comctl32 (`ntdll-external-win7-comctl32`) a version name (`6.0.7601.2982!`) different from that of Wine's classes.

Before: both had the same name, only the class registered first remained, and the "Open" list of programs that use a list view was empty (`tests/list-view-classes.c`).

## `rundll32-shell32-open-with`

Scope: Windows 7 and ReactOS shells

rundll32: shows "このファイルを開けません" ("Windows can't open this file") and "ファイルを開くプログラムの選択" ("Open with") (`OpenAs_RunDLL`), which appear when a file without an association is opened, with the shell's own shell32. The mechanism is the same as in `rundll32-shell32-entry-points`.

Before: an empty function of Wine's shell32 was called, and nothing appeared.

## `ntdll-win7-windowsshell-manifest-context`

Scope: Windows 7 shell

ntdll: gives Windows 7's comctl32 also in the context that Windows 7 comctl32 uses when it creates its own controls (`C:\windows\WindowsShell.Manifest`).

Before: outside Explorer, the header of the Windows 7 list view became Wine's, and "ファイルを開くプログラムの選択" ("Open with") crashed.

## `win32u-external-win7-icon-size-dpi`

Scope: Windows 7 shell

win32u: in the Windows 7 shell, scales the large icon metric (SM_CXICON) with the DPI (`win32u-external-xp-dpi` fixed it at 32, the same as XP). At 125%, the taskbar becomes 48 pixels and the clock also shows the date (the same height as the reference Windows 7).

## `win32u-external-win7-menu-bitmap-alpha`

Scope: Windows 7 shell

win32u: when a menu item bitmap has alpha (a 32-bit DIB section), blends it using the alpha and does not invert it when the item is selected.

Before: the "Screen resolution" and "Personalize" icons of the desktop menu appeared on a black background, and their colors were inverted when the mouse was over them.

## `ntdll-comdlg32-win7-file-dialog-wine-controls`

Scope: external-shell sessions (`YESTERDESK_NT_SHELL=win7`)

ntdll, comdlg32: creates Wine's "Open" and "Save As" dialogs (`GetOpenFileName`) in comdlg32's own activation context, and in the own context of a Wine DLL gives Wine's comctl32, even inside a Windows 7 program.

Before: Paint calls this dialog from inside UIRibbon.dll, so the Windows 7 ComboBoxEx32 held a Wine ComboBox, and the width of the file name input box became 0 (typed characters were invisible; the places list was also empty).

## `dwmapi-win7-programs-no-composition`

Scope: external-shell sessions (`YESTERDESK_NT_SHELL=win7`)

dwmapi: in the Windows 7 shell, DwmIsCompositionEnabled returns FALSE to all programs that do not declare support for Windows 8.1 or later, as in Windows 7 Basic. Before this patch, only w7-explorer.exe got FALSE.

Before: the Paint and WordPad ribbons were moved down by the height of a glass title bar and left an empty band.

For the same programs, DwmExtendFrameIntoClientArea, DwmEnableBlurBehindWindow, DwmSetWindowAttribute and DwmRegisterThumbnail return DWM_E_COMPOSITIONDISABLED. After S_OK, a program paints its frame black for the glass (`tests/dwm-basic.c`).

## `uxtheme-win7-ribbon-title-bar`

Scope: external-shell sessions (`YESTERDESK_NT_SHELL=win7`, 64-bit programs)

uxtheme: shows the Quick Access Toolbar of Paint and WordPad in the title bar. uxtheme leaves the layout and drawing during frame painting, the hit testing and the mouse to the object that UIRibbon.dll places in a window property (the calls were recorded with Windows 7 SP1 Paint).

## `uxtheme-win7-ribbon-classic-title-bar`

Scope: external-shell sessions (`YESTERDESK_NT_SHELL=win7`, 64-bit programs)

uxtheme: shows the Quick Access Toolbar of Paint and WordPad in the title bar also in "Windows Classic". The patch implements ordinal 85, which the ribbon calls only in Classic (the calls and rectangles were recorded with Windows 7 SP1 Paint).

## `user32-win7-ordinal-2002`

Scope: every program (no opt-in)

user32: adds ordinal 2002, which Windows 7 wisptis.exe calls once, and returns FALSE (the same as Windows 7 without a tablet).

Before: without it, wisptis.exe crashed and Snipping Tool did not start.

## `wineboot-win7-session-info`

Scope: external-shell sessions (`YESTERDESK_NT_SHELL=win7`)

wineboot: at every logon, creates empty the key that the Windows 7 explorer.exe uses to mark that it "has run the Run keys and Startup" (`Explorer\SessionInfo\SESSION`).

Before: without the key, explorer.exe launched nothing except RunOnce.

## `comctl32-win7-shell-controls-in-programs`

Scope: external-shell sessions (`YESTERDESK_NT_SHELL=win7`)

comctl32: gives Wine's Static and button controls to the dialogs of Windows 7 DLLs, also inside programs that use Common Controls 6.

Before:

- yesterdesk-nt-controls.dll refused to register, because it became the same module as the already loaded Wine comctl32.
- In "About", Notepad showed nothing, and Calculator crashed.

## `kernelbase-win7-about-version`

Scope: external-shell sessions (`YESTERDESK_NT_SHELL=win7`)

kernelbase: GetVersionExW called from shell32.dll returns 6.1.7601.

Before: "About" showed 6.2 (build 9200).

## `user32-win7-window-activation-context`

Scope: Windows 7 shell; only contexts created from a manifest inside an .exe

user32: runs window procedures in the activation context (the Common Controls 6 specification) that was active when the window was created.

Before: Windows 7 mmc.exe activates the context only while it creates its main window, so the inner trees and lists became Wine version 5, and it stopped with "新しいドキュメントを作成できません" ("Cannot create a new document").

## `comctl32-win7-fades`

Scope: external-shell sessions (`YESTERDESK_NT_SHELL=win7`), comctl32 version 6

comctl32: buttons, check boxes, radio buttons, command links and drop-down lists fade between their states, for the durations that the style gives.

- The pulse of the default button is made of two such fades. Its own timer is gone.
- Fades, the pulse and the glow of progress bars follow the animation settings (SPI_GETCLIENTAREAANIMATION, SPI_GETUIEFFECTS).
- The glow's timer stops while the progress bar is not visible. No timer runs while nothing fades.
- Edit borders, scroll bars, toolbars, tabs and headers do not fade.

Before: the states changed at once, and the pulse and the glow ran even when animations were off.

Evidence: `tests/button-fade.c`.

## `user32-win7-message-box-width`

Scope: `YESTERDESK_NT_SHELL=win7`

user32: a Windows 7 message box is at most 276 dialog units wide, on any screen.

Before: 3/8 of the screen. Text wrapped too early on a screen narrower than 1280 pixels.

Evidence: measured on Windows 7 SP1 on screens 800 to 1920 pixels wide, and with four font sizes.

## `win32u-win7-user-picture-moves`

Scope: `YESTERDESK_NT_SHELL=win7`

win32u: a semi-transparent window is mixed with the background at the place where it is now.

Before: it used the place where it was when it got its image. The Windows 7 Start menu moves its user picture afterwards, so the frame had a rough edge.

Evidence: compared with Windows 7 SP1.

## `msctf-logon-screen`

Scope: every program (no opt-in)

msctf: adds `TF_CreateCategoryMgr`, `TF_InitSystem`, `TF_UninitSystem` and `TF_CreateCicLoadMutex`, which `authui.dll` of Windows 7 (the logon screen) imports.

Not done: the last three do nothing, because there is no language bar.

## `advapi32-logon-screen`

Scope: all programs; the DNS domain, sessions (`YESTERDESK_NT_EXTERNAL_SHELL`)

advapi32: adds what the logon screen of Windows 7 calls.

- `LsaLookupNames` works (it was a stub).
- `CredProtectW`, `CredUnprotectW` and `CredIsProtectedW` exist. They encrypt nothing and report `CredUnprotected`.
- `ControlServiceExW`, `QuerySecurityAccessMask` and `SetSecurityAccessMask` are exported.
- In a session, `LsaQueryInformationPolicy(PolicyDnsDomainInformation)` gives only the name of the computer. With a SID, the password provider shows the form of a domain and no users.

## `ntdll-win7-medium-integrity`

Scope: programs in the Windows 7 session.

ntdll: a token of the type `TokenElevationTypeLimited` has medium integrity.

Before: it had high integrity, which Windows never combines with that type. Internet Explorer 8 ended at its start.

Evidence: `iexplore.exe` starts.

## `ntdll-mui-files-without-lock`

Scope: as `ntdll-mui-files`.

ntdll: the `.mui` file is opened without holding the lock of the list.

Before: a deadlock. Internet Explorer 8 hooks `NtOpenFile`, and its hook waited for the loader, which waited for the lock in another thread.

Evidence: `iexplore.exe` no longer hangs.
