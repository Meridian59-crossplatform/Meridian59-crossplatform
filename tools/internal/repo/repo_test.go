package repo

import (
	"os"
	"path/filepath"
	"testing"
)

func TestRoot(t *testing.T) {
	root := t.TempDir()

	deep := filepath.Join(root, "tools", "cmd", "ci")
	if err := os.MkdirAll(deep, 0o755); err != nil {
		t.Fatal(err)
	}

	if err := os.WriteFile(filepath.Join(root, "tools", "go.mod"), nil, 0o644); err != nil {
		t.Fatal(err)
	}

	for _, from := range []string{root, filepath.Join(root, "tools"), deep} {
		got, err := Root(from)
		if err != nil {
			t.Fatal(err)
		}

		if got != root {
			t.Errorf("Root(%s) = %s, want %s", from, got, root)
		}
	}
}

func TestRootOutsideACheckout(t *testing.T) {
	if _, err := Root(t.TempDir()); err == nil {
		t.Error("no error outside a checkout")
	}
}
