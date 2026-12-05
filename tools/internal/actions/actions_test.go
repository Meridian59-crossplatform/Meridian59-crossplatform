package actions

import (
	"bytes"
	"os"
	"path/filepath"
	"testing"
)

func TestAnnotations(t *testing.T) {
	var buf bytes.Buffer
	Errorf(&buf, "tag %s already exists", "v1.2.3")
	FileErrorf(&buf, "a/b.c", 7, "bad %s", "include")
	Warningf(&buf, "careful")

	want := "::error::tag v1.2.3 already exists\n::error file=a/b.c,line=7::bad include\n::warning::careful\n"
	if buf.String() != want {
		t.Errorf("got %q, want %q", buf.String(), want)
	}
}

func TestSetOutputsAppendsToTheFile(t *testing.T) {
	path := filepath.Join(t.TempDir(), "output")
	if err := os.WriteFile(path, []byte("earlier=1\n"), 0o644); err != nil {
		t.Fatal(err)
	}

	t.Setenv("GITHUB_OUTPUT", path)

	var fallback bytes.Buffer
	if err := SetOutputs(&fallback, "tag=v1.2.3", "version=1.2.3"); err != nil {
		t.Fatal(err)
	}

	got, err := os.ReadFile(path)
	if err != nil {
		t.Fatal(err)
	}

	if want := "earlier=1\ntag=v1.2.3\nversion=1.2.3\n"; string(got) != want {
		t.Errorf("file = %q, want %q", got, want)
	}

	if fallback.Len() != 0 {
		t.Errorf("fallback got %q", fallback.String())
	}
}

func TestSetOutputsOutsideAJob(t *testing.T) {
	t.Setenv("GITHUB_OUTPUT", "")

	var fallback bytes.Buffer
	if err := SetOutputs(&fallback, "tag=v1.2.3"); err != nil {
		t.Fatal(err)
	}

	if fallback.String() != "tag=v1.2.3\n" {
		t.Errorf("fallback = %q", fallback.String())
	}
}
