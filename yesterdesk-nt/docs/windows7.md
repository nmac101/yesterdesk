# The Windows 7 shell (experimental)

This session runs the `explorer.exe` of Windows 7 SP1 (x64) and the DLLs around it in place of the XP shell.

- The appearance is "Windows 7 ベーシック" (Windows 7 Basic: the Aero theme drawn without desktop composition) or "Windows クラシック" (Windows Classic).
- Aero effects such as translucent glass do not exist yet.
- The session runs on the same Wine, the same bridge (window manager, proxy windows, tray) and the same supervisor as the XP shell.

Abbreviations used in this file: prefix = Wine prefix, DC = device context, MUI = Multilingual User Interface resource files.

```sh
scripts/setup.sh --shell win7 --media /path/to/Windows7SP1x64.iso
```

Select the session "**Windows 7 Shell (Wine, X11)**" on the login screen. If the XP and ReactOS shells are also installed, their sessions are listed alongside it. With `--greeter`, the LightDM login screen becomes the Windows 7 logon screen, and you go straight into the Windows 7 shell.

> [!WARNING]
> This is a prototype that is newer than the XP shell and has been verified over a narrower range. Read "Limitations" below before you try it.
> Provide the Windows 7 ISO yourself. Handle Microsoft's files according to the Microsoft license terms.

## Themes (Basic and Classic)

The default is Windows 7 Basic. `scripts/setup.sh --shell win7 --theme classic` switches to the "Windows クラシック" (Windows Classic) theme of Windows 7. After installation, use `.local/bin/w4w win7 theme .local/prefix-win7 classic` instead; use `basic` to switch back. When you run the command inside a session, the change applies immediately (only the way bold text is drawn changes from the next logon).

- Classic matches the values of a real Windows 7 machine, without visual styles (`win7-classic` in `prefix/theme-settings.c`):
  - frame 1 (no padding), scroll bar 16, caption and menu 18, small caption 12x15
  - fonts from classic.theme (strings 2037 to 2042 of themeui.dll): MS UI Gothic 9 pt for Japanese, Tahoma 8 pt for English; the caption is bold
  - no wallpaper (background 58 110 165)
  - link color (HotTrackingColor) 0 0 128
  - the other colors are those of Wine's Classic (Windows Standard), which are the same as on Windows 7
- In Classic, the DirectUI of folder windows uses `System32\shellstyle.dll`. This file is a separate one for Classic, different from the one of Aero in `Themes\Aero\Shell\NormalColor`. Without it the window stays empty, so the extraction (`EXTRACT_VERSION` 27) and the prefix put it in place.
- Start button: as on a real machine, explorer gets the picture from a layered Button with WM_PRINTCLIENT and shows it with UpdateLayeredWindowIndirect without alpha (Wine patch `win32u-comctl32-win7-classic-start-button`). The dotted focus line is XORed with the DC's text and background colors (`user32-external-xp-message-boxes`).
- Bold MS UI Gothic (captions, Start button) is drawn, as on Windows, by thickening the embedded bitmap by 1 px. For this reason, Classic sets Wine's `AntialiasFakeBoldOrItalic` to `N` (switching back to Basic removes the value).
- The symbols of the window close, minimize and maximize buttons, and the arrows of "すべてのプログラム" (All Programs) and shut down in the Start menu, are Marlett.
  - Windows' Marlett shapes the glyphs for each size by hinting. Wine's Marlett has no hinting, and its arrow is a × mark.
  - So the extraction (`EXTRACT_VERSION` 28) takes `marlett.ttf` from the installation media, and the prefix puts it in `Fonts`.
  - Windows 7 does not smooth Marlett even with ClearType, so the Wine of the Windows 7 shell does the same (`win32u-win7-marlett-mono`).
- The shut down button (a split button) is drawn at the Windows 7 size of an unthemed button (5 px horizontally and 7 px vertically around the text and margins; the split part is 1 px wider than its symbol) (`comctl32-win7-classic-buttons`).

## Cursors and logon screen

### Cursors

