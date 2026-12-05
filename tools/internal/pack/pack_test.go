package pack

import (
	"os"
	"path/filepath"
	"reflect"
	"sort"
	"testing"
)

func TestCacheEntry(t *testing.T) {
	tests := []struct {
		line, name, want string
		ok               bool
	}{
		{"CMAKE_OSX_DEPLOYMENT_TARGET:STRING=11.0", "CMAKE_OSX_DEPLOYMENT_TARGET", "11.0", true},
		{"CMAKE_OSX_DEPLOYMENT_TARGET:STRING=", "CMAKE_OSX_DEPLOYMENT_TARGET", "", true},
		{"CMAKE_HOME_DIRECTORY:INTERNAL=/src/a=b", "CMAKE_HOME_DIRECTORY", "/src/a=b", true},
		{"CMAKE_HOME_DIRECTORY-ADVANCED:INTERNAL=1", "CMAKE_HOME_DIRECTORY", "", false},
		{"//CMAKE_HOME_DIRECTORY:INTERNAL=/src", "CMAKE_HOME_DIRECTORY", "", false},
		{"CMAKE_HOME_DIRECTORY:internal=/src", "CMAKE_HOME_DIRECTORY", "", false},
		{"CMAKE_HOME_DIRECTORY", "CMAKE_HOME_DIRECTORY", "", false},
	}
	for _, test := range tests {
		got, ok := cacheEntry(test.line, test.name)
		if got != test.want || ok != test.ok {
			t.Errorf("cacheEntry(%q) = %q, %v, want %q, %v", test.line, got, ok, test.want, test.ok)
		}
	}
}

func TestFillTemplate(t *testing.T) {
	values := map[string]string{"@APP_ID@": "io.example.App", "@VERSION@": "1.2.3"}

	tests := []struct {
		template, want string
	}{
		{"<string>@APP_ID@</string>\n<string>@VERSION@</string>\n<string>@VERSION@</string>\n",
			"<string>io.example.App</string>\n<string>1.2.3</string>\n<string>1.2.3</string>\n"},
		{"@VERSION@ @VERSION@", "1.2.3 @VERSION@"}, // the first of a line
		{"@OTHER@\n", "@OTHER@\n"},
		{"", ""},
	}
	for _, test := range tests {
		if got := fillTemplate(test.template, values); got != test.want {
			t.Errorf("fillTemplate(%q) = %q, want %q", test.template, got, test.want)
		}
	}
}

// fakeBuild makes a build directory with empty files where a Linux build has
// its own, configured from this source tree.
func fakeBuild(t *testing.T) build {
	t.Helper()

	top, err := filepath.Abs(filepath.Join("..", "..", ".."))
	if err != nil {
		t.Fatal(err)
	}

	dir := t.TempDir()

	files := map[string]string{
		"CMakeCache.txt":         "# A cache\nCMAKE_HOME_DIRECTORY:INTERNAL=" + top + "\n",
		"run/meridian":           "",
		"run/libm59win32.so":     "",
		"run/resource/admin.dll": "",
		"run/resource/chess.dll": "",
		"run/resource/notes.txt": "",
		"run/fonts/coure.fon":    "",
		"run/fonts/coure.ttf":    "",
	}
	for name, text := range files {
		path := filepath.Join(dir, filepath.FromSlash(name))
		if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
			t.Fatal(err)
		}

		if err := os.WriteFile(path, []byte(text), 0o600); err != nil {
			t.Fatal(err)
		}
	}

	return build{dir: dir}
}

func TestLinuxFolder(t *testing.T) {
	b := fakeBuild(t)

	top, err := b.sourceDir()
	if err != nil {
		t.Fatal(err)
	}

	dir := filepath.Join(t.TempDir(), "Meridian59-crossplatform-1.2.3-linux-x86_64")
	if err = linuxFolder(b, top, dir); err != nil {
		t.Fatal(err)
	}

	want := map[string]os.FileMode{
		"ATTRIBUTION.md":     0o644,
		"COPYING.LIB":        0o644,
		"LICENSE":            0o644,
		"fonts/coure.fon":    0o644,
		"libm59win32.so":     0o755,
		"meridian":           0o755,
		"meridian59.png":     0o644,
		"resource/admin.dll": 0o644,
		"resource/chess.dll": 0o644,
	}
	got := map[string]os.FileMode{}

	err = filepath.WalkDir(dir, func(path string, entry os.DirEntry, err error) error {
		if err != nil || entry.IsDir() {
			return err
		}

		info, err := entry.Info()
		if err != nil {
			return err
		}

		rel, err := filepath.Rel(dir, path)
		got[filepath.ToSlash(rel)] = info.Mode().Perm()

		return err
	})
	if err != nil {
		t.Fatal(err)
	}

	if !reflect.DeepEqual(got, want) {
		names := make([]string, 0, len(got))
		for name := range got {
			names = append(names, name)
		}

		sort.Strings(names)
		t.Errorf("the folder has %v (%v), want %v", names, got, want)
	}
}

func TestLinuxFolderIncompleteBuild(t *testing.T) {
	b := fakeBuild(t)
	if err := os.Remove(b.run("resource", "admin.dll")); err != nil {
		t.Fatal(err)
	}

	if err := os.Remove(b.run("resource", "chess.dll")); err != nil {
		t.Fatal(err)
	}

	top, err := b.sourceDir()
	if err != nil {
		t.Fatal(err)
	}

	if err := linuxFolder(b, top, filepath.Join(t.TempDir(), "out")); err == nil {
		t.Error("linuxFolder packaged a build without modules")
	}
}

func TestSourceDirUnconfigured(t *testing.T) {
	dir := t.TempDir()
	if _, err := (build{dir: dir}).sourceDir(); err == nil {
		t.Error("sourceDir succeeded without a CMake cache")
	}

	if err := os.WriteFile(filepath.Join(dir, "CMakeCache.txt"), []byte("# empty\n"), 0o644); err != nil {
		t.Fatal(err)
	}

	if _, err := (build{dir: dir}).sourceDir(); err == nil {
		t.Error("sourceDir succeeded with a cache that names no source tree")
	}
}
