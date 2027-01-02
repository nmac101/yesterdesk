package winerun

import (
	"os"
	"path/filepath"
	"testing"
)

func TestOwnProgram(t *testing.T) {
	root := t.TempDir()
	wine := filepath.Join(root, "bin/wine")
	wow := filepath.Join(root, "lib/wine/i386-windows/regedit.exe")
	native := filepath.Join(root, "lib/wine/x86_64-windows/regedit.exe")
	for _, file := range []string{wine, wow, native} {
		os.MkdirAll(filepath.Dir(file), 0o777)
		os.WriteFile(file, nil, 0o777)
	}
	for program, want := range map[string]string{
		"regedit": native, `C:\windows\regedit.exe`: native, `C:\windows\syswow64\regedit.exe`: wow,
		`C:\w7\regedit.exe`: `C:\w7\regedit.exe`, "notepad": "notepad", "reg": "reg",
	} {
		cmd, env := ownProgram([]string{wine, program, "/S"}, []string{"WINEDLLOVERRIDES=a=b"})
		got, _ := filepath.EvalSymlinks(cmd[1])
		if got == "" {
			got = cmd[1]
		}
		if expect, err := filepath.EvalSymlinks(want); err == nil {
			want = expect
		}
		if got != want || len(cmd) != 3 {
			t.Errorf("%s: %v, want %s", program, cmd, want)
		}
		overrides, _ := Getenv(env, "WINEDLLOVERRIDES")
		if (cmd[1] != program) != (overrides == "a=b;regedit.exe=b") {
			t.Errorf("%s: %s", program, overrides)
		}
	}
}
