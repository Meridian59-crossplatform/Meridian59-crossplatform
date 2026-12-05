package gamefolder

import (
	"context"
	"errors"
	"os"
	"path/filepath"
	"reflect"
	"sort"
	"strings"
	"testing"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/command/commandtest"
)

func write(t *testing.T, dir string, names ...string) {
	t.Helper()

	if err := os.MkdirAll(dir, 0o755); err != nil {
		t.Fatal(err)
	}

	for _, name := range names {
		if err := os.WriteFile(filepath.Join(dir, name), []byte(name), 0o644); err != nil {
			t.Fatal(err)
		}
	}
}

// image answers docker by writing the server's strings and rooms into the
// mounted folder.
func image() *commandtest.Runner {
	run := &commandtest.Runner{}
	run.Handle("docker run", func(args []string) (string, error) {
		out := strings.TrimSuffix(args[6], ":/out")
		for _, name := range []string{"rsc0000.rsc", "tos.roo"} {
			if err := os.WriteFile(filepath.Join(out, name), []byte("server's"), 0o644); err != nil {
				return "", err
			}
		}

		return "", nil
	})

	return run
}

// listing is the folder's entries: name -> for a link, and name for a file.
func listing(t *testing.T, dir string) []string {
	t.Helper()

	entries, err := os.ReadDir(dir)
	if err != nil {
		t.Fatal(err)
	}

	names := make([]string, 0, len(entries))

	for _, entry := range entries {
		name := entry.Name()
		if entry.Type()&os.ModeSymlink != 0 {
			target, err := os.Readlink(filepath.Join(dir, name))
			if err != nil {
				t.Fatal(err)
			}

			name += " -> " + filepath.Base(filepath.Dir(target)) + "/" + filepath.Base(target)
		}

		names = append(names, name)
	}

	sort.Strings(names)

	return names
}

func TestMake(t *testing.T) {
	root := t.TempDir()
	game := filepath.Join(root, "game")
	write(t, game,
		"grass.bgf", "Splash.BGF", "main.ogg", "rsc0000.rsc", "strings.RSB", "tos.roo", "club.exe", "admin.DLL")

	if err := os.Mkdir(filepath.Join(game, "subfolder"), 0o755); err != nil {
		t.Fatal(err)
	}

	folder := filepath.Join(root, "home")
	// What an earlier run and an older server left.
	write(t, filepath.Join(folder, "resource"), "old.rsc", "old.roo", "kept.txt")

	if err := os.Symlink("/nowhere/gone.bgf", filepath.Join(folder, "resource", "gone.bgf")); err != nil {
		t.Fatal(err)
	}

	run := image()
	f := Folder{Path: folder, Image: "meridian59-blakserv:dev", Resources: game, Port: "5959", User: "1000:1000"}

	got, err := f.Make(context.Background(), run)
	if err != nil {
		t.Fatal(err)
	}

	if got != folder {
		t.Errorf("Make = %s, want %s", got, folder)
	}

	wantCalls := []string{
		"docker run --rm --user 1000:1000 -v " + folder + "/resource:/out meridian59-blakserv:dev export-resources",
	}
	if calls := run.Calls(); !reflect.DeepEqual(calls, wantCalls) {
		t.Errorf("commands:\n got %q\nwant %q", calls, wantCalls)
	}

	want := []string{
		"Splash.BGF -> game/Splash.BGF", "grass.bgf -> game/grass.bgf", "kept.txt", "main.ogg -> game/main.ogg",
		"rsc0000.rsc", "tos.roo",
	}
	if got := listing(t, filepath.Join(folder, "resource")); !reflect.DeepEqual(got, want) {
		t.Errorf("resource/:\n got %q\nwant %q", got, want)
	}

	ini, err := os.ReadFile(filepath.Join(folder, "meridian.ini"))
	if err != nil {
		t.Fatal(err)
	}

	if want := "[Comm]\nServerNumber=101\nDomain=m59-%d.localhost\nSocketPort=5959\n"; string(ini) != want {
		t.Errorf("meridian.ini = %q, want %q", ini, want)
	}
}

func TestMakeKeepsMeridianIni(t *testing.T) {
	root := t.TempDir()
	write(t, filepath.Join(root, "game"), "grass.bgf")
	write(t, filepath.Join(root, "home"), "meridian.ini")

	f := Folder{Path: filepath.Join(root, "home"), Image: "i", Resources: filepath.Join(root, "game"), Port: "5900"}
	if _, err := f.Make(context.Background(), image()); err != nil {
		t.Fatal(err)
	}

	ini, _ := os.ReadFile(filepath.Join(root, "home", "meridian.ini"))
	if string(ini) != "meridian.ini" {
		t.Errorf("meridian.ini rewritten: %q", ini)
	}
}

func TestMakeWithoutGraphics(t *testing.T) {
	root := t.TempDir()
	f := Folder{Path: filepath.Join(root, "home"), Image: "i", Resources: filepath.Join(root, "nothing"), Port: "5959"}
	_, err := f.Make(context.Background(), image())

	want := "no graphics in " + filepath.Join(root, "nothing") +
		"; put the game's resources there, or name their folder"
	if err == nil || err.Error() != want {
		t.Errorf("error = %v, want %s", err, want)
	}
	// The folder is still made, strings, rooms and meridian.ini included.
	if got := listing(t, filepath.Join(root, "home", "resource")); len(got) != 2 {
		t.Errorf("resource/ = %q", got)
	}
}

func TestMakeOnTheGamesOwnResources(t *testing.T) {
	root := t.TempDir()
	resource := filepath.Join(root, "home", "resource")
	write(t, resource, "grass.bgf", "old.rsc")

	f := Folder{Path: filepath.Join(root, "home"), Image: "i", Resources: resource, Port: "5959"}
	if _, err := f.Make(context.Background(), image()); err != nil {
		t.Fatal(err)
	}

	want := []string{"grass.bgf", "rsc0000.rsc", "tos.roo"}
	if got := listing(t, resource); !reflect.DeepEqual(got, want) {
		t.Errorf("resource/ = %q, want %q", got, want)
	}
}

func TestMakeFailsWithoutTheImage(t *testing.T) {
	root := t.TempDir()
	run := &commandtest.Runner{}
	run.Stub("docker run", "", errors.New("exit status 125"))

	f := Folder{Path: filepath.Join(root, "home"), Image: "missing", Resources: root, Port: "5959"}
	if _, err := f.Make(context.Background(), run); err == nil {
		t.Fatal("no error")
	}
}
