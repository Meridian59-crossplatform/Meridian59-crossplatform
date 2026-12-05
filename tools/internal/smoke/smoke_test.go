package smoke

import (
	"bytes"
	"context"
	"os"
	"path/filepath"
	"reflect"
	"strings"
	"testing"
	"time"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/command/commandtest"
)

// client is a started client that makes its game folder, or doesn't, and
// stays up, or doesn't.
type client struct {
	exited  chan struct{}
	stopped bool
}

func (c *client) Exited() <-chan struct{} { return c.exited }
func (c *client) Stop()                   { c.stopped = true }

type start struct {
	env  []string
	line string
}

// starter starts a client and records how.
func starter(makesFolder, staysUp bool, started *start, c *client) func([]string, string, ...string) (Client, error) {
	return func(env []string, name string, args ...string) (Client, error) {
		*started = start{env, strings.Join(append([]string{name}, args...), "|")}

		c.exited = make(chan struct{})
		if !staysUp {
			close(c.exited)
		}

		if makesFolder {
			home := strings.TrimPrefix(env[0], "MERIDIAN59_HOME=")
			if err := os.MkdirAll(filepath.Join(home, "resource"), 0o755); err != nil {
				return nil, err
			}
		}

		return c, nil
	}
}

// unpacker answers tar by making the package's folder.
func unpacker() *commandtest.Runner {
	run := &commandtest.Runner{}
	run.Handle("tar", func(args []string) (string, error) {
		folder := filepath.Join(args[2], "Meridian59-crossplatform-1.0.0-linux-x86_64")
		if err := os.MkdirAll(folder, 0o755); err != nil {
			return "", err
		}

		return "", os.WriteFile(filepath.Join(folder, "meridian"), nil, 0o755)
	})

	return run
}

func TestTarball(t *testing.T) {
	work := t.TempDir()
	t.Setenv("TMPDIR", work)

	run := unpacker()

	var (
		started start
		c       client
		out     bytes.Buffer
	)

	test := Test{Run: run, Start: starter(true, true, &started, &c), Uptime: time.Millisecond, Stdout: &out}
	if err := test.Do(context.Background(), "dist/client.tar.xz"); err != nil {
		t.Fatal(err)
	}

	calls := run.Calls()
	if len(calls) != 1 || !strings.HasPrefix(calls[0], "tar -C "+work) ||
		!strings.HasSuffix(calls[0], " -xJf dist/client.tar.xz") {
		t.Errorf("commands = %q", calls)
	}

	dir := strings.Fields(calls[0])[2]

	wantLine := "xvfb-run|-a|-s|-screen 0 1280x1024x24|" + dir + "/Meridian59-crossplatform-1.0.0-linux-x86_64/meridian"
	if started.line != wantLine {
		t.Errorf("started %q, want %q", started.line, wantLine)
	}

	wantEnv := []string{"MERIDIAN59_HOME=" + dir + "/home", "GDK_BACKEND=x11", "LIBGL_ALWAYS_SOFTWARE=1"}
	if !reflect.DeepEqual(started.env, wantEnv) {
		t.Errorf("environment %q, want %q", started.env, wantEnv)
	}

	if !c.stopped {
		t.Error("left the client running")
	}

	if out.String() != "The client started and made its game folder.\n" {
		t.Errorf("said %q", out.String())
	}
}

func TestDiskImage(t *testing.T) {
	t.Setenv("TMPDIR", t.TempDir())

	run := &commandtest.Runner{}

	var (
		started start
		c       client
	)

	test := Test{Run: run, Start: starter(true, true, &started, &c), Uptime: time.Millisecond, Stdout: &bytes.Buffer{}}
	if err := test.Do(context.Background(), "dist/client.dmg"); err != nil {
		t.Fatal(err)
	}

	calls := run.Calls()
	if len(calls) != 2 {
		t.Fatalf("commands = %q", calls)
	}

	mount := strings.Fields(calls[0])[5]

	want := []string{
		"hdiutil attach -quiet -nobrowse -mountpoint " + mount + " dist/client.dmg",
		"hdiutil detach -quiet -force " + mount,
	}
	if !reflect.DeepEqual(calls, want) {
		t.Errorf("commands:\n got %q\nwant %q", calls, want)
	}

	if want := mount + "/Meridian 59.app/Contents/MacOS/meridian"; started.line != want {
		t.Errorf("started %q, want %q", started.line, want)
	}

	if len(started.env) != 1 {
		t.Errorf("environment %q", started.env)
	}
}

func TestFailures(t *testing.T) {
	tests := []struct {
		name                 string
		pkg                  string
		makesFolder, staysUp bool
		message              string
	}{
		{"exits early", "client.tar.xz", true, false, "the client exited within 10 seconds"},
		{"no game folder", "client.tar.xz", false, true, "the client didn't make its game folder"},
		{"unknown package", "client.zip", true, true, "unknown package: client.zip"},
	}
	for _, test := range tests {
		t.Setenv("TMPDIR", t.TempDir())

		var (
			started start
			c       client
		)

		smoke := Test{
			Run: unpacker(), Start: starter(test.makesFolder, test.staysUp, &started, &c),
			Uptime: 10 * time.Second, Stdout: &bytes.Buffer{},
		}
		if test.staysUp {
			smoke.Uptime = time.Millisecond
		}

		err := smoke.Do(context.Background(), test.pkg)
		if err == nil || err.Error() != test.message {
			t.Errorf("%s: error = %v, want %s", test.name, err, test.message)
		}
	}
}

func TestStartAndStop(t *testing.T) {
	marker := filepath.Join(t.TempDir(), "started")

	c, err := Start([]string{"MARKER=" + marker}, "sh", "-c", `: > "$MARKER"; exec sleep 60`)
	if err != nil {
		t.Fatal(err)
	}

	for i := 0; ; i++ {
		if _, err := os.Stat(marker); err == nil {
			break
		}

		if i == 500 {
			t.Fatal("the program didn't start")
		}

		time.Sleep(10 * time.Millisecond)
	}

	select {
	case <-c.Exited():
		t.Fatal("exited by itself")
	default:
	}

	c.Stop()

	select {
	case <-c.Exited():
	default:
		t.Error("Stop returned before the program exited")
	}
}
