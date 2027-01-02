package extras

import (
	"encoding/binary"
	"strings"
	"testing"
	"unicode/utf16"
)

func TestBuildLab(t *testing.T) {
	file := make([]byte, 64)
	for _, u := range utf16.Encode([]rune("FileVersion\x00\x005.1.2600.5512 (xpsp.080413-2111)\x00")) {
		file = binary.LittleEndian.AppendUint16(file, u)
	}
	if got := buildLab(file); got != "2600.xpsp.080413-2111" {
		t.Errorf("buildLab = %q", got)
	}
	if got := buildLab(make([]byte, 64)); got != "" {
		t.Errorf("without a version: %q", got)
	}
}

func TestErrorReportingNeverUploads(t *testing.T) {
	text := errorReporting().Text()
	if !strings.Contains(text, `ErrorReporting\DW]`+"\r\n"+`"DWNeverUpload"=dword:00000001`) {
		t.Error("crash reports could be sent:\n" + text)
	}
}
