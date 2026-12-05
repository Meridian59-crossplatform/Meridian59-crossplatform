package resources

import (
	"bytes"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func server(t *testing.T, files ...string) string {
	t.Helper()

	root := t.TempDir()
	for _, name := range files {
		path := filepath.Join(root, name)
		if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
			t.Fatal(err)
		}

		if err := os.WriteFile(path, []byte("the server's "+name), 0o644); err != nil {
			t.Fatal(err)
		}
	}

	return root
}

func TestExport(t *testing.T) {
	root := server(t, "rsc/rsc0000.rsc", "rsc/user.rsc", "rsc/notes.txt", "rooms/tos.roo", "loadkod/user.bof")

	out := t.TempDir()
	older := []byte("an older room, and a longer file than the new one")

	if err := os.WriteFile(filepath.Join(out, "tos.roo"), older, 0o644); err != nil {
		t.Fatal(err)
	}

	var said bytes.Buffer
	if err := Export(root, out, &said); err != nil {
		t.Fatal(err)
	}

	if want := "Copied 2 string files and 1 rooms to " + out + "\n"; said.String() != want {
		t.Errorf("said %q, want %q", said.String(), want)
	}

	entries, err := os.ReadDir(out)
	if err != nil {
		t.Fatal(err)
	}

	names := make([]string, 0, len(entries))
	for _, entry := range entries {
		names = append(names, entry.Name())
	}

	if got := strings.Join(names, " "); got != "rsc0000.rsc tos.roo user.rsc" {
		t.Errorf("exported %q", got)
	}

	room, _ := os.ReadFile(filepath.Join(out, "tos.roo"))
	if string(room) != "the server's rooms/tos.roo" {
		t.Errorf("tos.roo = %q", room)
	}
}

func TestExportNeedsAFolder(t *testing.T) {
	root := server(t, "rsc/a.rsc", "rooms/a.roo")
	missing := filepath.Join(t.TempDir(), "out")
	err := Export(root, missing, &bytes.Buffer{})

	want := missing + " isn't a folder this user can write to; mount the client's resource folder there"
	if err == nil || err.Error() != want {
		t.Errorf("error = %v, want %s", err, want)
	}

	if os.Getuid() == 0 {
		return
	}

	readonly := t.TempDir()
	if err := os.Chmod(readonly, 0o555); err != nil {
		t.Fatal(err)
	}

	if err := Export(root, readonly, &bytes.Buffer{}); err == nil {
		t.Error("no error for a folder that can't be written to")
	}
}

func TestExportFromAServerWithoutRooms(t *testing.T) {
	root := server(t, "rsc/a.rsc")
	if err := Export(root, t.TempDir(), &bytes.Buffer{}); err == nil {
		t.Error("no error")
	}
}
