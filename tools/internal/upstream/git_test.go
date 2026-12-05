package upstream

import (
	"bytes"
	"context"
	"os"
	"os/exec"
	"path/filepath"
	"reflect"
	"strings"
	"testing"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/command"
)

// repository is a git repository to prepare in a test.
type repository struct {
	t   *testing.T
	dir string
}

func (r repository) git(args ...string) string {
	r.t.Helper()

	cmd := exec.Command("git", args...)
	cmd.Dir = r.dir

	out, err := cmd.CombinedOutput()
	if err != nil {
		r.t.Fatalf("git %s: %v\n%s", strings.Join(args, " "), err, out)
	}

	return strings.TrimSpace(string(out))
}

func (r repository) write(name, text string) {
	r.t.Helper()

	path := filepath.Join(r.dir, name)
	if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
		r.t.Fatal(err)
	}

	if err := os.WriteFile(path, []byte(text), 0o644); err != nil {
		r.t.Fatal(err)
	}
}

func (r repository) commit(message string) {
	r.t.Helper()
	r.git("add", "-A")
	r.git("commit", "-q", "-m", message)
}

// repositories makes an upstream and a fork of it that keeps LICENSE and
// clientd3d/, builds its server image from blakserv/, and has its own
// README.md. Upstream then moves on in kept and other paths.
func repositories(t *testing.T) (upstream, fork repository) {
	t.Helper()

	if _, err := exec.LookPath("git"); err != nil {
		t.Skip("no git")
	}

	for name, value := range map[string]string{
		"GIT_AUTHOR_NAME": "Test", "GIT_AUTHOR_EMAIL": "test@example.test",
		"GIT_COMMITTER_NAME": "Test", "GIT_COMMITTER_EMAIL": "test@example.test",
		"GIT_CONFIG_GLOBAL": os.DevNull, "GIT_CONFIG_SYSTEM": os.DevNull,
	} {
		t.Setenv(name, value)
	}

	root := t.TempDir()
	upstream = repository{t, filepath.Join(root, "upstream")}

	fork = repository{t, filepath.Join(root, "fork")}
	if err := os.Mkdir(upstream.dir, 0o755); err != nil {
		t.Fatal(err)
	}

	upstream.git("init", "-q", "-b", "master")
	upstream.write("LICENSE", "GPL\n")
	upstream.write("README.md", "upstream's\n")
	upstream.write("clientd3d/client.h", "#define MAJOR_REV 7   /* Major */\n#define MINOR_REV 37  /* Minor */\n")
	upstream.write("clientd3d/client.c", "one\ntwo\nthree\n")
	upstream.write("blakserv/main.c", "server\n")
	upstream.write("doc/readme.txt", "docs\n")
	upstream.commit("first")

	repository{t, root}.git("clone", "-q", upstream.dir, fork.dir)
	fork.git("rm", "-r", "-q", "blakserv", "doc")
	fork.write("README.md", "the fork's\n")
	fork.write(".github/upstream-paths.txt", "# Kept.\nLICENSE\nclientd3d/\n")
	fork.write("server/upstream-paths.txt", "# The server's.\nblakserv/\n")
	fork.write("server/Dockerfile", "ARG UPSTREAM_COMMIT="+upstream.git("rev-parse", "HEAD")+"\nFROM scratch\n")
	fork.commit("fork")

	upstream.write("README.md", "upstream's, changed\n")
	upstream.write("clientd3d/client.c", "one\nupstream's two\nthree\n")
	upstream.write("clientd3d/client.h", "#define MAJOR_REV 8   /* Major */\n#define MINOR_REV 1  /* Minor */\n")
	upstream.write("clientd3d/new.c", "new\n")
	upstream.write("blakserv/main.c", "server, changed\n")
	upstream.write("tools/new tool.txt", "new, outside the kept paths\n")
	upstream.commit("second")
	upstream.write("doc/readme.txt", "docs, changed\n")
	upstream.commit("third")

	return upstream, fork
}

