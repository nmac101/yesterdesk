package shellprefix

import (
	"bytes"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"time"

	"yesterdesk-nt/w4w/internal/winerun"
)

// Updating is what .update-timestamp has while UpdateWine works. Wine reads
// any text that starts with "disable" as "never update this prefix by
// yourself", so no Wine program starts a second update; and it is no time,
// so an update that was cut off is not taken for a finished one.
const Updating = "disable:w4w-update"

// WineInf is the wine.inf of WINE (the program, or its name in $PATH),
// whose time a prefix records.
func WineInf(wine string) string {
	path := wine
	if found, ok := Which(wine); ok {
		path = found
	}
	if resolved, err := filepath.EvalSymlinks(path); err == nil {
		path = resolved
	}
	return filepath.Join(filepath.Dir(filepath.Dir(path)), "share/wine/wine.inf")
}

// infTime is the time of wine.inf as Wine writes it to .update-timestamp.
func infTime(wine string) (string, bool) {
	info, err := os.Stat(WineInf(wine))
	if err != nil || !info.Mode().IsRegular() {
		return "", false
	}
	return strconv.FormatInt(info.ModTime().Unix(), 10), true
}

// WineOutdated tells whether PREFIX needs UpdateWine: it was last updated
// from another wine.inf than WINE's, which is when Wine's next program would
// update it by itself, or an UpdateWine did not get to its end. A prefix
// whose updates the user disabled is not.
func WineOutdated(prefix, wine string) bool {
	time, ok := infTime(wine)
	if !ok {
		return false
	}
	data, err := os.ReadFile(filepath.Join(prefix, ".update-timestamp"))
	if err != nil {
		return true
	}
	text := strings.TrimSpace(string(data))
	if strings.HasPrefix(text, "disable") {
		return text == Updating
	}
	return text != time
}

// HoldWineUpdate keeps Wine from updating an outdated PREFIX by itself until
// a later UpdateWine does it: .update-timestamp says Updating, as during the
// update. For work that has its own place for the update (XP's additions
// register XP's DLLs first, and Wine's registrations have to come after them).
func HoldWineUpdate(prefix, wine string) error {
	if !WineOutdated(prefix, wine) {
		return nil
	}
	return os.WriteFile(filepath.Join(prefix, ".update-timestamp"), []byte(Updating+"\n"), 0o666)
}

// UpdateWine brings PREFIX up to date with WINE, once. RUN runs wine with
// the arguments it is given and returns when that has ended; an error (or a
// panic) leaves the update as not done.
//
// Wine by itself updates twice here: its first program in a prefix runs
// `wineboot --init`, which updates an outdated prefix, and `wineboot -u`
// then does all of it again. It also writes the time before the update, so
// one that the power cut off looks finished. So .update-timestamp says
// Updating while `wineboot -u` works, and gets the time only afterwards.
//
// A prefix that does not exist yet cannot do this: only that first
// `wineboot --init` can load Wine's DLLs before they are in the prefix. It
// is the update there, and `wineboot` without -u follows it.
func UpdateWine(prefix, wine string, run func(args ...string) error) error {
	dropWineTools(prefix)
	if !IsFile(filepath.Join(prefix, "system.reg")) {
		return run("wineboot")
	}
	stamp, ok := infTime(wine)
	if !ok {
		// A Wine without an installed wine.inf (a build tree): its own record.
		return run("wineboot", "-u")
	}
	file := filepath.Join(prefix, ".update-timestamp")
	after := stamp + "\n"
	if old, err := os.ReadFile(file); err == nil && strings.HasPrefix(string(old), "disable") &&
		strings.TrimSpace(string(old)) != Updating {
		after = string(old) // the user's own "disable" stays
	}
	if err := os.WriteFile(file, []byte(Updating+"\n"), 0o666); err != nil {
		return err
	}
	stopServer(prefix, wine)
	before, _ := os.ReadFile(filepath.Join(prefix, "system.reg"))
	err := run("wineboot", "-u")
	stopServer(prefix, wine)
	if err := noteWrites(prefix, before); err != nil {
		return err
	}
	if err != nil {
		return err
	}
	temp := file + ".tmp"
	if err := os.WriteFile(temp, []byte(after), 0o666); err != nil {
		return err
	}
	return os.Rename(temp, file)
}

