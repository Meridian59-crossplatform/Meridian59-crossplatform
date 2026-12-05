package supervisor

import (
	"bytes"
	"os"
	"path/filepath"
	"reflect"
	"strings"
	"sync"
	"syscall"
	"testing"
	"time"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/server/internal/maintenance"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/server/internal/maintenance/maintenancetest"
)

// output is what the server's logs and this program's lines are written to,
// from several goroutines.
type output struct {
	mu  sync.Mutex
	buf bytes.Buffer
}

func (o *output) Write(p []byte) (int, error) {
	o.mu.Lock()
	defer o.mu.Unlock()

	return o.buf.Write(p)
}

func (o *output) String() string {
	o.mu.Lock()
	defer o.mu.Unlock()

	return o.buf.String()
}

// game is a server's folder with a shell script for blakserv, and its
// maintenance port. The script logs that it started and runs until the file
// stop appears, which the command "terminate save" makes; then it exits with
// status 7.
type game struct {
	t              *testing.T
	root           string
	port           *maintenancetest.Port
	server         Server
	stdout, stderr *output
}

const waits = `#!/bin/sh
echo "server started" >> channel/log.txt
while [ ! -e stop ]; do sleep 0.02; done
echo "server saved" >> channel/log.txt
exit 7
`

func newGame(t *testing.T, script string) *game {
	t.Helper()

	root := t.TempDir()
	for _, dir := range []string{"channel", "savegame"} {
		if err := os.Mkdir(filepath.Join(root, dir), 0o755); err != nil {
			t.Fatal(err)
		}
	}

	if err := os.WriteFile(filepath.Join(root, "blakserv"), []byte(script), 0o755); err != nil {
		t.Fatal(err)
	}

	cfg := []byte("[Login]\nMaxPerIPAddress      3\n")
	if err := os.WriteFile(filepath.Join(root, "blakserv.cfg"), cfg, 0o644); err != nil {
		t.Fatal(err)
	}

	g := &game{t: t, root: root, stdout: &output{}, stderr: &output{}}
	g.port = &maintenancetest.Port{Reply: func(command string) string {
		switch {
		case strings.HasPrefix(command, "create automated "):
			return "Created account 1.\r\n"
		case command == "terminate save":
			if err := os.WriteFile(filepath.Join(root, "stop"), nil, 0o644); err != nil {
				t.Error(err)
			}
		}

		return ""
	}}

	address, err := g.port.Listen()
	if err != nil {
		t.Fatal(err)
	}

	t.Cleanup(func() { _ = g.port.Close() })

	g.server = Server{
		Name: "m59server", Root: root,
		Port:    maintenance.Port{Address: address, Quiet: 50 * time.Millisecond},
		Account: "tester", Password: "secret",
		Attempts: 100, Pause: 10 * time.Millisecond,
		Stdout: g.stdout, Stderr: g.stderr,
	}

	return g
}

type result struct {
	status int
	err    error
}

func (g *game) run() <-chan result {
	done := make(chan result, 1)

	go func() {
		status, err := g.server.Run()
		done <- result{status, err}
	}()

	return done
}

// until waits for ok, which a running server makes true soon.
func (g *game) until(what string, ok func() bool) {
	g.t.Helper()

	for i := 0; !ok(); i++ {
		if i == 1000 {
			g.t.Fatalf("%s: never; output %q, complaints %q", what, g.stdout.String(), g.stderr.String())
		}

		time.Sleep(10 * time.Millisecond)
	}
}

func (g *game) exit(done <-chan result) result {
	g.t.Helper()

	select {
	case r := <-done:
		return r
	case <-time.After(20 * time.Second):
		g.t.Fatalf("the server is still running; output %q", g.stdout.String())

		return result{}
	}
}

func signalSelf(t *testing.T, sig syscall.Signal) {
	t.Helper()

	if err := syscall.Kill(os.Getpid(), sig); err != nil {
		t.Fatal(err)
	}
}

func TestANewGameGetsItsAccountAndStoppingSavesIt(t *testing.T) {
	for _, sig := range []syscall.Signal{syscall.SIGTERM, syscall.SIGINT} {
		g := newGame(t, waits)
		done := g.run()
		g.until("the account", func() bool { return strings.Contains(g.stdout.String(), "created the account") })
		signalSelf(t, sig)

		r := g.exit(done)
		if r.err != nil || r.status != 7 {
			t.Errorf("%v: Run = %d, %v; want the server's status 7", sig, r.status, r.err)
		}

		want := []string{"create automated tester secret", "save game", "terminate save"}
		if got := g.port.Commands(); !reflect.DeepEqual(got, want) {
			t.Errorf("%v: the server got %q, want %q", sig, got, want)
		}

		for _, line := range []string{"server started\n", "m59server: created the account tester\n", "server saved\n"} {
			if !strings.Contains(g.stdout.String(), line) {
				t.Errorf("%v: the output %q lacks %q", sig, g.stdout.String(), line)
			}
		}
	}
}

