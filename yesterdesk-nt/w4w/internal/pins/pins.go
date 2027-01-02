// Package pins is `w4w pins`:
// the left column of XP's Start menu.
//
//	w4w pins PREFIX [--wine WINE]
package pins

import (
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"time"
	"unicode/utf8"

	"yesterdesk-nt/w4w/internal/argparse"
	"yesterdesk-nt/w4w/internal/exit"
	"yesterdesk-nt/w4w/internal/pyjson"
	"yesterdesk-nt/w4w/internal/pypath"
	"yesterdesk-nt/w4w/internal/pyshutil"
	"yesterdesk-nt/w4w/internal/pystr"
	"yesterdesk-nt/w4w/internal/shellprefix"
	"yesterdesk-nt/w4w/internal/textenc"
	"yesterdesk-nt/w4w/internal/winerun"
	"yesterdesk-nt/w4w/internal/xputil"
)

const description = `Fill the left column of XP's Start menu.

On XP the top of the left column holds "Internet" and "E-mail": the Start
Menu Internet Applications registered under Software\Clients\StartMenuInternet
and Software\Clients\Mail (https://learn.microsoft.com/windows/win32/shell/start-menu-reg).
They are registered here as the Linux desktop's web browser (xdg-settings) and
mailto handler (xdg-mime), started through linux-launch.exe with their own
icons. Without a Linux browser "Internet" is XP's Internet Explorer; without a
mail program there is no "E-mail". Below them, as on
XP, come the most used programs, XP's own list. To pin programs of your own, list desktop file IDs in pins.txt
(one per line, at the project root). The Start menu keeps the height of its
right column, which has XP's full set of items.
Run with the session stopped.
`

// root is the script's ROOT: the checkout's xp-explorer folder.
func root() string { return filepath.Join(winerun.Root(), "xp-explorer") }

const (
	programs = `C:\ProgramData\Microsoft\Windows\Start Menu\Programs`
	state    = `C:\xp\linux-apps`
	launch   = state + `\linux-launch.exe`
	// Where startmenu.exe recent kept the programs it pinned in place of XP's
	// most used programs, which XP Explorer left empty before version 57 of
	// w4w extras.
	recent = `HKEY_CURRENT_USER\Software\XP Explorer\Recent`
	icons  = `C:\xp\linux-apps\icons`
	// Our stand-in (helpers/iexplore.c), which opens the Linux browser, for web
	// links and the Start menu's Internet item.
	iexplore = `C:\xp\bin\iexplore.exe`
	// The real Internet Explorer 6, for the icon of that name on the desktop.
	realIE = `C:\Program Files\Internet Explorer\iexplore.exe`
	// XP's E-mail item, and the value of Clients\Mail that tells that it was unpinned here for
	// want of a mail program: with one it comes back, unless the user took it away.
	email  = `shell:::{2559a1f5-21d7-11d4-bdaf-00c04f60b9f0}`
	noMail = "YesterdeskNtUnpinned"
)

var (
	browsers = []string{"firefox.desktop", "chromium.desktop", "google-chrome.desktop", "org.kde.falkon.desktop"}
	mailers  = []string{"org.mozilla.Thunderbird.desktop", "thunderbird.desktop", "org.kde.kmail2.desktop",
		"org.gnome.Evolution.desktop", "geary.desktop"}
)

func must(err error) { xputil.Must(err) }

func xdgDefault(env []string, args ...string) string {
	var b strings.Builder
	o := winerun.Opts{Env: env, Timeout: 10 * time.Second, Stdout: &b, Stderr: winerun.Discard}
	if _, err := winerun.Run(o, args...); err != nil {
		return "" // OSError, SubprocessError (TimeoutExpired)
	}
	return pystr.Strip(decode(b.String()))
}

// decode is text=True's strict UTF-8 decoding, universal newlines.
func decode(s string) string {
	if !utf8.ValidString(s) {
		panic(&textenc.DecodeError{Codec: "utf-8", End: 1, Reason: "invalid utf-8"})
	}
	return textenc.Universal(s)
}

func contains(links *pyjson.Object, id string) bool {
	_, ok := links.Get(id)
	return ok
}

func pick(links *pyjson.Object, preferred string, fallbacks []string) string {
	for _, i := range append([]string{preferred}, fallbacks...) {
		if i != "" && contains(links, i) {
			return i
		}
	}
	return ""
}

