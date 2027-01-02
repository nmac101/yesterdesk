# The files of Windows 7 that are used

## Windows 7 files used

`w4w extract-win7` extracts only the files below from `sources/install.wim` of the ISO into `.local/assets-win7`.

- Of the per-edition images, it uses Professional (if there is none, the last image). The shell files are the same in every edition.
- The image's default language determines the language. `w4w extract-win7` also extracts the MUI (Multilingual User Interface) files of that language (such as `ja-JP\shell32.dll.mui`).

The entries below give the files and how the project uses them.

### Shell and shell DLLs

- `explorer.exe`: the shell (x64), placed as `C:\w7\w7-explorer.exe`.
- `explorerframe`, `shell32`, `shlwapi`, `propsys`, `shdocvw`, `dui70`, `duser`, `profapi`, `thumbcache`, `linkinfo`, `winbrand`: the Windows 7 shell DLLs. The shell uses them, and so do the file dialogs of programs in the session (see "Which programs use the Windows 7 DLLs" in prefix.md).
- `sndvolsso`, `shacct`, `authui`, `printui`, `compstui`: DLLs that only the shell uses. They provide the notification area volume, the edition name, user picture and shutdown in the Start menu, and the print queue and printer properties in "Devices and Printers". The reason for using printui and compstui is that Wine's printui has no print queue window, and Wine's compstui lacks the functions that the property sheets use.
- `actxprxy`: the proxy for Windows 7 interfaces.
  - The project places it under the name `w7actxprxy.dll`. Wine's actxprxy.dll stays as the proxy for Wine's DLLs.
  - A Wine update re-registers to Wine's version the proxies of the interfaces that Wine's actxprxy.dll also has (such as IShellBrowser). The project therefore restores the Windows 7 registrations after an update.
  - Wine's proxy sends only the first 1 byte of an item ID list, so double-clicking a folder and "Computer" in Start did not open.
- `imageres`, `sud`, `DeviceCenter`: DLLs from which only strings and icons are read (no override).

### "Devices and Printers"

- Files: `fundisc`, `fdProxy`, `fdPnp`, `fdprint`, `DeviceDisplayObjectProvider.exe`, `DDOIProxy`, `DDORes`, `DeviceDisplayStatusManager`, `DeviceMetadataParsers`, `dmrc`, `PNPXAssoc`, `PNPXAssocPrx`, `devobj`, `devrtl`, `StructuredQuery`, `prncache`, `prnfldr`.
- Use: Function Discovery, the device display object provider, the Printers folder and so on, which "Devices and Printers" (`DeviceCenter.dll`) uses.
- Wine has no DLLs with these names, so the project puts them in `system32` (`.local/assets-win7/devices`).
- The registration goes into a separate `registry-devices.reg`.

### Notification area system icons

