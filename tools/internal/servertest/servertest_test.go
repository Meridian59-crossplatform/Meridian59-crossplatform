package servertest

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

// server answers docker as a working image does: healthy at the second look,
// with these files exported.
func server(exported ...string) *commandtest.Runner {
	run := &commandtest.Runner{}
	looks := 0

	run.Handle("docker inspect", func([]string) (string, error) {
		looks++
		if looks < 2 {
			return "starting\n", nil
		}

		return "healthy\n", nil
	})

	started := false

	run.Handle("docker start", func([]string) (string, error) {
		started = true

		return "", nil
	})
	run.Handle("docker logs", func([]string) (string, error) {
		logs := "m59server: created the account tester\n"
		if started {
			logs += "LoadAll loaded game 1234\n"
		}

		return logs, nil
	})
	run.Stub("docker exec", "Name  Act Ver Sess Port      Where\nMaintenance  0  0  1  127.0.0.1\n", nil)
	run.Handle("docker run --rm", func(args []string) (string, error) {
		for i, arg := range args {
			if arg != "-v" {
				continue
			}

			out := strings.TrimSuffix(args[i+1], ":/out")
			for _, name := range exported {
				if err := os.WriteFile(filepath.Join(out, name), nil, 0o644); err != nil {
					return "", err
				}
			}
		}

		return "", nil
	})

	return run
}

func check(run *commandtest.Runner, stdout, stderr *bytes.Buffer, slept *int) Test {
	return Test{
		Run: run, Image: "blakserv:test", Name: "blakserv-test-1", User: "1000:1000",
		Sleep:  func(time.Duration) { *slept++ },
		Stdout: stdout, Stderr: stderr,
	}
}

func TestAWorkingImage(t *testing.T) {
	work := t.TempDir()
	t.Setenv("TMPDIR", work)

	run := server("rsc0000.rsc", "tos.roo")

	var stdout, stderr bytes.Buffer

	slept := 0
	if err := check(run, &stdout, &stderr, &slept).Do(context.Background()); err != nil {
		t.Fatal(err)
	}

	got := run.Calls()
	for i, call := range got {
		got[i] = strings.ReplaceAll(call, work, "$TMPDIR")
	}

	out := ""

	for _, call := range got {
		if strings.HasPrefix(call, "docker run --rm") {
			out = strings.TrimSuffix(strings.Fields(call)[6], ":/out")
		}
	}

	want := []string{
		"docker run -d --name blakserv-test-1 -v blakserv-test-1:/m59/savegame " +
			"-e M59_ACCOUNT=tester -e M59_PASSWORD=tester blakserv:test",
		"docker inspect -f {{.State.Health.Status}} blakserv-test-1",
		"docker inspect -f {{.State.Health.Status}} blakserv-test-1",
		"docker logs blakserv-test-1",
		"docker exec blakserv-test-1 /m59/m59server admin who",
		"docker run --rm --user 1000:1000 -v " + out + ":/out blakserv:test export-resources",
		"docker stop blakserv-test-1",
		"docker start blakserv-test-1",
		"docker logs blakserv-test-1",
		"docker rm -f blakserv-test-1",
		"docker volume rm blakserv-test-1",
	}
	if !reflect.DeepEqual(got, want) {
		t.Errorf("commands:\n got %s\nwant %s", strings.Join(got, "\n     "), strings.Join(want, "\n     "))
	}

	if !strings.HasPrefix(out, "$TMPDIR/") {
		t.Errorf("exported into %s, outside the temporary folder", out)
	}

	if stdout.String() != "The server image works.\n" {
		t.Errorf("said %q", stdout.String())
	}

	if slept != 1 {
		t.Errorf("waited %d times, want 1", slept)
	}

	if left, _ := os.ReadDir(work); len(left) != 0 {
		t.Errorf("left %d entries in the temporary folder", len(left))
	}
}

func TestFailures(t *testing.T) {
	tests := []struct {
		name    string
		breakIt func(*commandtest.Runner)
		files   []string
		message string
	}{
		{
			"never healthy",
			func(run *commandtest.Runner) { run.Stub("docker inspect", "unhealthy\n", nil) },
			[]string{"a.rsc", "a.roo"}, "the server didn't become healthy",
		},
		{
			"no account",
			func(run *commandtest.Runner) { run.Stub("docker logs", "LoadAll loaded game\n", nil) },
			[]string{"a.rsc", "a.roo"}, "the server didn't make its first account",
		},
		{
			"no maintenance port",
			func(run *commandtest.Runner) { run.Stub("docker exec", "", errors.New("exit status 1")) },
			[]string{"a.rsc", "a.roo"}, "the maintenance port doesn't answer",
		},
		{"no rooms", func(*commandtest.Runner) {}, []string{"a.rsc"}, "export-resources wrote no .roo files"},
		{"no strings", func(*commandtest.Runner) {}, []string{"a.roo"}, "export-resources wrote no .rsc files"},
		{
			"game not loaded",
			func(run *commandtest.Runner) { run.Stub("docker logs", "created the account tester\n", nil) },
			[]string{"a.rsc", "a.roo"}, "the server didn't load its saved game",
		},
	}
	for _, test := range tests {
		t.Setenv("TMPDIR", t.TempDir())

		run := server(test.files...)
		test.breakIt(run)

		var stdout, stderr bytes.Buffer

		slept := 0

		err := check(run, &stdout, &stderr, &slept).Do(context.Background())
		if err == nil || err.Error() != test.message {
			t.Errorf("%s: error = %v, want %s", test.name, err, test.message)
		}

		calls := run.Calls()
		if n := len(calls); n < 2 || calls[n-2] != "docker rm -f blakserv-test-1" ||
			calls[n-1] != "docker volume rm blakserv-test-1" {
			t.Errorf("%s: didn't remove the container and the volume: %q", test.name, calls)
		}

		if stdout.Len() != 0 {
			t.Errorf("%s: said %q", test.name, stdout.String())
		}
	}
}

func TestGivesUpAfterTwoMinutes(t *testing.T) {
	t.Setenv("TMPDIR", t.TempDir())

	run := server()
	run.Stub("docker inspect", "starting\n", nil)
	run.Stub("docker logs", "the server's own log\n", nil)

	var stdout, stderr bytes.Buffer

	slept := 0
	if err := check(run, &stdout, &stderr, &slept).Do(context.Background()); err == nil {
		t.Fatal("no error")
	}

	if slept != 60 {
		t.Errorf("waited %d times, want 60", slept)
	}

	if stderr.String() != "the server's own log\n" {
		t.Errorf("the logs shown: %q", stderr.String())
	}
}
