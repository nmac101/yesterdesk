# Features that came from LunaticOS

## Features that came from LunaticOS

These features were made in [LunaticOS](https://github.com/chrisnew/LunaticOS) and taken into this project. In patch descriptions and comments, "the bench" means LunaticOS's Docker environment for development, and "the EeePC" means the real machine (Atom N550) on which the LunaticOS author measured.

### USB memory sticks and disc images

Mounting and removal:

- `session/removable.c` watches UDisks2 changes over D-Bus and mounts USB memory sticks and memory cards with UDisks2 (`/media/USER/LABEL`, that is `/media/user/label`; Linux programs can see them too).
- Wine's mountmgr.sys follows UDisks2. The patches in `wine/patches/storage` (the 6 from `mountmgr-udisks2-signals-only` to `mountmgr-free-removed-letters`) turn each device into a "リムーバブル ディスク" (Removable Disk) with one drive letter, make eject unmount and power off the device, and free the letter of a removed drive.
- In the XP shell, `xptray.exe` provides the connect sound, the balloon and "ハードウェアの安全な取り外し" (Safely Remove Hardware), and `autoplay.exe` provides AutoPlay, using the text and templates of the XP files (in XP the Shell Hardware Detection service did this).
- In the Windows 2000 shell, `autoplay.exe --watch` stays resident and only runs the AutoRun of an arriving CD or disc image (Windows 2000 has no dialog).
- "ハードウェアの安全な取り外し" (Safely Remove Hardware) lists only USB memory sticks and disc images (it does not list the computer's own CD drive; `mountmgr-disc-image-bus-type`).
- Before removal, it closes the folder windows that show that drive, as XP does. Without this, window change notifications kept the folder open and the drive could not be unmounted.
- For a USB memory stick encrypted with LUKS (Linux Unified Key Setup), `xptray.exe --unlock` (msgina's "コンピュータのロックの解除" (Unlock Computer) template) asks for the password. The password passes only through a pipe and D-Bus to UDisks2's Unlock.

Disc images:

- For "マウント" (Mount) on an .iso, `linux-launch.exe --mount-iso` starts `iso-mount` (`session/iso-mount.c`), which attaches the image read-only to a loop device with UDisks2. mountmgr.sys makes it a CD drive.
- `mountmgr-eject-disc-images` makes "取り出し" (Eject) perform the unmount. The "取り出し" (Eject) of the ReactOS shell opens the drive `\\.\E:`, so `ntdll-mountmgr-drive-device-eject` makes that name also reach the mountmgr.sys device.
- The mountable types are .iso, .cue, .nrg, .img, .ima, .flp and .vfd (the same as yesterdesk-9x; the content is read as in `../yesterdesk-shared/disc/disc_image.h`).
- The content, not the name, decides whether an image is a CD or a floppy.
- For a CD, the loop device is created read-only. For an image whose data track has 2352-byte sectors, a copy converted by `disc-data` to 2048-byte sectors is used (the copy is deleted as soon as the loop device is created).
- A floppy becomes A: (B: if there is a real one) and is writable.
- There is one CD drive and one floppy drive; a new image replaces the previous one. An image is not replaced while a program is using it.
- `linux-launch.exe --eject-disc cd|floppy` ejects. Ejecting also stops the music.

Audio tracks:

- `disc-audio` (`../yesterdesk-shared/disc/disc-audio.cpp`) plays the music tracks. mountmgr.sys starts it at the first request about tracks or audio and passes the requests over a socket (`mountmgr-disc-image-audio`).
- Which image it is comes from what iso-mount wrote to `$XDG_RUNTIME_DIR/yesterdesk-nt-cd`.
- When the disc leaves the drive, the socket closes and `disc-audio` exits.
- For a CD that starts with music, `disc-data` creates, as Windows does, a small ISO containing `Track01.cda` and the like (`../yesterdesk-shared/disc/cda_disc.h`). For a CD that starts with data, no .cda files appear, as in Windows.
- Linux programs open images with `package/yesterdesk-nt-disc.desktop`.

### Network

- "開く" (Open) on a .desktop file: `linux-launch.exe --desktop` starts it with the neighboring `desktop-entry` (a script that calls `linux-apps --open`).
  - A file that does not have execute permission and is not in the app directories (XDG `applications`) is started only after its command is shown and confirmed, because a file from the Web can run anything.
  - `Type=Link` is opened with `xdg-open`.
- Linux commands in "ファイル名を指定して実行" (Run):
  - `linuxrun.dll` (`xp-explorer/helpers/linuxrun.c`; `linuxrun64.dll` for Windows 7) is registered in `ShellExecuteHooks` (by `w4w extras` on XP, by `session/shell-verbs.c` elsewhere; Windows 7 also needs the policy `EnableShellExecuteHooks`).
  - The same class is also in the XP template, so switching shells can remove the registration. Therefore `w4w shared` deletes the "registered" mark (`shell-verbs.json`) at every switch, and the next session registers again.
  - The DLL passes to `linux-launch.exe --run` only names that Windows does not have. The neighboring `run-command` (a script that calls `linux-apps --run`) looks the name up and starts it.
  - If `linux-launch.exe` exits with 3, that means "not found", and the shell shows its usual error.
  - The DLL does nothing in processes other than the shell.
- When the terminal is xterm: xterm's default font has no Japanese, so the session passes the default value in `session/app-defaults` (`Monospace:lang=en`) with `XAPPLRESDIR`.
  - Settings in `~/.Xresources` take priority.
  - The session does not pass it when `XAPPLRESDIR`, `XUSERFILESEARCHPATH`, `~/XTerm` or `~/UXTerm` exists.
- My Network Places: `session/network-places.c` uses Avahi mDNS/DNS-SD (multicast DNS / DNS-based service discovery) to find computers that announce SMB (Server Message Block) shares. When something changes, it starts `.local/bridge/network-shortcuts --write` (`session/network-shortcuts.c`), which places the shortcuts (only the C program stays resident). Names and addresses that come from the network are not trusted, and only private addresses are used.
- Network drives:
  - Wine's mpr.dll (`ntdll-network-drives-no-stat`, `mpr-persistent-connections`, `mpr-external-connect-dialogs`, `credui-credential-control`, `mpr-network-browsing`) passes connections to the network provider `linuxnp.dll` (`xp-explorer/helpers/linuxnp.c`).
  - `smb-connect` (`session/smb-connect.c`) mounts the SMB share with gvfs (a link into `dosdevices/unc`).
  - The password is handed over in a file in the user's runtime directory and deleted as soon as it is read.
  - `session/netdrive-watch.c` removes the link of a drive while the other computer does not respond (together with `ntdll-network-drives-no-stat`, this keeps other drives from being made to wait).
- Sharing: XP's "共有" (Sharing) tab (ntshrui.dll) asks `linuxshare.dll` for a share through netapi32 (`netapi32-local-shares`, `hnetcfg-no-firewall-services`, `advapi32-effective-rights`), and `smb-share` (`session/smb-share.c`) creates a Samba usershare. Samba runs only while there is a share.

### Access permissions and user accounts

- Wine keeps the DACL (discretionary access control list) in the extended attribute `user.wine.dacl` (`server-external-stored-dacl`).
- In an XP session, the 8 patches from `advapi32-inheritance-source` to `advapi32-external-inherit-walk` (`wine/patches/network`, in `series` order) apply XP access permissions to Linux POSIX ACLs (access control lists) and modes, and create XP DACLs from Linux permissions (for tests, `tests/lib/posix_acl.py` and `tests/lib/wine_dacl.py` read and write the same format in Python).
- The home folder is not opened to other people (`server-external-home-closed`).
- XP's "ユーザー アカウント" (User Accounts) (netplwiz.dll) asks `linuxaccounts.dll` for accounts through netapi32 (`ntdll-run-encoding`, `netapi32-local-accounts`, `advapi32-local-account-names`, `control-external-userpasswords2`). `account` (`session/account.c`) runs a root helper program (a copy of `yesterdesk-nt-account` from `session/account-root.c`) through polkit (`pkexec`) and changes the Linux and Samba accounts.
- "ユーザー アカウント" (User Accounts) of Windows 7 (usercpl.dll) uses the 64bit build of the same provider (`C:\w7\bin`). It goes through Wine's `oleaut32-expand-typelib-path` and the 7 patches from `netapi32-win7-user-accounts` to `winbio-no-units` (`wine/patches/win7-control-panel`: listing, password checking and changing, shacct.dll's SAM (Security Account Manager), the elevation moniker, deletion) (windows7.md).
- Administrator password: the session's polkit agent (`session/polkit-agent.c`) asks with a dialog that has the XP look with the screen grayed out (`greeter/permission.c`). In the ReactOS shell it has the ReactOS look. In the Windows 7 shell it has the User Account Control look with the screen dimmed (`greeter/permission-w7.c`, windows7.md). Only polkit-agent-helper-1 and PAM (Pluggable Authentication Modules) see the password.

### Printers

- Wine's winspool (`wine/patches/printing`) follows CUPS. It handles printer change notifications, and passes property pages, the print job list, pause and cancel, the default printer and deletion to CUPS. The XP shell uses XP's printui.dll and compstui.dll for "プリンタと FAX" (Printers and Faxes) (only when both are present).

### Screen saver and lock screen (X11)

- `session/screen.c` starts the screen saver (a .scr with `/s`) and the lock screen, based on notices from `session/idle-watch.c` (the IDLETIME counter of the X SYNC extension) and the settings in the prefix's `user.reg` (XP's Display Properties, Windows 7's screen saver settings).
- Before the screen saver, `session/screen.c` asks the active Windows program (`linux-desktop.exe --saver`, patch `dlls-external-screen-saver-question`). When the screen is locked or unlocked, it tells the programs that registered for it (`linux-desktop.exe --session`, patch `wtsapi32-session-notifications`).
- The XP lock screen (`greeter/xp-lock.c`) keeps one instance waiting hidden and shows it immediately at lock time.
- The Windows 7 and ReactOS lock screens (`greeter/shell-lock.c`, same exchange) are started at lock time and use no memory while not locked.
- The Windows 7 one is the Win+L screen (user tile, "ロックしています" (Locked), password, "ユーザーの切り替え" (Switch User); drawn by the logon screen's `greeter/w7logon.c`, at positions measured on a real machine).
  - "ユーザーの切り替え" (Switch User) shows the LightDM logon screen beside the session (`dm-tool switch-to-greeter`).
  - The menu next to Shut down in the Start menu also has "ユーザーの切り替え" (Switch User) (`ntdll-winsta-win7-switch-user`: the suite mask that Windows 7's shlwapi looks at, and the multiple-session license value of the prefix). `WinStationDisconnect` writes `switch` to `lock-request`, and the session locks and then shows the logon screen in the same way.
  - When the same user logs in again on the logon screen, LightDM calls logind's `UnlockSession`, and `logind-watch` relays this and closes the lock screen (the password is not asked twice; this holds for every shell).
- The ReactOS one is msgina's "コンピュータはロック中です" (This computer is locked) and, after Ctrl+Alt+Del, "コンピュータをアンロックする" (Unlock this computer) (`greeter/rosdialog.c`).
- PAM checks every password (`/etc/pam.d/yesterdesk-nt-lock`, installed by `greeter/install.sh`).
- Win+L and `LockWorkStation` (`user32-lock-work-station-request`) request a lock with the file `lock-request`. The WM always keeps the lock screen window (`_YESTERDESK_NT_LOCK`) on top (only a screen saver that covers the screen goes above it).
- `session/logind-watch.c` locks before sleep and on `loginctl lock-session`.

### Folder windows and others

- In the ReactOS, Windows 7 and Windows 2000 shells, `session/shell-verbs.c` registers "マウント" (Mount) for disc images (.iso, .cue, .nrg, .img, .ima, .flp, .vfd) and "開く" (Open) for .desktop files (using `linux-launch.exe` in `C:\xp\linux-apps`). On XP, `w4w extras` registers them.
- Sounds:
  - In XP and Windows 7 sessions, the supervisor plays the sounds of the sound scheme with `playsound.exe` (`session/playsound.c`).
  - The first logon after boot (the kernel's boot id is compared with `boot-id` in the state folder) plays the startup sound (`SystemStart` on XP, the startup sound in `imageres.dll` on Windows 7). The second and later logons play `WindowsLogon`, logoff plays `WindowsLogoff`, and shutdown and restart play `SystemExit`.
  - For message boxes and MessageBeep, Wine's `message-beep-sound-scheme` plays the scheme's sounds (`SystemHand` and others).
  - The ReactOS prefix has no scheme, so ReactOS keeps the X bell.
- XP components: in an XP session, `w4w extract` also extracts the following from the user's CD, and `w4w extras` and `w4w xp-components` install them (from LunaticOS).
  - Jet 4.0 and ADO (ActiveX Data Objects), for programs of the XP era that use databases.
  - Accessories and games (Calculator, Paint, WordPad, Private Character Editor (the editor for user-defined characters, EUDC), Notepad and Command Prompt, Task Manager, Briefcase, Solitaire and others) and the "新規作成" (New) items.
  - The GM (General MIDI) instrument set of DirectMusic (`gm.dls`). MIDI is played with this instrument set by `swsynth.dll` (`xp-explorer/helpers/swsynth.c`), which Wine's `winmm-drivers32-midi` loads from Drivers32.
- XP's own programs in place of Wine's (`w4w/internal/xpcomponents`): Registry Editor, About Windows, DirectX Diagnostic Tool, Game Controllers, System Information, Windows Installer, `regsvr32.exe`, `wscript.exe`, `dpvsetup.exe` and `progman.exe` (`Tools`), and the programs of the Command Prompt (`Commands`).
  - `w4w` starts Wine's `regedit`, `reg`, `attrib` and `regsvr32` by their paths in Wine's own folder (`winerun.ownProgram`).
  - `C:\windows\explorer.exe` is XP's file, for its icon and properties. What runs under that name is Wine's (`explorer.exe=builtin`).
  - Add or Remove Programs (`appwiz.cpl`) is XP's. It lists 32-bit programs only. "Add/Remove Windows Components" opens nothing, because its program (`sysocmgr.exe`) is not installed.
    - `control.exe` keeps Wine's `appwiz.cpl`, which installs Gecko and Mono (`control-xp-wine-appwiz`).
  - The About window of 32-bit programs is XP's (`shell32-xp-about`). 64-bit programs still show Wine's.
  - When a 32-bit program crashes, XP's own error window opens (`dwwin.exe`, `faultrep.dll`; `kernelbase-xp-error-report`).
    - It has no button to send a report, because `w4w extras` sets Microsoft's policy `DWNeverUpload`.
    - A 64-bit program that crashes closes without a window. Its backtrace goes to the session's log.
  - System Information opens a page of Help and Support, which is not installed. So it shows nothing.
- `ProductName` in the registry is the name of the session's Windows (`w4w/internal/shared`, `productName`). The version numbers beside it stay those of Windows 10, because the user's installers compare them (`ntdll-program-windows-version`).
- Internet Explorer 6's HTML engine is used by iexplore.exe and wmplayer.exe, and also by rundll32.exe and XP's explorer, which lets XP wizards (Add Network Place, photo printing) open (mshtml stays disabled for other programs).
- HTML Help (`hh.exe`, `hhctrl.ocx`), HTML applications (`mshta.exe`), Internet Options (`inetcpl.cpl`) and Windows Help (`winhlp32.exe`, `winhelp.exe`) are XP's (`Internet` in `w4w/internal/xpcomponents`).
  - They use the same engine, and so do XP's accessories, whose Help menu opens HTML Help in their own process.
  - The Privacy tab shows "Custom" until the user presses "Default".
- So that XP's shell32 records "最近使ったファイル" (My Recent Documents), `Start_TrackDocs` and shdocvw's MruLongList are registered.
- For entry points of components that are not installed from the CD, the DLL of `xp-explorer/helpers/standins.c` is placed.
  - "小規模オフィスまたはホーム ネットワークをセットアップする" (Set up a home or small office network) and "ワイヤレス ネットワークをセットアップする" (Set up a wireless network) open XP's "ネットワーク接続" (Network Connections) (XP has no setting that hides these two).
  - "このファイルを電子メールで送信する" (E-mail this file) opens a new message in the Linux mail program (`xdg-email`).
  - Publishing to the Web and ordering photo prints online are hidden by policy.
- XP search:
  - `w4w extras` registers the search classes and folders from XP's self-registration information and installs Search Companion (srchasst; Rover the dog and others), Microsoft Agent (msagent), which animates the character, msxml3.dll, which reads the screen definition, and query.dll and the filters that read file contents (nlhtml.dll, offfilt.dll, mimefilt.dll).
  - Only xp-explorer.exe uses XP's query.dll. XP's msxml3.dll is also used by the programs with Internet Explorer 6's engine ([design.md](../design.md)).
  - A prefix without these extracted gets the classic search pane without the companion, and searching for contained text does not work.
  - As in XP, searching for contained text covers only file types that have a registered filter (files without an extension and the like are not found).
  - The Microsoft service behind "インターネットを検索する" (Search the Internet) has ended.
- Component help (the "?" of dialogs, F1, "ヘルプ" (Help) on right-click):
  - `w4w extract` and `w4w extract-win2k` extract the help files on the installation media (`*.hlp`, 2 to 4 MB) and place them in the prefix's `windows\help`.
  - In an XP session XP's winhlp32 displays them (patch `user32-microsoft-winhlp32`).
  - In the other sessions Wine's winhlp32 displays them (patch `user32-winhlp32-context-popups`).
  - For an environment extracted before this existed, they can be added by passing the media with `setup.sh --media`.
  - Without the files, and on ReactOS, which has no help files, nothing appears.
- The same components for Windows 7 and ReactOS:
  - In a Windows 7 session, `w4w extract-win7` likewise extracts Windows 7's own accessories and games, Jet 4.0, DAO (Data Access Objects), 32bit ADO and `gm.dls` from the media, and the `apps` and `midi` steps of `w4w win7` install them ([windows7.md](../windows7.md)).
  - For MIDI, the 64bit and 32bit builds of the same `swsynth.dll` are registered on the respective sides of Drivers32.
  - Windows 7 programs use Windows 7's Common Controls 6 (Wine's `ntdll-win7-system-properties-comctl32`).
  - In a ReactOS session, ReactOS's own accessories and games (Calculator, Paint, WordPad, Solitaire and others) are installed into `C:\reactos\apps`. The components taken from Microsoft media (Jet, `gm.dls`, Internet Explorer 6, Windows Media Player) do not exist for ReactOS, so they are not installed ([reactos.md](../reactos.md)).
- Time zone: when the time zone chosen in Date and Time Properties gives the same time as the current Linux one (for example `Etc/UTC` and `UTC`), `session/settings.c` does not change the Linux setting (from LunaticOS).
- Keyboard layout: in XP and Windows 7 sessions, a thread of the proxy watches the registry key of the input language and starts `session/keyboard.c` (this replaces the former `keyboard-watch.exe` and saves about 14 MB of memory).

### Support by shell

"○" means supported and "×" means not supported.

| Feature | XP | ReactOS and Windows 7 |
|---|---|---|
| Mounting USB memory sticks and disc images, drive letters, eject | ○ | ○ (note 1) |
| Logon, logoff, shutdown and message box sounds | ○ | note 2 |
| "マウント" (Mount) for disc images, "開く" (Open) for .desktop | ○ | ○ (`session/shell-verbs.c`) |
| Linux commands from "ファイル名を指定して実行" (Run) | ○ | ○ (`session/shell-verbs.c`) |
| Printers (CUPS) | ○ | ○ (note 3) |
| Network drives, My Network Places, sharing, permission mapping | ○ | × (note 4) |
| User accounts (Linux accounts) | ○ | note 5 |
| Screen saver, lock screen | ○ (X11) | ○ (note 6) |
| Administrator password screen | ○ (X11) | ○ (note 7) |
| XP icons and names for file types | ○ | × |

- Note 1: through Wine's mountmgr.sys. Encrypted USB memory sticks, the connect sound and balloon, and AutoPlay are XP only.
- Note 2: Windows 7 is ○ (Windows 7's startup sound and scheme). ReactOS is × (X bell).
- Note 3: Wine's winspool. The screens are those of each shell.
- Note 4: these features use XP DLLs and providers installed into the XP prefix. Windows 2000 is ○ for network drives, My Network Places and sharing.
- Note 5: Windows 7 is ○ (Windows 7's "ユーザー アカウント" (User Accounts)). ReactOS is ×.
- Note 6: X11. Lock screen and screen saver with each shell's look.
- Note 7: X11. ReactOS and Windows 7 looks.