- `stobject`, `batmeter`: the system icons of the notification area (volume and power; `batmeter` shows the battery).
- `mmres`: the audio device icons (Wine's `mmdevapi-win7-endpoint-icons` makes them a device property).
- `SndVol.exe`: the volume flyout that the volume icon opens, and the volume mixer.
- The project puts these in `system32`, the same as `devices` (`.local/assets-win7/tray`).
- The registration (the system tray objects, and the power settings and plans that the power icon and Power Options read) goes into a separate `registry-tray.reg`.

### Control Panel settings

Files: `timedate.cpl`, `mmsys.cpl`, `powercfg.cpl`, `powercpl.dll`, `sysdm.cpl`, `netid.dll`, `SystemPropertiesComputerName.exe`, `SystemPropertiesAdvanced.exe`, `SystemPropertiesRemote.exe`, `SystemPropertiesProtection.exe`, `Display.dll`, `shgina.dll`, `systemcpl.dll`, `cttune.exe`, `main.cpl`, `devmgr.dll`, `themecpl.dll`, `themeui.dll`, `desk.cpl`, `usercpl.dll`, `shpafact.dll`, `UserAccountControlSettings.exe`, `UserAccountControlSettings.dll`, `wpccpl.dll`, `Wpc.dll`, `infocardcpl.cpl`, `infocardapi.dll`, `icardres.dll`, `Vault.dll`, `appwiz.cpl`, `osbaseln.dll`, `runonce.exe` (32-bit only).

Use:

- "Date and Time" (from "Change date and time settings" in the clock flyout).
- "Sound" (from "Playback devices" and "Recording devices" of the volume icon).
- The advanced settings of Power Options. powercpl.dll is the power plan object that writes those changes. The project also places the MUI of powrprof.dll for the names and units.
- System Properties (the "Computer Name", "Hardware" and "Advanced" tabs).
- "Display" in Control Panel (the text size and screen resolution pages). shgina.dll is the object that Display.dll creates when it opens.
- "System" (systemcpl.dll; "Properties" of "Computer").
- "ClearType Text Tuner" (cttune.exe; "Adjust ClearType text" in "Display"). The project does not include the elevation server that applies the settings to all users.
- "Mouse" and "Keyboard" (main.cpl; the Hardware tab is devmgr.dll).
- "Personalization" (themecpl.dll).
- "Window Color and Appearance" (themeui.dll and desk.cpl; desk.cpl is native, in place of Wine's).
- "User Accounts" (usercpl.dll; shpafact.dll is the elevation factory that the administrator pages use).
- "User Account Control Settings", and, in the same category, "Parental Controls" (wpccpl.dll and Wpc.dll), "Windows CardSpace" (infocardcpl.cpl and infocardapi.dll; icardres.dll is the name and icon) and "Credential Manager" (Vault.dll).
- "Programs and Features" (appwiz.cpl, and osbaseln.dll, which appwiz.cpl imports). The project also puts the 32-bit versions in `syswow64`, and their registration goes into `registry-settings-wow64.reg`.
- `runonce.exe`, which starts the 32-bit programs of the Run key at logon (explorer.exe calls it).

How the settings reach Linux: Wine's `dlls-date-time-to-linux` turns the date, time and time zone into Linux settings. Wine's w32time (`w32time-linux-ntp-service`) turns "Internet Time" into Linux settings.

Placement: the project puts these in `system32`, the same as `devices` (`.local/assets-win7/settings`). The registration (the class of the clock flyout and so on) goes into a separate `registry-settings.reg`.

### Network

Files: `ncpa.cpl`, `netshell.dll`, `wlanutil.dll`, `netcfgx.dll`, `tcpipcfg.dll`, `netcenter.dll`, `qutil.dll`, `pnidui.dll`, `VAN.dll`, `RASMM.dll`, `WlanMM.dll`, `WLanConn.dll`, `wlandlg.dll`, `xwizards.dll`, `xwizard.dtd`, `xwreg.dll`, `xwtpdui.dll`, `xwtpw32.dll`, `DriverStore\ja-JP\*.inf_loc`, `setupapi.dll` (data).

Use:

- "Network Connections" (the folder of netshell.dll).
- The connection properties (netcfgx.dll; network components and bindings).
- "Internet Protocol Version 4 (TCP/IPv4) Properties" (tcpipcfg.dll).
- "Network and Sharing Center" (netcenter.dll; it imports qutil.dll).
- The network icon in the notification area (pnidui.dll) and its flyout (VAN.dll). The list belongs to the media managers: RASMM.dll handles dial-up and VPN, and WlanMM.dll handles wireless.
- The wizard for connecting to wireless networks (WLanConn.dll, and xwizards.dll and others that run it). For wlandlg.dll, only Wine's wlanapi.dll reads it, for the screen that asks for the key and its text.

Placement: the project puts these in `system32`, the same as `devices` (`.local/assets-win7/network`). It places netcfgx.dll on top of Wine's fake DLL and loads it as native. The registration goes into `registry-network.reg`.

- `inf_loc` files are the translations of the component names. Wine's setupapi reads them from `system32\DriverStore\<language>` (the language code), as Windows 7 does. The project takes only those of the component INF files that the image's registry has.
- Only the device class icons are read from setupapi.dll. The project places it at `C:\w7\res\setupapi.dll`.

### Cursors, screen savers and logon screen

- `Cursors\*.cur`, `*.ani`, `user32.dll`: the Windows 7 cursors. The project makes the Aero scheme into the X cursor theme `yesterdesk-nt-win7` (the I-beam and crosshair are those of user32.dll). It puts the files of all the schemes in the prefix's `Windows\Cursors`, and turns the scheme list (`Control Panel\Cursors` in the SOFTWARE hive) into `registry-cursors.reg`.
- `Bubbles.scr`, `Mystify.scr`, `PhotoScreensaver.scr`, `Ribbons.scr`, `scrnsave.scr`, `ssText3d.scr`: the screen savers that Screen Saver Settings lists and the session starts (the project puts them in `system32`, the same as `settings`).
- `Branding\Basebrd\basebrd.dll`: the edition name on the logon screen.
- `wer.dll`, `werui.dll` and their MUI files: the "has stopped working" window of a program that crashed (`session/crash-report.c`).
- `LogonUI.exe`, `Utilman.exe` and its MUI: the logon screen and its Ease of Access in Yesterdesk's own login screen, in `assets-win7/logon`.

### 32-bit DLLs, data files and fonts

- The 32-bit versions (`SysWOW64`) of the DLLs above and of `imageres`: the file dialogs, icons and names of 32-bit programs.
- Common Controls 6 (amd64 and x86): the comctl32 that only the Windows 7 DLLs use. `C:\w7\comctl32.dll` (32-bit: `C:\w7\wow64\comctl32.dll`).
- `locale.nls` (data): the formats and names of every region. Setup merges it with Wine's own file into `yesterdesk-locale.nls` in the prefix (`w4w/internal/regional`, Wine `ntdll-external-locale-data`). Setup changes the user's formats only where they still have the value that Wine gave them.
- `kernel32.dll.mui` and `netmsg.dll.mui` (data): only the texts of the system's error messages are read. `C:\w7\messages.dll` and `C:\w7\netmsg.dll` (Wine `kernelbase-external-system-messages`).
- user32.dll (data): only the system icons are read. `C:\w7\res\user32-w7.dll` (Wine `user32-external-win7-system-icons`).
- `ja-JP\notepad.exe.mui` (data): only the text file type names ("テキスト ドキュメント" (Text Document), and the name used by "New") are read. `C:\w7\res\notepad.exe.mui`.
- Segoe UI (also Segoe UI Symbol), Consolas, Tahoma, Microsoft Sans Serif, and Meiryo and MS UI Gothic (for Japanese): the fonts of the Windows 7 UI and dialogs. Calculator uses Segoe UI Symbol and Consolas for the "←" and "1/x" keys and for the display.
- Marlett: the symbols of the window buttons and of the Start menu arrow (Classic).

### Theme and sounds

- `Resources\Themes\Aero`: the Aero theme (a format 4 msstyles file; Wine reads it with `uxtheme-msstyles-format-4`).
- `Windows\Media` (including the sound scheme folders): sounds, placed in `C:\windows\Media`.
  - The project turns `AppEvents` and `Control Panel\Sound` of the default user hive (`Users\Default\NTUSER.DAT`; it is only read and not kept) into `registry-sounds.reg` for the sound schemes, and imports the file into the prefix only 1 time. After that, the values are the user's settings in the "Sound" dialog.
  - The image was built with Windows on D:, so the scheme's sounds are `D:\Windows\Media\…`. The project changes them to `C:\Windows\Media\…`, as on an installed Windows 7. In a prefix where an earlier version imported them with D:, the next `setup.sh` changes them to C:.
  - The startup sound is a resource of `imageres.dll` (WAVE 5080).

### Management console

- `mmc.exe`, `mmcndmgr.dll`, `filemgmt.dll`, `services.msc`, `servdeps.dll`, `devmgr.dll`, `WindowsShell.Manifest`: the management console, "Services" (`servdeps.dll` is the "Dependencies" tab of the properties) and "Device Manager".
- The project puts `WindowsShell.Manifest` in `C:\windows`. The Windows 7 comctl32 reads it in order to draw property sheets with the theme.

### Accessories and games

These are Windows 7's own programs.

Files:

- `calc.exe`.
- `charmap.exe`, and `getuname.dll`, which holds the character names (charmap.exe does not start without it).
- `mspaint.exe`, `wordpad.exe`, `SoundRecorder.exe`, `SnippingTool.exe`, `StikyNot.exe`.
- The handwriting components that SnippingTool.exe and StikyNot.exe use: `InkObj.dll`, `rtscom.dll`, `InkDiv.dll`, `tpcps.dll`, `InkEd.dll`, `wisptis.exe`.
- The Private Character Editor for user-defined characters (EUDC, end-user-defined characters) `eudcedit.exe`, and `HelpPaneProxy.dll`, the proxy for the help window that the editor creates at startup.
- `UIRibbon.dll`, `syncui.dll`.
- Command Prompt `cmd.exe` (64-bit and 32-bit). Batch files of 32-bit programs run with the one in syswow64. It shows the Windows 7 version, not the prefix's Windows 10, and prints the startup copyright line with the Windows 7 winbrand.dll.
- Task Manager `taskmgr.exe` (64-bit and 32-bit). Ctrl+Shift+Esc opens the 64-bit one.
  - Linux processes are also listed.
  - The pcwum.dll of Wine's `pcwum-processor-counters` answers the CPU usage.
  - The "Services" button opens the Windows 7 "Services".
  - "Resource Monitor" opens nothing, because the project does not include the program it would open.
- "About Windows" `winver.exe` (64-bit).
- Notepad `notepad.exe` and Registry Editor `regedit.exe` with its `clb.dll` and `ulib.dll` (64-bit and 32-bit).
  - `w4w` and the session import registry files with Wine's `regedit`, which they start by its path in Wine's own folder (`winerun.ownProgram`).
- DirectX Diagnostic Tool `dxdiag.exe` with `dxdiagn.dll`, System Information `msinfo32.exe`, Game Controllers `joy.cpl`, Windows Installer `msiexec.exe`, `regsvr32.exe`, `wscript.exe` and `write.exe` (64-bit and 32-bit).
  - The installation itself is done by Wine's `msi.dll`. Its helper program is `winemsiexec.exe` (Wine patch `msi-own-helper-program`).
- The programs of the Command Prompt, in place of Wine's (`commandsGroup` in `internal/extractwin7`; 64-bit and 32-bit, `klist.exe` and `PnPutil.exe` only 64-bit): `arp`, `attrib`, `cacls`, `icacls`, `certutil`, `chcp`, `cscript`, `expand`, `extrac32`, `fc`, `find`, `findstr`, `fsutil`, `hostname`, `ipconfig`, `klist`, `lodctr`, `unlodctr`, `makecab`, `mode`, `more`, `net`, `net1`, `netsh`, `netstat`, `ping`, `PnPutil`, `reg`, `regini`, `Robocopy`, `runas`, `sc`, `schtasks`, `sdbinst`, `SecEdit`, `setx`, `shutdown`, `sort`, `subst`, `systeminfo`, `taskkill`, `tasklist`, `timeout`, `tree`, `where`, `whoami` and `xcopy`, with the libraries that Wine lacks (`ulib.dll`, `ifsutil.dll`, `netmsg.dll` and others).
  - `net1`, `netsh` and `systeminfo` see Windows 7's version. `netsh` has the contexts `interface`, `dnsclient` and `winhttp`.
  - `klist` starts, but lists nothing: this Wine has no Kerberos.
  - `dism.exe`, `wusa.exe` and `wevtutil.exe` stay Wine's: Microsoft's need Windows servicing and the channels of the event log, and installers call them.
- `C:\windows\explorer.exe` is a copy of the Windows 7 file, for its icon and properties. What runs under that name is Wine's (`explorer.exe=builtin`), which starts the shell's.
- Magnifier `Magnify.exe` (in the "Ease of Access" folder).
  - Wine's magnification.dll (Wine `dlls-win7-magnifier`) does the drawing. The project does not use the Windows 7 Magnification.dll, because it draws with win32k calls that Wine's user32 does not have.
  - Magnifier is shown the Windows 7 version, so there is no desktop composition. As in Windows 7 Basic and Classic, Magnifier docks at the top of the screen. Full screen and lens modes cannot be used.
- Games: Solitaire, Spider Solitaire, FreeCell, Hearts, Minesweeper, Purble Place, Mahjong Titans, Chess Titans.
- Jet 4.0, DAO, 32-bit ADO and OLE DB, and `drivers\gm.dls`.

Extraction (`APPS` of `w4w extract-win7`):

- It extracts the component (WinSxS) that holds each file, and the component with the strings of the language.
- It creates the locations written in the manifests (`apps/GROUP.json`), the Start menu items and the registry files (`registry-apps-GROUP.reg` and `-wow64.reg`).

Placement in the prefix:

- The prefix places these programs at the same locations as Windows 7.
- Wine programs with the same names (WordPad, Command Prompt, Task Manager) are set to native.
- The ribbon of Paint and WordPad (`UIRibbon.dll`) is also placed in both 64-bit and 32-bit and set to native.
- WordPad also uses MFC (`mfc42u.dll`) and Wine's `urlmon-unc-intranet` (for the default values from the DTD of the settings XML).

Start menu:

- The project creates the items only 1 time, in the same folders as Linux programs ("アクセサリ" (Accessories) and "ゲーム" (Games)), and names them with desktop.ini, as Windows 7 does. Windows 7 writes the names as resources of gameux.dll and other DLLs, but those DLLs in the prefix are Wine's, so the project writes the strings that extraction reads from the .mui files on the installation media.
- The project also creates the folders with English names (Accessories, Games), as Windows 7 does, and gives them Japanese names with desktop.ini. Windows 7 looks up Calculator and other programs by these English paths when it adds them to the frequently used programs of the Start menu at the first logon.
- A game item opens the game itself (in Windows 7, it goes through the "Games" folder).
- In Windows 7, the Private Character Editor item is created in each new user's Start menu (the Default profile). Here the project creates it in the common folder, the same as the other items ("System Tools" under "Accessories").

User-defined characters and MIDI:

- The project adds the same registrations for user-defined characters (`EUDCCodeRange` and `HKCU\EUDC`) as XP and Windows 2000 have. Drawn characters also appear in the text of other programs (Wine `comctl32-treeview-width-after-custom-draw`, `win32u-drawcaptiontemp-pushed-dither`).
- `gm.dls` is the instrument set of the MIDI software synthesizer (`swsynth.dll`, 64-bit and 32-bit; Wine's `setupapi-win7-network-components` reads it from Drivers32).
- Windows 7's own DLLs get the Common Controls 6 of Windows 7 (`C:\w7\comctl32.dll`) through Wine's `ntdll-external-win7-comctl32`. Programs themselves keep Wine's.

### Internet Explorer

- Internet Explorer 8 and what uses its engine, in 64-bit and 32-bit (`internet` in `internal/extractwin7`): `iexplore.exe`, `hh.exe`, `mshta.exe`, `inetcpl.cpl`, `hhctrl.ocx`, `itss.dll`, `itircl.dll`, `mshtml.dll`, `ieframe.dll`, `iertutil.dll`, `urlmon.dll`, `wininet.dll`, `jscript.dll`, `vbscript.dll` and the DLLs they load.
- Their English texts, registry and Start menu items come from the component manifests.
- The help files of the tools (`Windows\Help\mui\*.chm`, 50 files).
- Together they take about 81 MB.

### Pictures and desktop themes

- `img0.jpg`, User Account Pictures, the Start menu `desktop.ini`: the wallpaper, the user pictures and the Japanese names of the Start menu folders.
- `Resources\Themes\*.theme`, `Resources\Ease of Access Themes\*.theme`, `Web\Wallpaper`, `Globalization\MCT` (country themes; "日本" (Japan) for Japanese), `PhotoMetadataHandler.dll`, `mctres.dll`: the Personalization theme list and background pictures.
  - The project places them in the lowercase `windows\resources\themes` of the Wine prefix. The `Resources\Themes` that an earlier version created is moved there.
  - PhotoMetadataHandler.dll is the class that makes picture thumbnails. As in Windows 7, it runs in the thumbnail cache's surrogate process (dllhost.exe). Wine's `combase-rpcss-cross-process-calls-one-surrogate` passes the resulting bitmap to another process.
  - mctres.dll holds the names of the country themes.
  - `w4w win7 stage` registers the country theme in `InstalledThemes\MCT`, the same as the Windows 7 default.

### How the extracted files are placed

The project does not modify the extracted files. In the prefix, it puts MUI files in the language folder next to the DLL, as Windows 7 does (`system32\ja-JP\shell32.dll.mui`), and Wine reads them. The Wine patch `ntdll-mui-files` searches a language-neutral DLL's MUI file for resources that are not found in that DLL. For files placed under a different name (`w7-explorer.exe`, `w7actxprxy.dll`), the project gives the MUI file that name too.

### Registry

Windows 7 writes the files and registry values of each component in a manifest (`WinSxS\Manifests`).

- `w4w manifests` turns the manifests of the components of the files above into `.reg` files: registry keys and values, and the default values of settings (the configuration schema).
- The project does not move the whole registry of an installed Windows. It adds only what the components of the used files register.
- The project changes values that point to an icon by index (`shell32.dll,3`) to the resource ID (`shell32.dll,-4`). The IDs are the same in the Windows 7 and Wine shell32, but the order differs.
- 32-bit components have their own manifests (`wow64_`), so the project builds the 32-bit registration (`registry-wow64.reg`) in the same way and imports it with the 32-bit regedit.
- The project takes the text file type and icon from the notepad component (Windows 7's Notepad opens the files).
- `w4w win7` points the `FileOpenDialog` that the Windows 7 comdlg32 component registers (the dialog that the shell's "Browse" opens) to the dialog of Wine's comdlg32. The component's files are Wine's, so the project does not extract them.

Network components (clients, services, protocols) are installed by Setup from INF files, and the manifests have no registration for them.

- Into `registry-network.reg`, the project puts the keys of those classes and the `Control\Network` key from the image's SYSTEM hive (`Windows\System32\config\SYSTEM`; it is extracted, only read, and not kept).
- The project does not include `Config` of `Control\Network` (the component bindings). netcfgx.dll builds it to match the session's adapters, as in Windows 7.
- For the adapter class, the project includes only the key itself. Wine's `setupapi-reactos-network-adapters` and `setupapi-win7-network-components` create the adapters from the Linux interfaces.
- The project rewrites the classes' `IconPath` to `C:\w7\res\setupapi.dll`.