func TestStoppingAServerThatIsStillStarting(t *testing.T) {
	g := newGame(t, waits)
	address := g.server.Port.Address
	_ = g.port.Close()
	g.server.Attempts, g.server.Pause = 1000, 20*time.Millisecond
	done := g.run()
	g.until("the server's start", func() bool { return strings.Contains(g.stdout.String(), "server started") })
	// The port isn't open yet: the server can't be told to stop, and runs on.
	signalSelf(t, syscall.SIGTERM)

	select {
	case r := <-done:
		t.Fatalf("Run = %d, %v while the server runs", r.status, r.err)
	case <-time.After(200 * time.Millisecond):
	}
	// Once it opens, the server isn't asked for an account any more, and
	// another signal stops it.
	if err := g.port.ListenOn(address); err != nil {
		t.Skip(err)
	}

	time.Sleep(100 * time.Millisecond)
	signalSelf(t, syscall.SIGTERM)

	if r := g.exit(done); r.err != nil || r.status != 7 {
		t.Errorf("Run = %d, %v; want 7", r.status, r.err)
	}

	if got, want := g.port.Commands(), []string{"terminate save"}; !reflect.DeepEqual(got, want) {
		t.Errorf("the server got %q, want %q", got, want)
	}
}

func TestASavedGameGetsNoAccount(t *testing.T) {
	g := newGame(t, waits)
	if err := os.WriteFile(filepath.Join(g.root, "savegame", "lastsave.txt"), nil, 0o644); err != nil {
		t.Fatal(err)
	}

	done := g.run()
	g.until("the server's start", func() bool { return strings.Contains(g.stdout.String(), "server started") })
	signalSelf(t, syscall.SIGTERM)

	if r := g.exit(done); r.err != nil || r.status != 7 {
		t.Errorf("Run = %d, %v; want 7", r.status, r.err)
	}

	if got, want := g.port.Commands(), []string{"terminate save"}; !reflect.DeepEqual(got, want) {
		t.Errorf("the server got %q, want %q", got, want)
	}
}

func TestNoAccountWhenNoneIsNamed(t *testing.T) {
	g := newGame(t, "#!/bin/sh\nsleep 0.3\nexit 3\n")

	g.server.Account = ""
	if r := g.exit(g.run()); r.err != nil || r.status != 3 {
		t.Errorf("Run = %d, %v; want the server's status 3", r.status, r.err)
	}

	if got := g.port.Commands(); len(got) != 0 {
		t.Errorf("the server got %q", got)
	}
}

func TestAnAccountTheServerRefuses(t *testing.T) {
	g := newGame(t, waits)
	g.port.Reply = func(command string) string {
		if command == "terminate save" {
			_ = os.WriteFile(filepath.Join(g.root, "stop"), nil, 0o644)

			return ""
		}

		return "Account name tester already exists\r\n"
	}
	done := g.run()
	g.until("the complaint", func() bool { return g.stderr.String() != "" })

	want := "m59server: couldn't create the account tester: Account name tester already exists\n"
	if got := g.stderr.String(); got != want {
		t.Errorf("complained %q, want %q", got, want)
	}

	signalSelf(t, syscall.SIGTERM)
	g.exit(done)

	commands := []string{"create automated tester secret", "terminate save"}
	if got := g.port.Commands(); !reflect.DeepEqual(got, commands) {
		t.Errorf("the server got %q, want %q", got, commands)
	}
}

func TestAServerThatNeverOpensItsPort(t *testing.T) {
	g := newGame(t, waits)
	_ = g.port.Close()
	g.server.Attempts, g.server.Pause = 3, time.Millisecond

	r := g.exit(g.run())
	if r.err == nil || r.err.Error() != "the server didn't open its maintenance port" {
		t.Errorf("Run = %d, %v", r.status, r.err)
	}
}

func TestOtherSignalsArePassedOn(t *testing.T) {
	g := newGame(t, "#!/bin/sh\ntrap 'exit 9' USR1\necho \"server started\" >> channel/log.txt\n"+
		"while :; do sleep 0.02; done\n")
	g.server.Account = ""
	done := g.run()
	g.until("the server's start", func() bool { return strings.Contains(g.stdout.String(), "server started") })
	signalSelf(t, syscall.SIGUSR1)

	if r := g.exit(done); r.err != nil || r.status != 9 {
		t.Errorf("Run = %d, %v; want 9", r.status, r.err)
	}
}

func TestAKilledServersStatus(t *testing.T) {
	g := newGame(t, "#!/bin/sh\nkill -KILL $$\n")

	g.server.Account = ""
	if r := g.exit(g.run()); r.err != nil || r.status != 137 {
		t.Errorf("Run = %d, %v; want 137", r.status, r.err)
	}
}

func TestLoginsPerAddress(t *testing.T) {
	g := newGame(t, "#!/bin/sh\nexit 0\n")
	g.server.Account = ""

	g.server.LoginsPerAddress = "50"
	if r := g.exit(g.run()); r.err != nil || r.status != 0 {
		t.Errorf("Run = %d, %v", r.status, r.err)
	}

	cfg, err := os.ReadFile(filepath.Join(g.root, "blakserv.cfg"))
	if err != nil {
		t.Fatal(err)
	}

	if want := "[Login]\nMaxPerIPAddress                50\n"; string(cfg) != want {
		t.Errorf("blakserv.cfg = %q, want %q", cfg, want)
	}
}

func TestWithoutAServer(t *testing.T) {
	g := newGame(t, waits)
	if err := os.Remove(filepath.Join(g.root, "blakserv")); err != nil {
		t.Fatal(err)
	}

	if _, err := g.server.Run(); err == nil {
		t.Error("no error")
	}
}