func TestSyncWithGit(t *testing.T) {
	upstream, fork := repositories(t)
	head := upstream.git("rev-parse", "HEAD")

	var out bytes.Buffer

	s := Sync{Run: command.Exec{Dir: fork.dir}, Dir: fork.dir, URL: upstream.dir, Stdout: &out}

	outcome, err := s.Do(context.Background())
	if err != nil {
		t.Fatal(err)
	}

	if outcome != Merged {
		t.Fatalf("outcome = %d, want Merged; said %q", outcome, out.String())
	}

	if want := "Merged 2 upstream commits"; !strings.HasPrefix(out.String(), want) {
		t.Errorf("said %q, want %s", out.String(), want)
	}

	if status := fork.git("status", "--porcelain"); status != "" {
		t.Errorf("left uncommitted:\n%s", status)
	}

	if branch := fork.git("branch", "--show-current"); branch != "sync/upstream" {
		t.Errorf("on branch %s", branch)
	}

	if parents := strings.Fields(fork.git("log", "-1", "--format=%P")); len(parents) != 2 || parents[1] != head {
		t.Errorf("the commit's parents are %q, want a merge of %s", parents, head)
	}

	wantFiles := []string{
		".changes/unreleased/changed-client-version.yaml",
		".changes/unreleased/upstream-sync.yaml",
		".github/upstream-paths.txt",
		"LICENSE",
		"README.md",
		"clientd3d/client.c",
		"clientd3d/client.h",
		"clientd3d/new.c",
		"server/Dockerfile",
		"server/upstream-paths.txt",
	}
	if files := strings.Split(fork.git("ls-files"), "\n"); !reflect.DeepEqual(files, wantFiles) {
		t.Errorf("files:\n got %q\nwant %q", files, wantFiles)
	}

	for name, want := range map[string]string{
		"README.md":          "the fork's\n",
		"clientd3d/client.c": "one\nupstream's two\nthree\n",
		"server/Dockerfile":  "ARG UPSTREAM_COMMIT=" + head + "\nFROM scratch\n",
	} {
		if got := read(t, fork.dir, name); got != want {
			t.Errorf("%s = %q, want %q", name, got, want)
		}
	}

	entry := read(t, fork.dir, ".changes/unreleased/upstream-sync.yaml")
	if !strings.Contains(entry, ", 2 commits, changing the client and the server.") {
		t.Errorf("entry = %q", entry)
	}

	entry = read(t, fork.dir, ".changes/unreleased/changed-client-version.yaml")
	if !strings.Contains(entry, "version 8.1 to servers (was 7.37)") {
		t.Errorf("entry = %q", entry)
	}
}

func TestSyncWithGitConflict(t *testing.T) {
	upstream, fork := repositories(t)
	fork.write("clientd3d/client.c", "one\nthe fork's two\nthree\n")
	fork.commit("the fork's change")
	before := read(t, fork.dir, "server/Dockerfile")

	var out bytes.Buffer

	s := Sync{Run: command.Exec{Dir: fork.dir}, Dir: fork.dir, URL: upstream.dir, Stdout: &out}

	outcome, err := s.Do(context.Background())
	if err != nil {
		t.Fatal(err)
	}

	if outcome != Conflicts {
		t.Errorf("outcome = %d, want Conflicts", outcome)
	}

	if out.String() != "clientd3d/client.c\n" {
		t.Errorf("said %q", out.String())
	}

	if read(t, fork.dir, "server/Dockerfile") != before {
		t.Error("moved the server image")
	}

	if got := read(t, fork.dir, "README.md"); got != "the fork's\n" {
		t.Errorf("README.md = %q", got)
	}
}

func TestSyncWithGitNothingChanged(t *testing.T) {
	upstream, fork := repositories(t)
	upstream.git("reset", "-q", "--hard", "HEAD~2")
	upstream.write("doc/readme.txt", "docs only\n")
	upstream.commit("docs")

	var out bytes.Buffer

	s := Sync{Run: command.Exec{Dir: fork.dir}, Dir: fork.dir, URL: upstream.dir, Stdout: &out}

	outcome, err := s.Do(context.Background())
	if err != nil {
		t.Fatal(err)
	}

	if outcome != Unchanged {
		t.Errorf("outcome = %d, want Unchanged", outcome)
	}

	if branch := fork.git("branch", "--show-current"); branch != "master" {
		t.Errorf("on branch %s", branch)
	}
}
