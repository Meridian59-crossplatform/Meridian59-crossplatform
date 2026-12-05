package upstream

import (
	"bytes"
	"context"
	"errors"
	"os"
	"path/filepath"
	"reflect"
	"strings"
	"testing"
	"time"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/command/commandtest"
)

const (
	base = "1111111111111111111111111111111111111111"
	head = "2222222222222222222222222222222222222222"
)

var errDiffers = errors.New("exit status 1")

// checkout makes a folder with the files a sync reads and changes.
func checkout(t *testing.T) string {
	t.Helper()
	dir := t.TempDir()

	files := map[string]string{
		".github/upstream-paths.txt": "# Upstream paths this fork keeps.\nLICENSE\nclientd3d/\n\nutil/crc.c\n",
		"server/upstream-paths.txt":  "# What the server image builds from.\nblakserv/\nkod/\n",
		"server/Dockerfile": "ARG UPSTREAM=https://github.com/Meridian59/Meridian59.git\n" +
			"ARG UPSTREAM_COMMIT=" + base + "\n\nFROM debian\nARG UPSTREAM_COMMIT\n",
		"upstream-only.txt": "merged in from upstream\n",
	}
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

// git answers the commands of a sync from base to head.
func git(clientChanged, serverChanged bool) *commandtest.Runner {
	run := &commandtest.Runner{}
	run.Stub("git rev-parse FETCH_HEAD", head+"\n", nil)
	run.Stub("git merge-base", base+"\n", nil)

	if clientChanged {
		run.Stub("git diff --quiet "+base+" "+head+" -- LICENSE", "", errDiffers)
	}

	if serverChanged {
		run.Stub("git diff --quiet "+base+" "+head+" -- blakserv/", "", errDiffers)
	}

	run.Stub("git merge", "", errors.New("exit status 1"))
	run.Stub("git ls-tree", "LICENSE\nREADME.md\nclientd3d/client.c\nserver/Dockerfile\n", nil)
	run.Stub("git ls-files -- ", "LICENSE\nclientd3d/client.c\nclientd3d/new.c\n", nil)
	run.Stub("git ls-files", "LICENSE\nREADME.md\nREADME.md\nclientd3d/client.c\nclientd3d/new.c\n"+
		"server/Dockerfile\nupstream-only.txt\n", nil)
	run.Stub("git rev-list", "12\n", nil)
	run.Stub("git show "+base, "#define MAJOR_REV 7   /* Major */\n#define MINOR_REV 37  /* Minor */\n", nil)
	run.Stub("git show "+head, "#define MAJOR_REV 7   /* Major */\n#define MINOR_REV 37  /* Minor */\n", nil)

	return run
}

func sync(run *commandtest.Runner, dir string, out *bytes.Buffer) Sync {
	return Sync{Run: run, Dir: dir, Now: time.Date(2026, 12, 7, 8, 0, 3, 999, time.UTC), Stdout: out}
}

func read(t *testing.T, dir, name string) string {
	t.Helper()

	text, err := os.ReadFile(filepath.Join(dir, name))
	if err != nil {
		t.Fatal(err)
	}

	return string(text)
}

func TestSyncMerges(t *testing.T) {
	dir := checkout(t)
	run := git(true, true)

	var out bytes.Buffer

	outcome, err := sync(run, dir, &out).Do(context.Background())
	if err != nil {
		t.Fatal(err)
	}

	if outcome != Merged {
		t.Errorf("outcome = %d, want Merged", outcome)
	}

	want := []string{
		"git fetch -q --no-tags https://github.com/Meridian59/Meridian59.git master",
		"git rev-parse FETCH_HEAD",
		"git merge-base HEAD " + head,
		"git diff --quiet " + base + " " + head + " -- LICENSE clientd3d/ util/crc.c",
		"git diff --quiet " + base + " " + head + " -- blakserv/ kod/",
		"git checkout -q -B sync/upstream",
		"git merge -q --no-ff --no-commit " + head,
		"git ls-tree -r --name-only HEAD",
		"git ls-files -- LICENSE clientd3d/ util/crc.c",
		"git ls-files",
		"git checkout -q HEAD -- README.md",
		"git checkout -q HEAD -- server/Dockerfile",
		"git rm -q -f --cached -- upstream-only.txt",
		"git clean -fdq",
		"git diff --name-only --diff-filter=U",
		"git add server/Dockerfile",
		"git rev-list --count " + base + ".." + head,
		"git show " + base + ":clientd3d/client.h",
		"git show " + head + ":clientd3d/client.h",
		"git add .changes/unreleased",
		`git commit -q -m "chore(upstream): merge Meridian59/Meridian59@22222222"`,
	}
	if got := run.Calls(); !reflect.DeepEqual(got, want) {
		t.Errorf("commands:\n got %s\nwant %s", strings.Join(got, "\n     "), strings.Join(want, "\n     "))
	}

	if got, want := out.String(), "Merged 12 upstream commits (11111111...22222222).\n"; got != want {
		t.Errorf("said %q, want %q", got, want)
	}

	wantDockerfile := "ARG UPSTREAM=https://github.com/Meridian59/Meridian59.git\n" +
		"ARG UPSTREAM_COMMIT=" + head + "\n\nFROM debian\nARG UPSTREAM_COMMIT\n"
	if got := read(t, dir, "server/Dockerfile"); got != wantDockerfile {
		t.Errorf("server/Dockerfile:\n got %q\nwant %q", got, wantDockerfile)
	}

	wantEntry := "kind: Upstream\n" +
		`body: "Meridian59/Meridian59 [11111111...22222222](https://github.com/Meridian59/Meridian59/compare/` +
		base + "..." + head + `), 12 commits, changing the client and the server."` + "\n" +
		"time: 2026-12-07T08:00:03.000000+00:00\n"
	if got := read(t, dir, ".changes/unreleased/upstream-sync.yaml"); got != wantEntry {
		t.Errorf("changelog entry:\n got %q\nwant %q", got, wantEntry)
	}

	if _, err := os.Stat(filepath.Join(dir, ".changes/unreleased/changed-client-version.yaml")); err == nil {
		t.Error("wrote a client version entry though the version didn't change")
	}

	if _, err := os.Stat(filepath.Join(dir, "upstream-only.txt")); err == nil {
		t.Error("left upstream's file outside the kept paths")
	}
}

func TestSyncSaysWhatChanges(t *testing.T) {
	tests := []struct {
		client, server bool
		changes        string
	}{
		{true, false, "changing the client."},
		{false, true, "changing the server."},
	}
	for _, test := range tests {
		dir := checkout(t)
		if _, err := sync(git(test.client, test.server), dir, &bytes.Buffer{}).Do(context.Background()); err != nil {
			t.Fatal(err)
		}

		if entry := read(t, dir, ".changes/unreleased/upstream-sync.yaml"); !strings.Contains(entry, test.changes) {
			t.Errorf("entry %q doesn't say %q", entry, test.changes)
		}
	}
}

func TestSyncNotesANewClientVersion(t *testing.T) {
	dir := checkout(t)
	run := git(true, false)
	run.Stub("git show "+head, "#define MAJOR_REV 8\n#define MINOR_REV 0\n", nil)

	if _, err := sync(run, dir, &bytes.Buffer{}).Do(context.Background()); err != nil {
		t.Fatal(err)
	}

	want := "kind: Changed\n" +
		"body: The client reports version 8.0 to servers (was 7.37); " +
		"servers built from then on may refuse older clients.\n" +
		"time: 2026-12-07T08:00:03.000000+00:00\n"
	if got := read(t, dir, ".changes/unreleased/changed-client-version.yaml"); got != want {
		t.Errorf("entry:\n got %q\nwant %q", got, want)
	}
}

func TestSyncWithNothingChanged(t *testing.T) {
	dir := checkout(t)
	run := git(false, false)

	var out bytes.Buffer

	outcome, err := sync(run, dir, &out).Do(context.Background())
	if err != nil {
		t.Fatal(err)
	}

	if outcome != Unchanged {
		t.Errorf("outcome = %d, want Unchanged", outcome)
	}

	if got := len(run.Calls()); got != 5 {
		t.Errorf("%d commands, want the 5 that look: %q", got, run.Calls())
	}

	want := "Nothing the client or the server builds from changed upstream since " + base + ".\n"
	if out.String() != want {
		t.Errorf("said %q, want %q", out.String(), want)
	}

	if strings.Contains(read(t, dir, "server/Dockerfile"), head) {
		t.Error("moved the server image")
	}
}

func TestSyncStopsAtConflicts(t *testing.T) {
	dir := checkout(t)
	run := git(true, true)
	run.Stub("git diff --name-only --diff-filter=U", "clientd3d/client.c\nclientd3d/new.c\n", nil)

	var out bytes.Buffer

	outcome, err := sync(run, dir, &out).Do(context.Background())
	if err != nil {
		t.Fatal(err)
	}

	if outcome != Conflicts {
		t.Errorf("outcome = %d, want Conflicts", outcome)
	}

	if got, want := out.String(), "clientd3d/client.c\nclientd3d/new.c\n"; got != want {
		t.Errorf("said %q, want %q", got, want)
	}

	calls := run.Calls()
	if last := calls[len(calls)-1]; last != "git diff --name-only --diff-filter=U" {
		t.Errorf("went on after the conflicts: %q", last)
	}

	if strings.Contains(read(t, dir, "server/Dockerfile"), head) {
		t.Error("moved the server image")
	}
}

func TestSyncFromAnotherRepository(t *testing.T) {
	run := git(false, false)
	s := sync(run, checkout(t), &bytes.Buffer{})

	s.URL = "/tmp/upstream.git"
	if _, err := s.Do(context.Background()); err != nil {
		t.Fatal(err)
	}

	if got, want := run.Calls()[0], "git fetch -q --no-tags /tmp/upstream.git master"; got != want {
		t.Errorf("fetched with %q, want %q", got, want)
	}
}

func TestSyncFailsWhenTheFetchFails(t *testing.T) {
	run := git(true, true)
	run.Stub("git fetch", "", errors.New("exit status 128"))

	if _, err := sync(run, checkout(t), &bytes.Buffer{}).Do(context.Background()); err == nil {
		t.Fatal("no error")
	}
}