func pinned() []string {
	path := filepath.Join(root(), "pins.txt")
	if !pyshutil.IsFile(path) {
		return nil
	}
	text, err := xputil.ReadText(path)
	must(err)
	var out []string
	for _, line := range pystr.SplitLines(text) {
		if pystr.Strip(line) != "" && !strings.HasPrefix(line, "#") {
			out = append(out, pystr.Strip(line))
		}
	}
	return out
}

func entry(links *pyjson.Object, id string) *pyjson.Object {
	v, ok := links.Get(id)
	if !ok {
		panic(fmt.Errorf("KeyError: %s", pystr.Repr(id)))
	}
	o, ok := v.(*pyjson.Object)
	if !ok {
		panic(fmt.Errorf("TypeError: the entry of %s is not an object", pystr.Repr(id)))
	}
	return o
}

func field(o *pyjson.Object, key string) string {
	v, ok := o.Get(key)
	if !ok {
		panic(fmt.Errorf("KeyError: %s", pystr.Repr(key)))
	}
	s, ok := v.(string)
	if !ok {
		panic(fmt.Errorf("TypeError: %s is not a string", pystr.Repr(key)))
	}
	return s
}

// windowsStem is PureWindowsPath(LINK).stem.
func windowsStem(link string) string {
	name := link
	if i := strings.LastIndexAny(name, `\/`); i >= 0 {
		name = name[i+1:]
	} else if len(name) >= 2 && name[1] == ':' {
		name = name[2:]
	}
	if i := strings.LastIndex(name, "."); 0 < i && i < len(name)-1 {
		return name[:i]
	}
	return name
}

func nameOf(e *pyjson.Object, fileID string) string {
	if e != nil && e.Len() > 0 {
		return windowsStem(field(e, "link"))
	}
	return fileID
}

