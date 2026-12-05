package release

import (
	"bytes"
	"context"
	"errors"
	"os"
	"path/filepath"
	"reflect"
	"strings"
	"testing"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/command/commandtest"
)

// checkout makes a folder with these files in it.
func checkout(t *testing.T, files map[string]string) string {
	t.Helper()

	dir := t.TempDir()
	for name, text := range files {
		path := filepath.Join(dir, name)
		if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
			t.Fatal(err)
		}

		if err := os.WriteFile(path, []byte(text), 0o644); err != nil {
			t.Fatal(err)
		}
	}

	return dir
}

var errNoTag = errors.New("exit status 1")

func TestPreparePicksTheVersionFromTheEntries(t *testing.T) {
	dir := checkout(t, map[string]string{".changes/unreleased/fixed-a-bug.yaml": "kind: Fixed\n"})
	run := &commandtest.Runner{}
	run.Stub("changie next auto", "v0.2.1\n", nil)
	run.Stub("git rev-parse", "", errNoTag)

	version, err := Prepare(context.Background(), run, dir, "")
	if err != nil {
		t.Fatal(err)
	}

	if version != "0.2.1" {
		t.Errorf("version = %q", version)
	}

	want := []string{
		"changie next auto",
		"git rev-parse -q --verify refs/tags/v0.2.1",
		"changie batch 0.2.1",
		"changie merge",
	}
	if got := run.Calls(); !reflect.DeepEqual(got, want) {
		t.Errorf("commands:\n got %q\nwant %q", got, want)
	}
}

func TestPrepareTakesTheVersionAskedFor(t *testing.T) {
	dir := checkout(t, map[string]string{".changes/unreleased/added-a-thing.yaml": "kind: Added\n"})

	for asked, version := range map[string]string{"v1.4.0": "1.4.0", "V1.4.0": "1.4.0", "1.4.0-rc.1": "1.4.0-rc.1"} {
		run := &commandtest.Runner{}
		run.Stub("git rev-parse", "", errNoTag)

		got, err := Prepare(context.Background(), run, dir, asked)
		if err != nil {
			t.Fatal(err)
		}

		if got != version {
			t.Errorf("Prepare(%q) = %q, want %q", asked, got, version)
		}

		want := []string{
			"git rev-parse -q --verify refs/tags/v" + version,
			"changie batch " + version,
			"changie merge",
		}
		if calls := run.Calls(); !reflect.DeepEqual(calls, want) {
			t.Errorf("commands for %q:\n got %q\nwant %q", asked, calls, want)
		}
	}
}

func TestPrepareRefuses(t *testing.T) {
	entries := map[string]string{".changes/unreleased/fixed-a-bug.yaml": "kind: Fixed\n"}

	tests := []struct {
		name    string
		files   map[string]string
		asked   string
		tagged  bool
		message string
		calls   []string
	}{
		{
			"no entries", map[string]string{".changes/0.1.0.md": ""}, "", false,
			"there are no unreleased changelog entries", nil,
		},
		{"not a version", entries, "next", false, "'next' is not a semantic version", nil},
		{"two leading vs", entries, "vv1.0.0", false, "'vv1.0.0' is not a semantic version", nil},
		{
			"the tag exists", entries, "v0.1.0", true, "tag v0.1.0 already exists",
			[]string{"git rev-parse -q --verify refs/tags/v0.1.0"},
		},
	}
	for _, test := range tests {
		run := &commandtest.Runner{}
		if !test.tagged {
			run.Stub("git rev-parse", "", errNoTag)
		}

		_, err := Prepare(context.Background(), run, checkout(t, test.files), test.asked)
		if err == nil || err.Error() != test.message {
			t.Errorf("%s: error = %v, want %s", test.name, err, test.message)
		}

		if got := run.Calls(); !reflect.DeepEqual(got, test.calls) {
			t.Errorf("%s: commands = %q, want %q", test.name, got, test.calls)
		}
	}
}

func TestPrepareStopsWhenChangieFails(t *testing.T) {
	dir := checkout(t, map[string]string{".changes/unreleased/fixed-a-bug.yaml": "kind: Fixed\n"})
	run := &commandtest.Runner{}
	run.Stub("git rev-parse", "", errNoTag)
	run.Stub("changie batch", "", errors.New("exit status 1"))

	if _, err := Prepare(context.Background(), run, dir, "1.0.0"); err == nil {
		t.Fatal("no error")
	}

	for _, call := range run.Calls() {
		if call == "changie merge" {
			t.Error("merged the changelog after the batch failed")
		}
	}
}

func TestNotes(t *testing.T) {
	dir := checkout(t, map[string]string{
		".changes/0.2.0.md": "## [0.2.0](https://example.test/v0.2.0) - 2026-12-05\n\n### Fixed\n\n- A bug.\n",
	})
	run := &commandtest.Runner{}
	run.Stub("git merge-base", "fae0b0b1634c7d29c31e27f60bed25841d9a8b39\n", nil)

	var notes bytes.Buffer
	if err := Notes(context.Background(), run, dir, "0.2.0", &notes); err != nil {
		t.Fatal(err)
	}

	want := "\n### Fixed\n\n- A bug.\n\n" +
		"Built on [Meridian59/Meridian59@fae0b0b1]" +
		"(https://github.com/Meridian59/Meridian59/commit/fae0b0b1634c7d29c31e27f60bed25841d9a8b39).\n"
	if notes.String() != want {
		t.Errorf("notes:\n got %q\nwant %q", notes.String(), want)
	}

	calls := []string{
		"git fetch -q https://github.com/Meridian59/Meridian59.git master",
		"git merge-base HEAD FETCH_HEAD",
	}
	if got := run.Calls(); !reflect.DeepEqual(got, calls) {
		t.Errorf("commands:\n got %q\nwant %q", got, calls)
	}
}

func TestNotesWithoutTheChangelog(t *testing.T) {
	run := &commandtest.Runner{}
	run.Stub("git merge-base", "fae0b0b1634c7d29c31e27f60bed25841d9a8b39", nil)

	err := Notes(context.Background(), run, t.TempDir(), "9.9.9", &bytes.Buffer{})
	if err == nil || !strings.Contains(err.Error(), "9.9.9.md") {
		t.Errorf("error = %v", err)
	}
}
