package pins

import (
	"os"
	"path/filepath"
	"strings"
	"testing"

	"yesterdesk-nt/w4w/internal/pyjson"
	"yesterdesk-nt/w4w/internal/textenc"
)

// A prefix without the key: regedit, which would wait for an answer, is not run.
func TestRecentPinsWithoutKey(t *testing.T) {
	dir := t.TempDir()
	wine, ran := filepath.Join(dir, "wine"), filepath.Join(dir, "regedit-ran")
	script := "#!/bin/sh\n[ \"$1\" = reg ] && exit 1\ntouch '" + ran + "'\n"
	if err := os.WriteFile(wine, []byte(script), 0o755); err != nil {
		t.Fatal(err)
	}
	if pins, stood := recentPins(os.Environ(), wine); pins != nil || stood {
		t.Errorf("recentPins = %q, %v", pins, stood)
	}
	if _, err := os.Stat(ran); err == nil {
		t.Error("regedit ran")
	}
}

// Without a Linux browser and mail program the Start menu has Internet Explorer and no E-mail item.
func TestRegisterClientsWithoutLinuxPrograms(t *testing.T) {
	dir := t.TempDir()
	wine, out := filepath.Join(dir, "wine"), filepath.Join(dir, "out.reg")
	script := "#!/bin/sh\nfor f; do :; done\ncp \"$(printf %s \"$f\" | sed 's/^Z://; s/\\\\/\\//g')\" '" + out + "'\n"
	if err := os.WriteFile(wine, []byte(script), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.MkdirAll(filepath.Join(dir, "drive_c/xp/ie"), 0o777); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(dir, "drive_c/xp/ie/iexplore.exe"), nil, 0o666); err != nil {
		t.Fatal(err)
	}
	if browser, mailer := registerClients(os.Environ(), dir, wine, pyjson.NewObject()); browser != "" || mailer != "" {
		t.Fatalf("registerClients = %q, %q", browser, mailer)
	}
	data, err := os.ReadFile(out)
	if err != nil {
		t.Fatal(err)
	}
	text := textenc.UTF16LEReplace(data)
	for _, want := range []string{
		`\StartMenuInternet\IEXPLORE.EXE]` + "\r\n" + `@="Internet Explorer"`,
		`\StartMenuInternet\IEXPLORE.EXE\shell\open\command]` + "\r\n" + `@="\"C:\\Program Files\\Internet Explorer\\iexplore.exe\""`,
		`[HKEY_CLASSES_ROOT\http\shell\open\command]` + "\r\n" + `@="\"C:\\Program Files\\Internet Explorer\\iexplore.exe\" \"%1\""`,
		`\Clients\Mail]` + "\r\n" + `@=""`,
	} {
		if !strings.Contains(text, want) {
			t.Errorf("no %q in\n%s", want, text)
		}
	}
}