// linuxClient is the name and the icon of the Linux program FILEID.
func linuxClient(links *pyjson.Object, fileID string) (string, string) {
	return strings.ReplaceAll(nameOf(entry(links, fileID), fileID), `"`, ""), icons + `\` + fileID + ".ico,0"
}

// clientKeys are the registry lines of one Start Menu Internet Application.
func clientKeys(root, key, name, icon, command string) []string {
	base := "[" + root + `\` + key + "]"
	command = strings.ReplaceAll(strings.ReplaceAll(command, `\`, `\\`), `"`, `\"`)
	return []string{base, `@="` + name + `"`, `"LocalizedString"="` + name + `"`, "",
		"[" + root + `\` + key + `\DefaultIcon]`, `@="` + strings.ReplaceAll(icon, `\`, `\\`) + `"`, "",
		"[" + root + `\` + key + `\shell\open\command]`, `@="` + command + `"`, "",
		// Set Program Access and Computer Defaults: the icons are shown.
		"[" + root + `\` + key + `\InstallInfo]`, `"IconsVisible"=dword:00000001`, ""}
}

func contains2(list []string, s string) bool {
	for _, x := range list {
		if x == s {
			return true
		}
	}
	return false
}

func registerClients(base []string, prefix, wine string, links *pyjson.Object) (string, string) {
	browser := pick(links, xdgDefault(base, "xdg-settings", "get", "default-web-browser"), browsers)
	mailer := pick(links, xdgDefault(base, "xdg-mime", "query", "default", "x-scheme-handler/mailto"), mailers)
	lines := []string{"Windows Registry Editor Version 5.00", ""}
	clients := `HKEY_LOCAL_MACHINE\Software\Clients`
	_, err := os.Stat(filepath.Join(prefix, "drive_c/xp/ie/iexplore.exe"))
	hasIE := err == nil
	// Start over: earlier registrations (Wine's winebrowser.exe among them).
	lines = append(lines, "[-"+clients+`\StartMenuInternet]`, "", "[-"+clients+`\Mail]`, "")
	// XP's explorer realigns the Internet item with the program that opens
	// http links. Both are our stand-in (also named iexplore.exe), which opens
	// the Linux browser, or without one the real Internet Explorer.
	internet, name, icon := "", "Internet Explorer", realIE+",0"
	if browser != "" {
		internet = iexplore
		name, icon = linuxClient(links, browser)
	} else if hasIE {
		internet = realIE
	}
	if internet != "" {
		lines = append(lines, "["+clients+`\StartMenuInternet]`, `@="IEXPLORE.EXE"`, "")
		lines = append(lines, clientKeys(clients+`\StartMenuInternet`, "IEXPLORE.EXE", name, icon, `"`+internet+`"`)...)
		for _, protocol := range []string{"http", "https", "ftp"} {
			lines = append(lines, `[HKEY_CLASSES_ROOT\`+protocol+`\shell\open\command]`,
				`@="\"`+strings.ReplaceAll(internet, `\`, `\\`)+`\" \"%1\""`, "")
		}
	}
	// The Internet Explorer icon on the desktop: the real one where XP's is installed.
	desktop := internet
	if hasIE {
		desktop = realIE
	}
	if desktop != "" {
		lines = append(lines, `[HKEY_CLASSES_ROOT\CLSID\{871C5380-42A0-1069-A2EA-08002B30309D}\shell\OpenHomePage\command]`,
			`@="\"`+strings.ReplaceAll(desktop, `\`, `\\`)+`\""`, "")
	}
	if mailer != "" {
		key := strings.TrimSuffix(mailer, ".desktop")
		lines = append(lines, "["+clients+`\Mail]`, `@="`+key+`"`, "")
		// A mail client opens its inbox; a browser handling mailto opens a new message.
		// Through the mailer's own launcher, so that it is not also counted as
		// a most used program.
		e := entry(links, mailer)
		program := launch
		if v, ok := e.Get("launcher"); ok && truthy(v) {
			program = state + `\apps\` + fmt.Sprint(v)
		}
		var command string
		if contains2(mailers, mailer) || mailer != browser {
			command = `"` + program + `" ` + field(e, "arguments")
		} else {
			command = `"` + launch + `" xdg-open mailto:`
		}
		name, icon := linuxClient(links, mailer)
		lines = append(lines, clientKeys(clients+`\Mail`, key, name, icon, command)...)
	} else {
		// Empty, not absent: an update of Wine's would name its own here.
		lines = append(lines, "["+clients+`\Mail]`, `@=""`, `"`+noMail+`"="1"`, "")
	}
	// XP's full right column. StartMenuInit: XP's first logon would clear the
	// usage data and the pins.
	advanced := `HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced`
	lines = append(lines, "["+advanced+"]", `"Start_ShowNetPlaces"=dword:00000001`,
		`"StartMenuInit"=dword:00000002`, "")
	// The user's choice wins over the machine's on XP: leave none behind.
	lines = append(lines, `[-HKEY_CURRENT_USER\Software\Clients\StartMenuInternet]`, "",
		`[-HKEY_CURRENT_USER\Software\Clients\Mail]`, "")
	env := winerun.Env(base, "WINEPREFIX="+prefix, "WINEDEBUG=-all")
	// The 32-bit view, which XP Explorer reads.
	xputil.Regedit(wine, env, "clients.reg", nil, strings.Join(lines, "\r\n")+"\r\n")
	return browser, mailer
}

func truthy(v any) bool {
	switch x := v.(type) {
	case nil:
		return false
	case string:
		return x != ""
	case bool:
		return x
	}
	return true
}

func or(s, def string) string {
	if s == "" {
		return def
	}
	return s
}

// Run is main() with BASE as os.environ (nil: this process's).
func Run(args []string, base []string) int {
	if base == nil {
		base = os.Environ()
	}
	parser := argparse.New("w4w pins", description)
	parser.Positional("prefix", argparse.Arg{})
	wineDefault := "wine"
	if w, ok := winerun.Getenv(base, "WINE"); ok {
		wineDefault = w
	}
	parser.Option(argparse.Arg{Default: wineDefault}, "--wine")
	ns, failure := parser.Parse(args)
	if failure != nil {
		return failure.Code
	}
	wine := ns.String("wine")
	prefix, err := pypath.ResolveStrict(ns.String("prefix"))
	if err != nil {
		return exit.Report("w4w pins", err)
	}
	var links *pyjson.Object
	if o, err := pyjson.LoadObject(filepath.Join(prefix, "drive_c/xp/linux-apps/state.json")); err == nil {
		if v, ok := o.Get("links"); ok {
			links, _ = v.(*pyjson.Object)
			if links == nil {
				panic(fmt.Errorf("TypeError: links is not an object"))
			}
		}
	}
	if links == nil {
		return exit.Report("", exit.Fail("Run .local/bridge/linux-apps first"))
	}
	unpinned := shellprefix.RegistryValues(filepath.Join(prefix, "system.reg"), `Software\\Clients\\Mail`)[noMail] != ""
	browser, mailer := registerClients(base, prefix, wine, links)
	fmt.Printf("Internet: %s, E-mail: %s\n", or(browser, "none"), or(mailer, "none"))
	env := winerun.Env(base, "WINEPREFIX="+prefix, "WINEDEBUG=-all")
	if mailer == "" && !unpinned {
		xputil.Run(env, false, 0, wine, `C:\xp\bin\startmenu.exe`, "unpin", email)
	} else if mailer != "" && unpinned {
		xputil.Run(env, false, 0, wine, `C:\xp\bin\startmenu.exe`, "pin", email)
	}
	out, _, _ := xputil.Capture(env, 0, nil, false, wine, `C:\xp\bin\startmenu.exe`, "list")
	current := pystr.Lower(out)
	var own []string
	for _, i := range pinned() {
		if contains(links, i) {
			own = append(own, programs+`\`+field(entry(links, i), "link"))
		}
	}
	// What startmenu.exe recent pinned goes, unless pins.txt lists it.
	old, stood := recentPins(env, wine)
	var stale []string
	for _, p := range old {
		if strings.Contains(current, pystr.Lower(p)) && !containsFold(own, p) && !containsFold(stale, p) {
			stale = append(stale, p)
		}
	}
	if stale != nil {
		xputil.Run(env, false, 0, append([]string{wine, `C:\xp\bin\startmenu.exe`, "unpin"}, stale...)...)
	}
	// XP's own Internet and E-mail items stay first; the others follow them.
	var missing []string
	for _, p := range own {
		if !strings.Contains(current, pystr.Lower(p)) {
			missing = append(missing, p)
		}
	}
	if missing != nil {
		xputil.Run(env, false, 0, append([]string{wine, `C:\xp\bin\startmenu.exe`, "pin"}, missing...)...)
	}
	if stood {
		// Its settings, and the room it left for XP's list (none).
		advanced := `HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced`
		xputil.Regedit(wine, env, "recent.reg", nil, "Windows Registry Editor Version 5.00\r\n\r\n[-"+recent+
			"]\r\n\r\n["+advanced+"]\r\n\"Start_MinMFU\"=-\r\n\r\n")
	}
	return 0
}

func containsFold(list []string, s string) bool {
	for _, x := range list {
		if strings.EqualFold(x, s) {
			return true
		}
	}
	return false
}

// recentPins is what startmenu.exe recent pinned (its Pins list), and
// whether it ran in this prefix. From regedit's export: reg query writes
// the console's code page.
func recentPins(env []string, wine string) ([]string, bool) {
	// Not in a new prefix: regedit would show an error there and wait for its OK.
	if !hasKey(env, wine, recent) {
		return nil, false
	}
	temp, err := os.MkdirTemp("", "tmp")
	must(err)
	defer os.RemoveAll(temp)
	export := filepath.Join(temp, "recent.reg")
	xputil.Run(env, false, 0, wine, `C:\windows\syswow64\regedit.exe`, "/E", winerun.WindowsPath(export), recent)
	data, err := os.ReadFile(export)
	if err != nil {
		return nil, false
	}
	text := strings.TrimPrefix(textenc.UTF16LEReplace(data), "\ufeff")
	if !strings.Contains(text, "["+recent+"]") {
		return nil, false
	}
	var pins []string
	if _, after, ok := strings.Cut(text, `"Pins"=hex(7):`); ok {
		var hex strings.Builder
		for _, line := range pystr.SplitLines(after) {
			line = pystr.Strip(line)
			hex.WriteString(strings.TrimSuffix(line, `\`))
			if !strings.HasSuffix(line, `\`) {
				break
			}
		}
		var raw []byte
		for _, h := range strings.Split(hex.String(), ",") {
			var b byte
			if _, err := fmt.Sscanf(h, "%02x", &b); err == nil {
				raw = append(raw, b)
			}
		}
		for _, p := range strings.Split(textenc.UTF16LEReplace(raw), "\x00") {
			if p != "" {
				pins = append(pins, p)
			}
		}
	}
	return pins, true
}

// hasKey is whether the key KEY of HKEY_CURRENT_USER is there.
func hasKey(env []string, wine, key string) bool {
	status, err := winerun.Run(winerun.Opts{Env: env, Stdout: winerun.Discard, Stderr: winerun.Discard}, wine,
		"reg", "query", strings.Replace(key, "HKEY_CURRENT_USER", "HKCU", 1))
	return err == nil && status == 0
}

// Main runs `w4w pins ARGS...` and returns the exit status.
func Main(args []string) int { return Run(args, nil) }
