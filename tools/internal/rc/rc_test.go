package rc

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// tree makes a source directory with the files a script names, in the case
// they have on disk, and returns it with a directory for the prepared script.
func tree(t *testing.T) (src, dst string) {
	t.Helper()
	root := t.TempDir()

	src, dst = filepath.Join(root, "src", "client"), filepath.Join(root, "build", "res")
	for _, file := range []string{"bitmap/icon1.ico", "bitmap/Arrow.cur", "Sounds/click.wav", "../shared/logo.bmp"} {
		path := filepath.Join(src, filepath.FromSlash(file))
		if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
			t.Fatal(err)
		}

		if err := os.WriteFile(path, nil, 0o644); err != nil {
			t.Fatal(err)
		}
	}

	if err := os.MkdirAll(dst, 0o755); err != nil {
		t.Fatal(err)
	}

	return src, dst
}

func TestRewrite(t *testing.T) {
	src, dst := tree(t)

	tests := []struct {
		name, in, want string
	}{
		{"backslashes and case", `IDI_ICON ICON "bitmap\\ICON1.ICO"`,
			`IDI_ICON ICON "../../src/client/bitmap/icon1.ico"`},
		{"options before the name", "IDC_ARROW  CURSOR DISCARDABLE \t\"BITMAP/arrow.CUR\"",
			"IDC_ARROW  CURSOR DISCARDABLE \t\"../../src/client/bitmap/Arrow.cur\""},
		{"a number as the name", `101 WAVE "sounds\click.wav"`, `101 WAVE "../../src/client/Sounds/click.wav"`},
		{"a parent directory", `LOGO BITMAP "..\\shared\\LOGO.BMP"`, `LOGO BITMAP "../../src/shared/logo.bmp"`},
		{"an indented statement", "  A ICON \"bitmap/icon1.ico\"\r\n",
			"  A ICON \"../../src/client/bitmap/icon1.ico\"\r\n"},
		{"every statement", "A ICON \"bitmap/icon1.ico\"\r\nB ICON \"bitmap/icon1.ico\"\r\n",
			"A ICON \"../../src/client/bitmap/icon1.ico\"\r\nB ICON \"../../src/client/bitmap/icon1.ico\"\r\n"},
		{"other statements",
			"#include \"resource.h\"\r\nCAPTION \"bitmap\\\\icon1.ico\"\r\nLTEXT \"ICON \\\"x\\\"\",1\r\n",
			"#include \"resource.h\"\r\nCAPTION \"bitmap\\\\icon1.ico\"\r\nLTEXT \"ICON \\\"x\\\"\",1\r\n"},
		{"a type that only starts like one", `A ICONS "bitmap/icon1.ico"`, `A ICONS "bitmap/icon1.ico"`},
		{"bytes that aren't UTF-8", "STRING \"caf\xe9\"\r\nA ICON \"bitmap/icon1.ico\" // \xa9\r\n",
			"STRING \"caf\xe9\"\r\nA ICON \"../../src/client/bitmap/icon1.ico\" // \xa9\r\n"},
	}
	for _, test := range tests {
		got, err := Rewrite([]byte(test.in), src, dst)
		if err != nil {
			t.Errorf("%s: %v", test.name, err)

			continue
		}

		if string(got) != test.want {
			t.Errorf("%s:\n got %q\nwant %q", test.name, got, test.want)
		}
	}
}

func TestRewriteMissingFile(t *testing.T) {
	src, dst := tree(t)

	_, err := Rewrite([]byte(`A ICON "bitmap\\nothing.ico"`), src, dst)
	if err == nil || !strings.Contains(err.Error(), `resource file not found: bitmap\nothing.ico`) {
		t.Errorf("Rewrite: %v, want an error naming the file", err)
	}
}

func TestPrepare(t *testing.T) {
	src, dst := tree(t)

	script := filepath.Join(src, "client.rc")
	if err := os.WriteFile(script, []byte("A ICON \"bitmap\\\\ICON1.ICO\"\r\n"), 0o644); err != nil {
		t.Fatal(err)
	}

	prepared := filepath.Join(dst, "client.rc")

	extras := []Extra{{Name: "W32_APP_ICON", Type: "ICON", File: filepath.Join(dst, "..", "gen", "app.ico")}}
	if err := Prepare(script, prepared, extras); err != nil {
		t.Fatal(err)
	}

	got, err := os.ReadFile(prepared)
	if err != nil {
		t.Fatal(err)
	}

	want := "A ICON \"../../src/client/bitmap/icon1.ico\"\r\n\r\nW32_APP_ICON ICON \"../gen/app.ico\"\r\n"
	if string(got) != want {
		t.Errorf("prepared script:\n got %q\nwant %q", got, want)
	}

	extras[0].File = filepath.Join(dst, "ĉ.ico")
	if err := Prepare(script, prepared, extras); err == nil {
		t.Error("Prepare wrote a file name the script's encoding doesn't have")
	}

	if err := Prepare(filepath.Join(src, "missing.rc"), prepared, nil); err == nil {
		t.Error("Prepare succeeded without a script")
	}
}
