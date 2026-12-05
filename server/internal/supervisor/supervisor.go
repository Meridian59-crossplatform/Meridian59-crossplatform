// Package supervisor runs blakserv as the container's main process: it
// starts the server, shows its logs, makes a new game's first account, and
// saves the game when the container is stopped.
package supervisor

import (
	"context"
	"errors"
	"fmt"
	"io"
	"os"
	"os/exec"
	"os/signal"
	"path/filepath"
	"strings"
	"syscall"
	"time"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/server/internal/config"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/server/internal/logtail"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/server/internal/maintenance"
)

// Server is a blakserv to run.
type Server struct {
	// Name starts this program's own lines among the server's logs.
	Name string
	// Root is the folder with blakserv, its configuration and its game.
	Root string
	// Port is the server's maintenance port.
	Port maintenance.Port
	// Account and Password are the account a new game (one with nothing
	// saved) gets, with one character slot; an empty Account makes none.
	Account, Password string
	// LoginsPerAddress, when not empty, is how many logins the server takes
	// from one address.
	LoginsPerAddress string
	// Attempts is how many times, a Pause apart, the maintenance port of a
	// starting server is tried before giving up on the first account.
	Attempts int
	Pause    time.Duration
	// Stdout takes the server's logs and Stderr this program's complaints.
	Stdout, Stderr io.Writer
}

const (
	// signalBacklog is how many signals wait while one is handled.
	signalBacklog = 32
	// logInterval is how often the server's logs are looked at.
	logInterval = 250 * time.Millisecond
	// signalStatus is added to a signal's number for the exit status of a
	// server the signal ended, as shells do.
	signalStatus = 128
)

// Run runs the server until it exits and returns its exit status, 128 plus
// the signal's number when a signal ended it.
//
// SIGTERM and SIGINT, which stop a container, save the game: the server gets
// the maintenance command to save and exit, and Run waits for it. A server
// that doesn't take commands yet runs on, without its first account, until
// it's stopped again or killed. SIGHUP, SIGQUIT, SIGUSR1 and SIGUSR2 are
// passed on to the server. As process 1, Run also reaps the processes the
// container leaves orphaned.
func (s Server) Run() (int, error) {
	if err := s.limitLogins(); err != nil {
		return 0, err
	}

	_, err := os.Lstat(filepath.Join(s.Root, "savegame", "lastsave.txt"))
	newGame := err != nil

	// Before the server starts, so its exit can't be missed.
	signals := make(chan os.Signal, signalBacklog)

	signal.Notify(signals, syscall.SIGCHLD, syscall.SIGTERM, syscall.SIGINT,
		syscall.SIGHUP, syscall.SIGQUIT, syscall.SIGUSR1, syscall.SIGUSR2)
	defer signal.Stop(signals)

	process, err := s.start()
	if err != nil {
		return 0, err
	}

	lastLogs := s.followLogs()

	first := s.firstAccount(newGame)
	defer first.cancel()

	return s.supervise(process, signals, first, lastLogs)
}

// limitLogins writes LoginsPerAddress, when there is one, to the server's
// configuration.
func (s Server) limitLogins() error {
	if s.LoginsPerAddress == "" {
		return nil
	}

	return config.Edit(filepath.Join(s.Root, "blakserv.cfg"), func(text string) string {
		return config.Set(text, "Login", "MaxPerIPAddress", s.LoginsPerAddress)
	})
}

// start starts the server. It is never waited for with cmd.Wait: reap
// collects it with every other child.
func (s Server) start() (*os.Process, error) {
	cmd := exec.Command(filepath.Join(s.Root, "blakserv")) //nolint:gosec // the image's own server, under Root
	cmd.Dir = s.Root

	cmd.Stdout, cmd.Stderr = os.Stdout, os.Stderr
	if err := cmd.Start(); err != nil {
		return nil, fmt.Errorf("starting the server: %w", err)
	}

	return cmd.Process, nil
}