// WineWrote is the file of a template with the registry values that Wine's updates wrote,
// for shared.restore: a Wine update writes Wine's registrations over those of the shell.
const WineWrote = ".yesterdesk-nt/wine-wrote.reg"

// stopServer ends the wineserver of PREFIX, which writes the registry files.
func stopServer(prefix, wine string) {
	if found, ok := Which(wine); ok {
		wine = found
	}
	server := filepath.Join(filepath.Dir(wine), "wineserver")
	for _, flag := range []string{"-k", "-w"} {
		winerun.Run(winerun.Opts{Env: winerun.Env(nil, "WINEPREFIX="+prefix), Timeout: 15 * time.Second, Quiet: true}, server, flag)
	}
}

// noteWrites appends to WineWrote what system.reg has now and BEFORE had not.
func noteWrites(prefix string, before []byte) error {
	after, err := os.ReadFile(filepath.Join(prefix, "system.reg"))
	if err != nil {
		return err
	}
	// The values as "[key]\nname=data", with the further lines of long ones.
	values := func(data []byte, each func(key, value string)) {
		var key, value string
		for _, line := range append(strings.Split(string(data), "\n"), "[") {
			if value != "" && strings.HasPrefix(line, " ") {
				value += "\n" + line
				continue
			}
			if value != "" {
				each(key, value)
				value = ""
			}
			if strings.HasPrefix(line, "[") {
				key = line
			} else if strings.HasPrefix(line, `"`) || strings.HasPrefix(line, "@") {
				value = line
			}
		}
	}
	// A key's line ends with the time of its last change.
	name := func(key string) string { return strings.ToLower(key[:strings.LastIndexByte(key, ']')+1]) }
	had := map[string]bool{}
	values(before, func(key, value string) { had[name(key)+value] = true })
	var out strings.Builder
	last := ""
	values(after, func(key, value string) {
		if had[name(key)+value] {
			return
		}
		if key != last {
			out.WriteString("\n" + key + "\n")
			last = key
		}
		out.WriteString(value + "\n")
	})
	path := filepath.Join(prefix, WineWrote)
	if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
		return err
	}
	f, err := os.OpenFile(path, os.O_WRONLY|os.O_CREATE|os.O_APPEND, 0o644)
	if err != nil {
		return err
	}
	_, err = f.WriteString(out.String())
	if e := f.Close(); err == nil {
		err = e
	}
	return err
}

// wineTools are Wine's own tools, which no Windows has: wine/build.sh leaves them out.
var wineTools = []string{"cabarc", "clock", "eject", "icinfo", "msidb", "oleview", "uninstaller", "view",
	"winecfg", "wineconsole", "winefile", "winemine", "winemsibuilder"}

// laterTools are Wine's commands that only a later or earlier Windows has, by the shell's private folder.
// winepath and winedbg stay: Wine and scripts on the Linux side use them.
var laterTools = map[string][]string{
	"xp": {"certutil", "dism", "icacls", "klist", "pnputil", "robocopy", "setx", "timeout", "wevtutil", "where", "whoami", "wusa"},
	"w7": {"progman"},
}

// dropWineTools removes the copies of wineTools and laterTools that Wine put in PREFIX, and no file of another maker.
func dropWineTools(prefix string) {
	tools := wineTools
	for folder, more := range laterTools {
		if Exists(filepath.Join(prefix, "drive_c", folder)) {
			tools = append(tools[:len(tools):len(tools)], more...)
		}
	}
	for _, folder := range []string{"system32", "syswow64"} {
		for _, name := range tools {
			path := filepath.Join(prefix, "drive_c/windows", folder, name+".exe")
			if data, err := os.ReadFile(path); err == nil && (bytes.Contains(data[:min(len(data), 1024)], []byte("Wine builtin DLL")) ||
				bytes.Contains(data[:min(len(data), 1024)], []byte("Wine placeholder DLL"))) {
				os.Remove(path)
			}
		}
	}
}

// UpdateWine is UpdateWine for the prefix; C is for the wineboot it runs.
func (p *Prefix) UpdateWine(c Call) {
	Must(UpdateWine(p.Path, p.Wine, func(args ...string) error {
		p.Call(c, args...)
		return nil
	}))
}
