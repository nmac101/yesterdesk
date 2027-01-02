# The Wine prefix of Windows 7

## prefix (`w4w win7`)

`.local/prefix-win7` is a WoW64 Wine prefix (prefix = Wine prefix). The project builds it with the same approach as the XP prefix.

- The project puts the Windows 7 shell DLLs in `C:\w7\native` (64-bit) and `C:\w7\wow64` (32-bit), and copies them into `system32` and `syswow64`. The section "Which programs use the Windows 7 DLLs" below says which program uses which DLL.
- The project puts the Windows 7 Common Controls 6 at `C:\w7\comctl32.dll` (32-bit: `C:\w7\wow64\comctl32.dll`).
  - In a Windows 7 shell session, the shell (`w7-explorer.exe`) uses the Windows 7 Common Controls 6.
  - In that session, the Windows 7 DLLs inside other programs also use it. These are the DLLs located where Windows 7 puts them, such as the Windows folder (`ntdll-win7-system-properties-comctl32`).
  - The program itself and its own DLLs keep using Wine's Common Controls 6 (Wine patch `ntdll-external-win7-comctl32`). The reason is that Wine applications break if the programs use the Windows 7 comctl32.
  - `dllhost.exe`, which makes thumbnails, keeps using Wine's Common Controls 6.
- The project sets `Shell` in `HKLM\...\Winlogon` to `w7-explorer.exe`.
- The user folders (Documents, Pictures, Music, Videos and so on), the Public folders and the libraries appear with the same Japanese names as in Windows 7. The project does this with desktop.ini, and with the system attribute in place of the read-only attribute that Windows 7 uses. The project does not write these into folders that are links to Linux folders.
- Font linking (FontLink) and font substitution (FontSubstitutes) are the same as in Japanese Windows 7. The values were read on the real reference machine:
  - MS Shell Dlg is MS UI Gothic.
  - MS Shell Dlg 2 is Tahoma.
  - Segoe UI links to Tahoma and Meiryo.
- The text of old-style dialogs is also in the same font as in Windows 7. With files extracted earlier (which have no MS UI Gothic and no Tahoma), the project substitutes Meiryo UI as before.
- Appearance:
  - ClearType (the Windows 7 default; the shades are the same as in Windows 7: Wine `win32u-external-cleartype` and `win32u-cleartype-hinting`).
  - The Aero theme (`prefix/theme-settings.c`).
  - The project saves the theme font (Meiryo 9pt) as the user's font (`prefix/theme-fonts.c`). This is the same as applying a theme on Windows. The Japanese font name is in the theme's MUI (Multilingual User Interface resource) file, so the program runs in the prefix's language.
  - The project converts the wallpaper to `TranscodedWallpaper.bmp` and uses that file, as Windows 7 does.
- "Documents" is the Linux home directory (`H:`), the same as in the XP shell.

### "Devices and Printers"

- The project puts the Function Discovery files and the other files of that row in the file table (files.md) into `system32`, and imports `registry-devices.reg`.
- The project creates the device metadata store (`C:\ProgramData\Microsoft\Windows\DeviceMetadataStore`). Without the store, the provider exits. `stage` checks the store every time. `stage` imports the registration only when that `.reg` file has changed.
- The computer itself, Wine devices (mouse, keyboard and so on) and CUPS printers appear.
- The printer right-click menu (view print jobs, set as default printer, printing preferences, printer properties) and test page printing also work.
- The Wine side is the patch `dlls-win7-devices-and-printers` (the device tree structure and properties, private namespaces, NDR (Network Data Representation) expressions, the contents of printer change notifications and so on).
- A Wine update also overwrites the class registrations (`InProcServer32`) of Windows 7 DLLs with those of Wine's shell32. The project therefore restores the Windows 7 registrations after an update, together with the interface proxies. What went wrong without this: the shell item marshaler became "Apartment", items could not be passed between threads, and the Printers folder reverted to Wine's.

### Notification area volume

- The project puts `stobject` and the other files of that row in the file table into `system32`, and imports `registry-tray.reg`. As with "Devices and Printers", `stage` imports the registration only when that `.reg` file has changed.
- The volume icon checks that the Windows Audio service (Wine `audiosrv-windows-audio-service`) is running and checks the device icons (`mmdevapi-win7-endpoint-icons`), and then appears.
- Clicking the icon opens the flyout (`SndVol.exe -f`). The flyout appears the same as in Windows 7, thanks to these Wine patches:
  - `mmdevapi-winepulse-peak-meter` (peak meter).
  - `user32-win7-calculate-popup-position` (position above the taskbar).
  - `win32u-win7-dialog-keyboard-cues` and `comctl32-win7-trackbar-focus-cues` (no focus frame when the user opens the flyout with the mouse).