// followLogs copies the server's logs, which it writes to files, to Stdout
// until the function it returns is called, which waits for the last of them.
func (s Server) followLogs() (last func()) {
	following, stop := context.WithCancel(context.Background())
	done := make(chan struct{})

	go func() {
		logtail.New(filepath.Join(s.Root, "channel", "*.txt"), s.Stdout).Follow(following, logInterval)
		close(done)
	}()

	return func() {
		stop()
		<-done
	}
}

// account is the making of a new game's first account, beside the server.
type account struct {
	// cancel gives up on it.
	cancel context.CancelFunc
	// done is closed when it's over, with or without an account.
	done <-chan struct{}
	// failed gets what kept the server from taking the commands.
	failed <-chan error
}

// firstAccount makes the first account of a new game, when one is asked for.
func (s Server) firstAccount(newGame bool) account {
	creating, cancel := context.WithCancel(context.Background())
	done := make(chan struct{})
	failed := make(chan error, 1)

	go func() {
		defer close(done)

		if newGame && s.Account != "" {
			if err := s.createAccount(creating); err != nil {
				failed <- err
			}
		}
	}()

	return account{cancel: cancel, done: done, failed: failed}
}

// supervise handles signals until the server has exited, and returns its
// exit status. A first account that couldn't be made kills the server.
func (s Server) supervise(
	process *os.Process, signals <-chan os.Signal, first account, lastLogs func(),
) (int, error) {
	var stopping chan struct{}

	for {
		select {
		case sig := <-signals:
			switch sig {
			case syscall.SIGCHLD:
				if status, exited := reap(process.Pid); exited {
					lastLogs()

					return status, nil
				}
			case syscall.SIGTERM, syscall.SIGINT:
				if stopping == nil {
					stopping = s.stop(first)
				}
			default:
				_ = process.Signal(sig)
			}
		case <-stopping:
			// A server that didn't take the command, as one that is still
			// starting, runs on and can be told again.
			stopping = nil
		case err := <-first.failed:
			_ = process.Kill()

			lastLogs()

			return 0, err
		}
	}
}

// stop saves the game and stops the server once the first account is out of
// the way: one conversation with the server at a time. The channel it
// returns is closed when the server has been told, or couldn't be.
func (s Server) stop(first account) chan struct{} {
	done := make(chan struct{})

	go func() {
		defer close(done)

		first.cancel()
		<-first.done
		s.saveAndStop()
	}()

	return done
}

// createAccount makes the first account once the server takes maintenance
// commands, and saves the game with it.
func (s Server) createAccount(ctx context.Context) error {
	conn, err := s.Port.Dial(ctx, s.Attempts, s.Pause)
	if ctx.Err() != nil {
		if conn != nil {
			_ = conn.Close()
		}

		return nil
	}

	if err != nil {
		return errors.New("the server didn't open its maintenance port")
	}

	defer func() { _ = conn.Close() }()

	reply, _ := conn.Send("create automated " + s.Account + " " + s.Password)

	if ctx.Err() != nil {
		return nil
	}

	if !strings.Contains(reply, "Created account") {
		fmt.Fprintf(s.Stderr, "%s: couldn't create the account %s: %s\n",
			s.Name, s.Account, strings.TrimRight(reply, "\n"))

		return nil
	}

	_, _ = conn.Send("save game")

	fmt.Fprintf(s.Stdout, "%s: created the account %s\n", s.Name, s.Account)

	return nil
}

// saveAndStop tells the server to save the game and exit by itself.
func (s Server) saveAndStop() {
	conn, err := s.Port.Dial(context.Background(), 1, 0)
	if err != nil {
		return
	}

	defer func() { _ = conn.Close() }()

	_, _ = conn.Send("terminate save")
}

// reap collects every child that has exited, the orphans process 1 inherits
// included, and reports whether the server was among them and its status.
func reap(server int) (status int, exited bool) {
	for {
		var wait syscall.WaitStatus

		pid, err := syscall.Wait4(-1, &wait, syscall.WNOHANG, nil)
		if err == syscall.EINTR {
			continue
		}

		if err != nil || pid <= 0 {
			return status, exited
		}

		if pid != server {
			continue
		}

		switch {
		case wait.Exited():
			status, exited = wait.ExitStatus(), true
		case wait.Signaled():
			status, exited = signalStatus+int(wait.Signal()), true
		}
	}
}
