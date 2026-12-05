package config

import (
	"os"
	"path/filepath"
	"testing"
)

const upstream = "[Path]\r\n" +
	"Bof                  ..\\run\\server\\loadkod\\\r\n" +
	"Rooms                ..\\resource\\rooms\\\r\n" +
	"Kodbase              ..\\kod\r\n" +
	"\r\n" +
	"[Socket]\r\n" +
	"Port                 5959\r\n" +
	"MaintenancePort      9999\r\n" +
	"MaintenanceMask      127.0.0.1\r\n" +
	"\r\n" +
	"[Constants]\r\n" +
	"Enabled              Yes\r\n" +
	"Filename  ..\\kod\\include\\blakston.khd\r\n"

func TestForImage(t *testing.T) {
	want := "[Path]\n" +
		"Bof                  /m59/loadkod/\n" +
		"Rooms                /m59/rooms/\n" +
		"Kodbase              /m59/kod\n" +
		"\n" +
		"[Socket]\n" +
		"MaintenanceMask                127.0.0.1;172.0.0.0;192.168.0.0;10.0.0.0\n" +
		"MaintenancePort                9998\n" +
		"Port                 5959\n" +
		"\n" +
		"[Constants]\n" +
		"Enabled              Yes\n" +
		"Filename  /m59/kod/include/blakston.khd\n" +
		"\n" +
		"[Channel]\n" +
		"Flush                Yes\n"
	if got := ForImage(upstream, "/m59"); got != want {
		t.Errorf("ForImage:\n got %q\nwant %q", got, want)
	}
}

func TestForImageTwiceChangesNothingMore(t *testing.T) {
	once := ForImage(upstream, "/m59")
	if twice := ForImage(once, "/m59"); twice != once {
		t.Errorf("a second ForImage:\n got %q\nwant %q", twice, once)
	}
}

func TestSet(t *testing.T) {
	tests := []struct {
		name, text, want string
	}{
		{
			"replaces the key in its section only",
			"[Login]\nMaxPerIPAddress      3\nOther 1\n[Socket]\nMaxPerIPAddress      9\n",
			"[Login]\nMaxPerIPAddress                50\nOther 1\n[Socket]\nMaxPerIPAddress      9\n",
		},
		{
			"adds the key to a section without it",
			"[Socket]\nPort 5959\n[Login]\n",
			"[Socket]\nPort 5959\n[Login]\nMaxPerIPAddress                50\n",
		},
		{
			"adds the section",
			"[Socket]\nPort 5959\n",
			"[Socket]\nPort 5959\n\n[Login]\nMaxPerIPAddress                50\n",
		},
		{
			"leaves a key that only starts the same",
			"[Login]\nMaxPerIPAddressX 1\n",
			"[Login]\nMaxPerIPAddress                50\nMaxPerIPAddressX 1\n",
		},
		{"starts an empty file", "", "\n[Login]\nMaxPerIPAddress                50\n"},
	}
	for _, test := range tests {
		if got := Set(test.text, "Login", "MaxPerIPAddress", "50"); got != test.want {
			t.Errorf("%s:\n got %q\nwant %q", test.name, got, test.want)
		}
	}
}

func TestEdit(t *testing.T) {
	path := filepath.Join(t.TempDir(), "blakserv.cfg")
	if err := os.WriteFile(path, []byte("[Login]\n"), 0o644); err != nil {
		t.Fatal(err)
	}

	err := Edit(path, func(text string) string { return Set(text, "Login", "MaxPerIPAddress", "7") })
	if err != nil {
		t.Fatal(err)
	}

	got, err := os.ReadFile(path)
	if err != nil {
		t.Fatal(err)
	}

	if want := "[Login]\nMaxPerIPAddress                7\n"; string(got) != want {
		t.Errorf("file = %q, want %q", got, want)
	}

	if err := Edit(filepath.Join(t.TempDir(), "missing.cfg"), func(s string) string { return s }); err == nil {
		t.Error("no error for a missing file")
	}
}