- The prefix reports itself as Windows 10. `SndVol.exe` then builds a window frame that assumes desktop composition (Wine answers that composition is enabled). The project therefore sets Windows 7 for `SndVol.exe` only, through AppDefaults.

### Date and time

- The project puts `timedate.cpl` from the file table into `system32`, and imports `registry-settings.reg` (the same way as for `tray`).
- The Windows 7 timedate.cpl asks shlwapi ordinal 630 whether to show the "Internet Time" tab. Wine's `shlwapi-win7-registry-ordinals` provides ordinal 630.
- timedate.cpl also needs:
  - the calendar functions (`kernelbase-calendar-date-functions`),
  - wkscli and logoncli (`wkscli-logoncli-forwarders`),
  - an activation context for DLLs without a manifest (`ntdll-win7-module-activation-context`),
  - the font of property sheet pages (`comctl32-win7-propsheet-page-font`),
  - the order of the messages that `Control_RunDLL` sends to the applet (`shell32-win7-cpl-messages`).
- "Internet Time" is Linux NTP (Network Time Protocol), the same as in XP ([../architecture/linux-settings.md](../architecture/linux-settings.md)).

### Sound

- The project places `mmsys.cpl` from the file table in the same way as "Date and Time".
- The device list asks each device for an undocumented interface, so Wine's `mmdevapi-win7-sound-device-interface` returns that interface (only for 64-bit in a Windows 7 session).
- The device list arranges the devices in tile view, so Wine's `comctl32-listview-tile-view` adds tile view to the list view. The positions of the tiles, icons and text are the same as on a real machine.
- The device names are Wine's names (such as "Out: default").
- The status line ("既定のデバイス" (Default Device)), the check mark on the default device and the level meter do not appear yet.
- The "サウンド" (Sounds) and "通信" (Communications) tabs also open.

### Power Options

- The project places `powercfg.cpl` and `powercpl.dll` from the file table in the same way.
- `w4w win7 stage` registers only the power plan object of powercpl.dll (`{5BFF4E02-D379-4050-A382-C6504A980D46}`). The rest of the component is the Power Options page of the Control Panel window. The project does not register that rest, because it needs the Windows 7 Control Panel window.
- What opens is the advanced settings dialog. Wine's `shell32-win7-power-options` also makes `powercfg.cpl` without arguments open that dialog.
- The powrprof of Wine's `powrprof-power-plans` reads the plans and values from the registry and writes them to the registry. The writes on "OK" and "Apply" happen at `PSN_LASTCHANCEAPPLY` of `comctl32-propsheet-lastchanceapply`.
- "Restore plan defaults" also works.
- The session implements the selected plan's "Turn off the display", "Sleep" and "Hibernate" with X DPMS (Display Power Management Signaling) and logind sleep ([../architecture/linux-settings.md](../architecture/linux-settings.md)).
- Wine does not have dui70 and duser, so the project does not specify builtin for Wine programs (control.exe and rundll32.exe). When builtin was specified, powercpl.dll could not be loaded.
- "Require a password on wakeup" is grayed out in Windows 7 because it needs administrator rights. In this project the user can change it, because Wine runs elevated. The session locks on return from standby according to `lock_on_suspend`.

### System Properties