- `greeter/cursors.c` (`.local/bridge/cursor-theme --win7`) turns the `.cur` and `.ani` files of the Windows 7 Aero scheme into the X cursor theme `yesterdesk-nt-win7`. The scheme is the default assignment in the manifest of the shell-cursors component.
- The image shadows are the ones contained in the Windows 7 files.
- The wait cursor (`aero_busy.ani`) and the working-in-background cursor (`aero_working.ani`) are animated.
- Both Wine applications and Linux applications use the cursors of this theme.

### Pointer schemes

- "ポインター" (Pointers) in "マウスのプロパティ" (Mouse Properties) lists the same 12 schemes as Windows 7: "Windows Aero" and its large sizes, "Windows スタンダード" (Windows Standard), "Windows 黒" (Windows Black), "Windows 反転色" (Windows Inverted) and "拡大ポインター" (Magnified). `w4w win7 stage` installs the files and the list (the names come through Wine's `kernelbase-indirect-string-environment`).
- The selected scheme (including a scheme that a theme chooses) becomes the system cursors of Wine applications (`user32-win7-pointer-scheme`). While the scheme remains Aero, the X theme above is used.
- Running programs change immediately, as on Windows 7 (`user32-win7-pointer-scheme`).
- **Known limitation**: the root window and Linux applications keep the Aero theme.

### Logon screen

`greeter/win7-greeter.c` draws the Windows 7 LogonUI screen (`greeter/w7logon.c`). It is a LightDM greeter; `bridge-wm/build.sh` builds it and `greeter/install.sh --win7` installs it as `/usr/local/libexec/yesterdesk-nt-win7-greeter`.

- These come from files on the installation media: the background (imageres.dll; the one closest to the screen's aspect ratio), the user picture and its frame, the password field and arrow button, the bottom buttons and text (authui.dll and its MUI, Meiryo), and the edition name (basebrd.dll).
- Sizes and positions come from the authui layout files (UIFILE) and from measurements on a real Windows 7 SP1 machine (1024x768 and 1280x800).
- The screen has the wrong-password message, the shut down button, and the ▲ menu beside it (Restart; Sleep and Hibernate if possible; Shut down).
- The user picture is the one set in LightDM (AccountsService), or Windows 7's default `user.bmp`.

Multiple users:

- As on Windows 7, the screen first shows the user list (pictures in small frames with names, ordered by name, in one centered row). It then shows a "ユーザーの切り替え" (Switch User) button below the selected user's picture and password field.
- You select a user with a click or with the arrow keys and Enter. "ユーザーの切り替え" (Switch User), Esc and Alt+W return to the list.
- The frame images (authui.dll), spacing, positions and button sizes were measured on a real machine (1280x800, 2 and 4 users, long names).
- With more than 5 users (for example 4 on a narrow screen), the list splits into rows, and it scrolls from the 4th row (wheel, scroll bar, arrow keys). This was measured at 1280x800, 1024x768 and 800x600 with 15 and 27 users.
- Names that do not fit are cut off with "...".

After logon and at the end of the session (`greeter/w7-splash.c`):

- The screen shows "ようこそ" (Welcome) until the shell is running, "ログオフしています..." (Logging off...) during log off, and "シャットダウンしています..." (Shutting down...) for shut down and restart, together with a spinning indicator on the background of the logon screen.
- The text comes from the MUI of winlogon.exe and wininit.exe. The spinning indicator is BITMAP 5000 to 5004 of imageres.dll (18 frames). The arrangement comes from the authui layout (status display) and from measurements on a real machine.
- The splash uses the original files in the prefix source (the output of `w4w extract-win7`), so it appears even without `--greeter`. You can turn it off with `welcome_screen` in session.json.

### Administrator password

When Linux asks for an administrator password (polkit; for example when a settings screen changes Linux settings), the polkit agent of the X11 session (`session/polkit-agent.c`) asks for it in the form of the Windows 7 User Account Control credential screen (`greeter/permission-w7.c`).

- Like the secure desktop, the agent dims the screen (brightness 80/255).
- The dialog shows a Basic frame, a shield banner, the program and operation, the polkit message, the tile of the selected user (picture and frame, name, password field), and "はい" (Yes) and "いいえ" (No).
- The backgrounds of the frame, buttons and tile come from aero.msstyles (`greeter/aero.c` reads format 4). The shield, error and program icons come from imageres.dll. The picture frame comes from authui.dll. The text is Meiryo or Segoe UI.
- Positions and sizes were measured on a real machine (with the setting that asks administrators for credentials, shown with `ConsentPromptBehaviorAdmin` 1).
- When the password is wrong, the dialog grows taller by the height of the error and stays centered on the screen, as on Windows 7.
- The wording is yesterdesk-nt's own (the same as on the XP screen), and there is no "詳細を表示する" (Show details).
- The user picture is the one of the Linux account (AccountsService), or Windows 7's default `user.bmp`.
- This screen holds the keyboard and pointer (the same as on XP).

### Lock screen and screen saver

- The lock screen (Win+L, "ロック" (Lock) in the Start menu, and before suspend) is the Windows 7 Win+L screen (`greeter/shell-lock.c`; see the section on the screen saver and lock screen in [architecture/session.md](architecture/session.md)).
- The screen saver is the Windows 7 one selected in "スクリーン セーバーの設定" (Screen Saver Settings) of Personalization (Bubbles, Mystify, Ribbons, Blank, Photos, 3D Text). The session starts it with `/s`, as with XP.
- With "再開時にログオン画面に戻る" (On resume, display logon screen), the session shows the lock screen behind the screen saver, so it appears when the screen saver ends.

## Limitations

- There are no Aero effects (glass, live thumbnails, Aero Peek), because there is no desktop composition (DWM, Desktop Window Manager).
- Classic bold text (MS UI Gothic): on Windows, some of the pixels thickened by 1 px turn gray (the intensity is determined per column of the glyph, but the rule is not yet known). In yesterdesk-nt these pixels stay black, so a few pixels differ, for example in the names on active task buttons.
- There is no AutoPlay (the dialog when you insert a CD or USB stick).
  - The reason is that the Windows 7 dialog is a DirectUI window, and it cannot be shown using Windows' own dialog template as on XP.
  - Windows 7 does not run autorun.inf directly, so the project has not made an AutoRun-only form like Windows 2000 either.
  - AutoPlay is a candidate for the future.
- In Snipping Tool, pressing the "名前を付けて保存" (Save As) button can leave a pen dot on the canvas below the button (the dot is not included in the saved file).
- The "コンピューターの簡単操作" (Ease of Access) button of the LightDM logon screen (`--greeter`) does nothing. Yesterdesk's own login screen runs the real LogonUI.exe, where it works ([LOGIN-SCREEN.md](../../yesterdesk-shared/login/LOGIN-SCREEN.md)). The input language button at the top left does not exist.
- What has been verified is the Japanese Windows 7 Professional SP1 (x64).
  - The English version was verified by replacing the ja-JP MUI of the extracted files with the en-US MUI from Microsoft's English language pack (KB2483139): logon screen, "ようこそ" (Welcome) and "ログオフしています" (Logging off), Start menu, folder windows, file dialogs.
  - The font is Segoe UI and the locale is `en_US.UTF-8`.
  - English installation media itself has not been tried yet.
- Networking consists of "ネットワーク接続" (Network Connections), "ネットワークと共有センター" (Network and Sharing Center) and the notification area icon (mentioned above).
  - Not yet available: network location (the wizard of the "パブリック ネットワーク" (Public network) link is a Windows 7 Aero wizard, and Wine's comctl32 does not have that form, so it does not open), whether there is a connection in a connection's "状態" (Status), "無効にする" (Disable), "診断する" (Diagnose), and HomeGroup.
  - When, for example, the cable is unplugged, the notification area icon (red ×) and the flyout ("接続されていません" (Not connected)) change within a few seconds. A Sharing Center opened while disconnected also shows "現在どのネットワークにも接続していません" (You are currently not connected to any networks), as Windows 7 does.
  - A Sharing Center that stays open also refreshes within a few seconds. The Windows 7 Sharing Center receives events from the netprofm and netman services, but the prefix has no such services. So netprofm, when it finds a change, triggers the same refresh as F5 (Wine's `netprofm-win7-private-list-manager`).
  - Help and Support cannot be used.
- Personalization ("個人設定" (Personalize) in the desktop's right-click menu):
  - The theme list (Aero, Basic and high contrast, country themes), the background pictures and applying themes (visual style, background slide show, sounds) work as on Windows 7 and persist across logins. Aero themes look like Windows 7 Basic, because there is no composition. Relevant Wine patches: `combase-rpcss-cross-process-calls-one-surrogate`, `user32-wallpaper-pictures`, `uxtheme-v4-documentation`, `dwmapi-win7-theme-apply`.
  - The applied theme stays selected after you reopen Personalization and after you log in again. Personalization compares the current metrics, fonts and colors byte by byte with those of the theme. This relies on Wine's `win32u-uxtheme-win7-metrics-as-given` and on the transparency license value `Microsoft-Windows-DesktopWindowManager-Core-TransparencyAllowed` that `w4w win7 stage` adds (0 on Starter and Home Basic).
  - "サウンド" (Sounds) and "マウス ポインターの変更" (Change mouse pointers) open the Sound and Mouse dialogs on the corresponding tab (`shell32-win7-cp-item-commands`).
  - "デスクトップ アイコンの変更" (Change desktop icons) is Windows 7's "デスクトップ アイコンの設定" (Desktop Icon Settings) (`shell32-win7-desktop-icons`; "アイコンの変更" (Change Icon) is `shell32-win7-pick-icon`; the arrangement is `comctl32-listview-early-positions`). Toggling which icons are shown and changing icons write the same values as the reference machine, and the desktop changes immediately.
  - "スクリーン セーバー" (Screen Saver) is Windows 7's "スクリーン セーバーの設定" (Screen Saver Settings). The list, preview, settings, wait time and "再開時にログオン画面に戻る" (On resume, display logon screen) are saved as on Windows 7 (Wine's `win32u-screen-saver-secure`, `winex11-external-screen-saver-setting`, `winex11-external-child-of-other-process`, `comctl32-win7-sheet-button-pressed`; `w4w win7 stage` places the `.scr` files).
  - The screen saver, running in another process, puts its own window into the preview window, and "ブランク" (Blank) also shows black as on Windows 7 (`win32u-win7-other-process-children`).
- Windows 7 games (Solitaire and others):
  - The games open their sound effects (.wma) through the Windows Media reader (wmvcore). So Wine must be built with GStreamer, and plugins that read ASF and WMA must be present (`scripts/setup.sh` installs them, and `wine/build.sh` stops if GStreamer is missing).
  - Card games such as Solitaire, Mahjong Titans and Minesweeper draw with Direct3D into a child window inside the window. So Wine must be built with XComposite (likewise, `scripts/setup.sh` installs it, and `wine/build.sh` stops if it is missing).
- "スリープ" (Sleep) and "休止状態" (Hibernate) in the Start menu do nothing ("ロック" (Lock) shows the lock screen).
- "検索結果の続きを表示" (See more results) in the Start menu search opens nothing. Searching indexed locations needs the Windows Search service. The same happens on a Windows 7 with the service stopped.
- Opening `search-ms:` with a search term in a new window crashes the shell (w7-explorer).
  - After the navigation, the search term that explorerframe puts into the search box is empty (on Windows 7 it is the search term), and the crash happens where it is compared with the empty search box.
  - The cause of the empty term has not been identified.
  - These work: `search-ms:` without a search term, the search box of folder windows, and `search-ms:` typed into the address bar (the search box stays empty, as on Windows 7).
- Wine runs the user as an administrator, so applications that show in their title whether they run as administrator (such as "[Administrator]" in Notepad++) show that. This is the same for any Wine prefix that reports Windows Vista or later; the Windows 7 DLLs do not cause it.

## Parts of this document

- [windows7/files.md](windows7/files.md): The files of Windows 7 that are used. What is taken from the disc image and why.
- [windows7/prefix.md](windows7/prefix.md): The Wine prefix of Windows 7. What `w4w win7` prepares: files, registry, components.
- [windows7/session.md](windows7/session.md): The session of Windows 7. How the shell starts and what differs from XP.