- The project places `SystemPropertiesComputerName.exe`, `sysdm.cpl` and `netid.dll` from the file table in the same way.
- The Windows 7 sysdm.cpl has no `CPlApplet`. As in Windows 7, System Properties opens from `SystemPropertiesComputerName.exe`. This also applies to `sysdm.cpl` typed into "Run" (`control-shell32-rundll32-external-applets-from-run`).
- The netid.dll of the "Computer Name" tab needs Wine's netjoin.dll (`netjoin-licensing-check`) and `NetpwNameValidate` (`netapi32-name-validate`).
- So that the sheet and the pages use the same Windows 7 Common Controls 6, Wine's `ntdll-win7-system-properties-comctl32` makes this program use the Windows 7 Common Controls.
- Wine's `dlls-computer-name-to-linux` makes the name chosen with "Change" the Linux host name, the same as in XP. polkit asks for the password on a screen in the session that has the Windows 7 look. Then the message asking for a restart and "Restart Later" appear, as in Windows 7.
- The project does not include the "System Protection" and "Remote" tabs.
- "Properties" of "Computer" in the Start menu (`control system`, Wine `control-win7-system-page`) opens the Control Panel "System" page (systemcpl.dll), as in Windows 7.
  - Wine's `slc-genuine-local` provides the slc.dll functions that the page imports. Windows activation shows "状態を確認できません" (the status cannot be determined).
  - The edition name and logo come from basebrd.dll (and its MUI) and shellbrd.dll, which `w4w win7 stage` puts in `C:\Windows\Branding`.
  - "Advanced system settings" on the left opens the "Advanced" tab of `SystemPropertiesAdvanced.exe`.
  - "Remote settings" and "System protection" open the "Computer Name" tab, because their own tabs do not exist.
  - The "Service Pack 1" line comes from `CSDVersion`, which `w4w win7 stage` writes to the registry ("Service Pack 1" and 0x100, the same as Windows 7 SP1).
  - The Windows version stays at Wine's default, Windows 10. When Wine's `Version` was set to win7, the "System protection" link disappeared from the page.
  - The Windows Experience Index shows "システムの評価を利用できません。" (system rating is not available), the same as on a Windows 7 that has not run the assessment. A background thread of the page passes the rating text and bitmap to the window thread through COM (Component Object Model). Wine's `combase-hbitmap-inproc-unmarshal` fixes the receiving side. Before the patch, the page stayed at "システムの評価を取得しています" (retrieving the system rating).
  - The project does not include WinSAT or its "Performance Information and Tools", so the link to them opens nothing.
  - "Device Manager" on the left opens in the Windows 7 management console (mmc.exe).

### Display

- The project places `Display.dll` and `shgina.dll` from the file table in the same way, and puts the registration in `registry-settings.reg` (the Control Panel items, and "Screen resolution" in the desktop right-click menu).
- Both DLLs are pages inside the Windows 7 Control Panel window ("Control Panel" in the Start menu).
- The pictures in the window are shrunk 32-bit bitmaps. Wine's `user32-win7-stretch-keeps-alpha` keeps the alpha channel when it shrinks them. Before the patch, the window was blank.
- Page navigation goes through `IOpenControlPanel` in a 32-bit dllhost. Therefore Wine's `combase-32-bit-surrogate-from-64-bit` gives 64-bit programs a 32-bit server, and `w4w win7 stage` deletes Wine's `InprocServer32` (on the 64-bit side) of ShellWindows. Explorer then holds ShellWindows, as in Windows 7.
- When the user makes a choice in "Screen resolution", `AlignRects` of Wine's `user32-align-rects` enables "Apply".
- On "Apply", `SetDisplayConfig` of `user32-set-display-config` turns the request into `ChangeDisplaySettingsEx` and changes the X resolution. `dlls-screen-resolution-to-linux` keeps the resolution at the next logon.
- As in Windows 7, "このディスプレイ設定をそのままにしますか?" (Do you want to keep these display settings?) appears, and the setting reverts after 15 seconds.
- The 100%, 125% and 150% choices of "Make text and other items larger or smaller" write `HKCU\Control Panel\Desktop\LogPixels` (Wine `ntdll-rtl-registry-user`) and take effect from the next logon ("Log off now" also works). The taskbar and icons also get larger, as in Windows 7 (48 pixels at 125%; Wine `win32u-external-win7-icon-size-dpi`).
- "Advanced settings" (adapter and monitor properties) and "Change screen saver" do not open yet.

### Personalization and "Window Color and Appearance"

- The project places the Windows 7 themecpl.dll (the Personalization page), themeui.dll and desk.cpl (native, in place of Wine's), and puts the registration in `registry-settings.reg`.
- Personalization needs the edition's license value (`Personalization-Enabled`; theme comparison also needs `Microsoft-Windows-DesktopWindowManager-Core-TransparencyAllowed`). `w4w win7 stage` puts the values in `HKLM\Software\Wine\LicenseInformation`.
- "Change color scheme" in Display and "Window Color" in Personalization open "Window Color and Appearance" with `desk.cpl,Advanced,@Advanced`. It looks the same as in Windows 7. It relies on the Wine patches `dwmapi-composition-capable`, `shlwapi-property-bag`, `uxtheme-enum-theme-properties`, `shell32-win7-control-rundll-fields` and `shell32-display-html-extensions`, which cover:
  - dwmapi ordinal 106,
  - shlwapi `SHPropertyBag_`,
  - uxtheme ordinal 69 `EnumThemeProperties`,
  - how shell32 `Control_RunDLL` reads its arguments, and the classes that themeui creates.
- On "Apply" or "OK", the sizes, fonts and colors take effect immediately, as in Windows 7. The frames of open windows (including windows of other programs) change while the client area keeps its size (Wine `shcore-create-thread-with-handle`, `dlls-win7-window-color-preview`, `win32u-refit-frames`).
- The preview is also drawn the same as in Windows 7 (`dlls-win7-window-color-preview`).
- `control desk.cpl` opens pages as in Windows 7 (Wine `shell32-win7-open-control-panel`):
  - No argument, `,,3` and `,,4` open "Screen resolution" of Display.
  - `,,2` opens Personalization.
  - `,,1` opens Screen Saver Settings.
- The Open Control Panel object that desk.cpl uses to open Personalization is also `shell32-win7-open-control-panel`.
- Changes made in "Window Color and Appearance" appear in Personalization as "未保存のテーマ" (Unsaved Theme).
- When the user applies a theme, the desktop wallpaper and colors change immediately without logging on again (Wine `win32u-win7-reload-sys-colors`, `user32-ordinal-2000`).
- Opening (double-clicking) a .theme or .themepack file opens the Personalization window and applies that theme, as in Windows 7 (Wine `shell32-win7-control-rundll-fields`, `control-win7-name`, `shell32-win7-cp-item-commands`). `C:\w7\w7-control.exe` runs desk.cpl and the theme application with the Windows 7 DLLs. The Personalization list and the bottom row also reflect the opened theme: `control-win7-theme-file-page`.
- "Adjust ClearType text" opens the Windows 7 cttune.exe and writes the chosen settings (ClearType or standard smoothing, subpixel order, contrast) to `HKCU\Control Panel\Desktop`.
  - The settings apply to programs started after that. When standard smoothing is chosen, Wine's `win32u-shell-standard-smoothing` also takes priority over the session's fontconfig.
  - The running shell picks the settings up from the next logon.
- "Advanced settings" creates the "Windows Display Settings" of themeui.dll. That needs the adapter and monitor property pages (deskadp.dll, deskmon.dll), and also the registration of the video driver service (`Service` in `Control\Video\{GUID}\Video`), which Wine does not have.
- "Display" shows the monitor's EDID (Extended Display Identification Data) name ("QEMU Monitor" on a VM (virtual machine)) and the recommended resolution. After the X server reset at logon, an output has no EDID until it is probed, so the session probes the outputs before Wine starts. Before this, the name was "Display1" right after logon.

### User Accounts

- The project places `usercpl.dll` and `shpafact.dll` from the file table, and puts the registration in `registry-settings.reg`.
- User Accounts manages Linux accounts, the same as in XP. `w4w win7 stage` places the 64-bit account provider (`linuxaccounts64.dll` from `bridge-wm/build.sh`, as `C:\w7\bin\linuxaccounts.dll`) and the helper program `account`, and registers the provider in `AccountProvider` under `HKLM\Software\yesterdesk-nt`.
- In Windows 7, everyone belongs to Users (Power Users is empty). A "Standard user" is a person who is not in sudo. An "Administrator" is a person in sudo (wheel on Arch or Fedora, which have no sudo group).
- These operations take effect on Linux:
  - the account list (Wine `netapi32-win7-user-accounts`),
  - whether a password exists (`advapi32-win7-logon-user`),
  - changing your own or another person's password, and the password hint, name and picture (SAM (Security Account Manager) of shacct.dll, `samlib-win7-account-provider`; the hint and picture are in `HKLM\Software\yesterdesk-nt\SAM\<RID>`),
  - changing the account type,
  - creating an account (a locked account that cannot log in; a password can be set later),
  - deleting an account (`userenv-win7-delete-profile`, `winsta-win7-console-session`, `winbio-no-units`; the home directory remains).
- When administrator rights are needed, a password screen with the Windows 7 look appears (polkit; setup.sh installs `account-setup`, the same as in XP).
- Links with a shield open through the elevation moniker (`ole32-win7-elevation-moniker`).
- **Known limitations**:
  - The project refuses password removal with the Windows policy message, because it does not create empty passwords on Linux.
  - The Guest account does not exist on Linux, so it cannot be turned on (pressing "On" changes nothing).
  - The project does not pass the picture on to the Linux AccountsService.
  - "Change my environment variables" on the left side opens. These do not open: "Create a password reset disk" (Wine has no keymgr.dll wizard), "Link online IDs", "Manage your file encryption certificates" (rekeywiz.exe; Linux has no EFS (Encrypting File System)) and "Configure advanced user profile properties".
- "Change User Account Control settings" opens the Windows 7 screen (`w4w win7 stage` sets the same default values as a new Windows 7) and writes the values, but nothing in the session reads them.

### "User Accounts and Family Safety" category

- As in Windows 7 Professional, "User Accounts", "Parental Controls", "Windows CardSpace" and "Credential Manager" are listed.
- Parental Controls appears only when the edition's license value (`parentalcontrols-EnableFeature`) exists, and the category name also changes with it. `w4w win7 stage` therefore sets the value once.
- The name, icon and category of CardSpace are not in the component's registration (on Windows, the .NET setup writes them). `w4w win7 stage` sets them in the same way. The icon exists only in the MUI of icardres.dll, and Wine's `user32-mui-icons` extracts the icon from the MUI file.
- **Known limitations**:
  - Linux has nothing equivalent to "Parental Controls". When the user tries to open it, it reads the user list and then returns to the category page (the cause is not yet understood).
  - CardSpace shows the same "Windows CardSpace サービスを開始できません" (The Windows CardSpace service cannot be started) message as Windows (the .NET 3.0 service does not exist).
  - Credential Manager has no Credential Vault service (vaultsvc). Therefore the vaultcli.dll of Wine's `vaultcli-no-service` answers "the vault was not found". After the Windows 7 message "資格情報コンテナーまたは項目が見つかりません" (the credential vault or item was not found), shown twice, the page shows only the explanation. The Windows 7 vaultcli.dll crashed the whole shell when the service was missing.

### "Region and Language" under "Clock, Language, and Region"

- The Windows 7 intl.cpl opens with the same 4 tabs as in Windows 7 Professional (Formats, Location, Keyboards and Languages, Administrative).
- The functions that intl.cpl asks of kernel32 (policy checks, change notifications, language attributes) are in Wine's `kernelbase-win7-intl-cpl`.
- Policies are read from the same values of `Software\Policies\Microsoft\Control Panel\International` as on Windows (if no value exists, everything is shown).
- The display language selector does not appear when the number of display languages that the edition allows (`Kernel-MUI-Number-Allowed`) is 1. On editions other than Ultimate/Enterprise, `w4w win7 stage` sets it to 1.
- Format changes are written to `HKCU\Control Panel\International`, and the taskbar clock follows them.
- **Known differences**: Locale names are in English ("Japanese (Japan)"). The system locale follows the Linux locale (the session does not read a change made on the "Administrative" tab).

### "Change keyboards" under "Keyboards and Languages"

- This is the Windows 7 "Text Services and Input Languages" (input.dll).
- The input languages are in `HKCU\Keyboard Layout\Preload`, as in XP. The initial value is the Linux system layout (`w4w win7 stage` sets it once with `session/keyboard.c seed`). When the user changes the input languages, the session's layout (setxkbmap) follows immediately (the proxy watches the keys; Wine `win32u-external-input-languages`).
- For the layout list (Keyboard Layouts in HKLM), extraction reads only the registry data from the manifests of the Windows 7 layout components (164 of them). The project does not use the layout DLLs (the keys follow XKB, the X Keyboard Extension).
- The check boxes of "Add Input Language" need Wine's `comctl32-treeview-checkbox-notify`. The Japanese text of the dialog needs `ntdll-mui-files`.
- Japanese input (fcitx5 and Mozc) works even when the input language is English.
- **Known differences**: Language names are in English ("English (United States)"). There is no Microsoft IME (Input Method Editor) row (the IME is on the Linux side). The session does not use the settings on the "Language Bar" tab.

### "Fonts" under "Appearance and Personalization"

- This is the Windows 7 Fonts folder (fontext.dll, and fms.dll, which lists the fonts). Linux fonts (grouped by family) and Windows 7 fonts are listed.
- fms.dll searches for font files by the path it gets using the size from GetFontFileInfo. It therefore needs Wine's `win32u-font-file-info`, which returns the same path (from the drive letter) and size as Windows. Before the patch, the last character was cut off, and only 5 fonts appeared: the bitmap fonts registered with a file name in the registry.
- `w4w win7 stage` puts the Windows 7 fonts into the Fonts key of the registry with the same names as on Windows ("Meiryo & Meiryo Italic & ... (TrueType)"). Extraction reads the names from the component manifests into `fonts.json`.

### "Internet Options" under "Network and Internet"

- Windows 7's `inetcpl.cpl` opens, with all seven tabs.
- The security zones have the levels of the disc's registry (`zonesRegistry` in `w4w/internal/extractwin7`).
- The Privacy tab shows "Custom" until the user presses "Default". Windows writes that value of each user at the first start of Internet Explorer, and here nothing does.
- Extraction reads the names and descriptions of the zones on the "Security" tab from urlmon.dll.mui on the installation media (`media.json`), and `w4w win7 stage` puts them in the registry (the same "Restricted sites" and so on as in Windows 7; Wine `urlmon-shell-zone-names`).

### Internet Explorer 8 and HTML Help

- `iexplore.exe`, `hh.exe`, `mshta.exe` and Internet Options use Windows 7's own HTML engine (`mshtml.dll`, `ieframe.dll`, `urlmon.dll`, `wininet.dll` and the rest), in 64-bit and in 32-bit.
- Only the programs in `appDefaults` of `w4w/internal/win7/parts.go` use these DLLs: the three above, the hosts of Internet Options (`rundll32.exe`, `control.exe`) and the programs that show help in their own window (`mmc.exe`, `regedit.exe`).
- Every other program keeps Wine's `urlmon.dll` and `wininet.dll`, and has no HTML engine.
- `ieproxy.dll` is Windows 7's in every program, because the registry of Internet Explorer makes it the proxy of common COM interfaces.
- Internet Explorer starts with a blank page and without the welcome pages, which need Microsoft's old servers.
- All tabs run in the process of the window (`TabProcGrowth` 0, a setting of Microsoft). The second process needs `CoImpersonateClient`, which Wine lacks.
- The branding step that Windows runs at the first logon (`BrandIEActiveSetup`) is left out. It slowed the logon and has nothing to apply.
- Web links, Internet shortcuts and `.html` files still open in the Linux browser.
- HTML Help shows the `.chm` files of Windows 7's tools, which are in `C:\windows\help\mui`.
- `winhlp32.exe` stays Wine's. Windows 7's own file only opens an article of Help and Support, which says that the old help format is not supported.
- Help and Support (`HelpPane.exe`) is not installed. Its window and catalog open here, but the text of the articles stays empty.

### "Programs and Features"

- This is the page of the Windows 7 appwiz.cpl. It opens from `appwiz.cpl`, from "Uninstall a program" in Control Panel, and from `control /name Microsoft.ProgramsAndFeatures`.
- Programs installed in Wine (64-bit, 32-bit, per-user) are listed, and the user can uninstall, change and repair them.
- A 32-bit dllhost.exe uninstalls 32-bit programs, as on Windows (Wine `shell32-win7-programs-and-features`).
- The page reads its own strings and icons under the name `appwiz.cpl`, so the project puts it in `system32`.
- Wine's mshtml and mscoree use Wine's appwiz.cpl to install Gecko and Mono. Only `control.exe` loads the builtin one for that purpose.
- **Known differences**: "Turn Windows features on or off" gives "not found", because Wine has nothing equivalent. `appwiz.cpl,,2` (Windows features) and `,,3` (default settings) also open "Programs and Features".

### "Shortcut" under "New"

- The "Create Shortcut" wizard of the same appwiz.cpl opens.
- The shell writes the shortcut into a hidden temporary file and then swaps it in. It therefore needs Wine's `kernelbase-replacefile-keep-attributes`, which keeps the attributes of the original file. Before the patch, the created shortcut was invisible.

### "Ease of Access" and "AutoPlay"

- The Windows 7 screens open.
- The project does not include Magnifier, Narrator, AutoPlay and so on, because nothing connects them to the Linux side (the category shows "表示する項目がありません" (there are no items to display)).

### Other Control Panel items

- "Folder Options" and "Taskbar and Start Menu" start `rundll32.exe shell32.dll,Options_RunDLL`. Wine's shell32 does not have that entry point. Therefore Wine's `rundll32-shell32-entry-points` runs the call again with `C:\w7\w7-rundll32.exe`. `w4w win7 stage` places that file, a copy of Wine's rundll32. The copy is not in WINE_PROGRAMS, so it uses the Windows 7 shell32. The same dialogs as in Windows 7 open.
- "Default Programs" is the Windows 7 page. "Keyboard" and "Mouse" are Wine's dialogs.
- "Advanced power settings" is `control.exe "powercfg.cpl",詳細な電源オプション`. The name only selects the applet (Wine `shell32-win7-applet-name`), so the advanced settings dialog opens, the same as without an argument. Before the patch, the name was passed as an argument, powercfg.cpl tried to open a page of the Control Panel window, and nothing opened.
- That advanced settings dialog contains a SysLink control, and powercfg.cpl creates it with the activation context removed (NULL). The dialog therefore does not open from a process without a Common Controls 6 manifest (Wine's rundll32.exe). It does open from control.exe.
- The Windows 7 "Power Options" page (powercpl.dll) shows Balanced and Power saver under "Preferred plans" and High performance under "Additional plans", as on a real machine. The plans' "personality" values are the GUIDs (globally unique identifiers) of the default plans, as on a real machine (Wine `powrprof-power-plans`). `w4w win7` adds the Flyout key of the battery meter, as on a real machine.
- "Administrative Tools" contains only "Services". The project does not include the other items (Computer Management, Event Viewer, Task Scheduler, ODBC, Memory Diagnostic, iSCSI, PowerShell and so on), because Wine has nothing for them to open.

### Management console

- "Services" and "Device Manager" run in the Windows 7 mmc.exe.
- The services are Wine's. The user can start and stop them and change the startup type. The "Recovery" settings in the properties are not saved, and there is no "Extended" view. The "Dependencies" tab does not show dependencies on load order groups.
- Device Manager shows the devices that Wine has. The project adds the device class names and icons from the Windows 7 registration (it does not add class installers or filters).

### Power icon

- Plugging and unplugging the charger and the remaining battery level update through `WM_POWERBROADCAST` (`PBT_APMPOWERSTATUSCHANGE`), which Windows sends to all windows.
- Wine does not send the message. Therefore the proxy checks `GetSystemPowerStatus` every 2 seconds (every 30 seconds if there is no battery) and sends the message when the status changes.

### Clock flyout

- Clicking the clock opens the flyout. Its calendar (the month calendar of the Windows 7 Common Controls 6) uses the calendar functions introduced in Vista, so Wine's `kernelbase-calendar-date-functions` provides them. The argument order, ranges and errors match what was measured on Windows 7.
- `kernelbase-calendar-date-functions` also matches these to Windows 7 (XP uses the same formats):
  - the Japanese date formats (the long date has no day of the week, and the day of the week appears below the clock; the short date is `yyyy/MM/dd`),
  - the abbreviated month names,
  - the counting of eras.
- The calendar puts a left-to-right mark before numbers. The project does not draw the mark, the same as Windows (`gdi32-bidi-format-controls`).

### Network Connections

- The project places the network files from the file table.
- As in Windows 7, Network Connections opens from "Change adapter settings" in "Network and Sharing Center" under "Network and Internet" in Control Panel (also from `ncpa.cpl`).
- The Sharing Center map (this computer → network → Internet) and the active networks (name, location, access type, connections):
  - In Windows 7, the private Network List Manager of the Network Location Awareness (NLA) service provides them. In this project, Wine's netprofm.dll (`netprofm-win7-private-list-manager`) holds it inside the process.
  - Networks are identified by the gateway MAC address and the DNS suffix. They are named "Network", "Network 2" and so on, as in Windows 7, and saved in the registry (`NetworkList`).
  - An interface without a gateway is an "Unidentified network".
- Notification area:
  - The network icon (pnidui.dll) appears. Clicking it opens the same flyout as Windows 7 (VAN.dll: "Currently connected to", Network and Internet access, "Open Network and Sharing Center"; `netman-static-client-security`, `control-win7-name`).
  - If there is a wireless interface, the wireless networks in range are also listed. The user can connect (enter a key, and "Connect automatically"), disconnect and refresh the list. The network "Properties" do not open. (`wlanapi-win7-wireless-networks`; NetworkManager does the work through the settings helper. Networks that do not broadcast a name are not listed.)
- Connections:
  - In Windows 7, the Network Connections service (netman) holds the connections. The prefix does not have that service, so Wine's netman.dll (`netman-win7-connections`) creates the connection manager inside the process. `w4w win7 stage` adds `LocalServerInProcess` to the class, and Wine's `combase-local-server-in-process` serves a local server request inside the process.
  - The connections are the Linux Ethernet and wireless interfaces (`setupapi-reactos-network-adapters`, `setupapi-win7-network-components`; renaming is `netman-win7-rename`).
  - "Properties" shows the same component list, icons and Japanese names as Windows 7 (`setupapi-win7-network-components`).
  - The "Internet Protocol Version 4 (TCP/IPv4)" properties show the current settings (the NetworkManager profile). On "OK", they write the IP address, subnet mask, default gateway and DNS servers to the NetworkManager profile (`iphlpapi-win7-internal-store`, `dnsapi-dhcpcsvc-mswsock-win7-apply`; `ipv4-set` of the settings helper).
  - As in Windows 7, the new address takes effect immediately, and no restart is requested. The TCP/IP screen requests a restart if it cannot open the key of the NetBIOS over TCP/IP service (NetBT), so `w4w win7 stage` adds that key.
  - "Status" and "Details" show the current address. The IPv4/IPv6 connectivity in "Status" shows "接続していません" (Not connected), because there is no Network Location Awareness (NLA) service.
  - "Disable" and "Diagnose" do nothing.
- The notification objects of the TCP/IP components (tcpipcfg.dll, netcfgx.dll) are registered from INF files, so `w4w win7 stage` registers them.

### What `stage` restores

`w4w win7 stage` runs before every session. It reinstalls the DLLs and registrations that a Wine update overwrote (such as the names of "Computer", "Control Panel" and "Network").

`stage` does not know every value. A Wine update (`wineboot -u`) writes about 340 values of Windows 7's components again, and about 500 of XP's. For example, "New folder" then made a folder called "New". These values come back at the next login:

- `UpdateWine` (`w4w/internal/shellprefix/update.go`) notes each value that the update wrote, in `.yesterdesk-nt/wine-wrote.reg` of the template.
- `restore` (`w4w/internal/shared/switch.go`) gives such a value the data that the template had when it was last applied, and deletes the note.
- A value that `stage` wrote after the update stays as it is.
- Values outside `HKLM\Software` and values under `Software\Wine` stay as Wine wrote them.
- `restore` cannot repair an installation that an earlier version already changed. Running Setup again with the disc repairs it.

### Sharing folders

"Share with" and the Sharing tab share folders with Samba's usershares. Network drives are mounted with gvfs.

| File in `C:\w7\bin` | What it does |
|---|---|
| `linuxshare.dll`, `smb-share` | The share provider of Wine's netapi32 (`netapi32-local-shares`). It makes, changes and removes the shares. |
| `linuxnp.dll`, `smb-connect` | The network provider of Wine's mpr. File Sharing opens `\\COMPUTER\SHARE` at its end, and says "Your folder can't be shared." without it. |

- Windows 7's `ntshrui.dll` is the window, and `networkexplorer.dll` is the Network folder.
- As in Windows 7, the share itself gives Everyone full access. The rights of the folder limit it.
- Samba starts at the logon when there are shares, and the network drives are connected again (`session/supervisor.c`).
- Limit: 32-bit programs have no network provider.

### Which programs use the Windows 7 DLLs

To give the file open and save dialogs of Windows applications the Windows 7 form, the project also makes the applications use the DLLs that the dialog loads. Only the shell uses the other DLLs.

| Program | Windows 7 DLLs | Setting |
|---|---|---|
| Shell (`w7-explorer.exe`) | All the shell DLLs in the file table (14), and the Windows 7 Common Controls 6 | `native` in AppDefaults |
| Windows applications (64-bit and 32-bit) | The 10 file dialog DLLs (`explorerframe`, `shell32`, `shlwapi`, `propsys`, `shdocvw`, `dui70`, `duser`, `profapi`, `thumbcache`, `linkinfo`) | `native,builtin` in DllOverrides |
| Wine's own programs (the desktop `explorer.exe`, services, `start`, `winemenubuilder`, `winebrowser`, `control`, `rundll32` and so on) | None | `builtin` in AppDefaults |
| `dllhost.exe`, which makes thumbnails | The 10 file dialog DLLs (Common Controls 6 is Wine's) | `builtin` for comctl32 only, in AppDefaults |

Inside an application, the Windows 7 DLLs use the Windows 7 Common Controls 6, and the application itself uses Wine's Common Controls 6 (Wine patch `ntdll-external-win7-comctl32`).

For an application that does not work well with the Windows 7 DLLs, the user can make it use Wine's DLLs (the file dialog then becomes Wine's). The user specifies the application by executable name. The choice is recorded in the prefix, so it also applies from then on.

```sh
.local/bin/w4w win7 builtin .local/prefix-win7 app.exe          # Use Wine's DLLs
.local/bin/w4w win7 builtin .local/prefix-win7 app.exe --undo   # Go back to the Windows 7 DLLs
```

To try it only once, start the application from a terminal in the session with `WINEDLLOVERRIDES="$WINEDLLOVERRIDES;explorerframe,shell32,shlwapi,propsys,shdocvw,dui70,duser,profapi,thumbcache,linkinfo,comctl32=b" wine app.exe` (this appends to the value that the session has set).
