// Package smoke starts a packaged client once, to see that it runs at all.
package smoke

import (
	"context"
	"errors"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"syscall"
	"time"
)

// runner runs tar and hdiutil.
type runner interface {
	Run(ctx context.Context, name string, args ...string) error
}

// Client is a started client.
type Client interface {
	// Exited is closed when the client has exited.
	Exited() <-chan struct{}
	// Stop ends the client and waits for it.
	Stop()
}

// Test is one start of a packaged client.
type Test struct {
	// Run runs the programs that unpack the package.
	Run runner
	// Start starts the client with these variables added to the environment.
	Start func(env []string, name string, args ...string) (Client, error)
	// Uptime is how long the client has to stay up.
	Uptime time.Duration
	// Stdout takes the result.
	Stdout io.Writer
}

// Do starts the client from a package, a .tar.xz or a .dmg, on an empty game
// folder: it must make the folder and stay up, showing that the game's
// resources are missing.
func (t Test) Do(ctx context.Context, pkg string) error {
	work, err := os.MkdirTemp("", "smoke-test-")
	if err != nil {
		return fmt.Errorf("work folder: %w", err)
	}

	defer func() { _ = os.RemoveAll(work) }()

	unpacked, err := t.unpack(ctx, pkg, work)
	if err != nil {
		return err
	}

	defer unpacked.release()

	home := filepath.Join(work, "home")
	env := append([]string{"MERIDIAN59_HOME=" + home}, unpacked.env...)

	client, err := t.Start(env, unpacked.name, unpacked.args...)
	if err != nil {
		return fmt.Errorf("starting the client: %w", err)
	}

	select {
	case <-client.Exited():
		return fmt.Errorf("the client exited within %d seconds", int(t.Uptime.Seconds()))
	case <-ctx.Done():
		client.Stop()

		return ctx.Err()
	case <-time.After(t.Uptime):
	}

	client.Stop()

	if info, err := os.Stat(filepath.Join(home, "resource")); err != nil || !info.IsDir() {
		return errors.New("the client didn't make its game folder")
	}

	fmt.Fprintln(t.Stdout, "The client started and made its game folder.")

	return nil
}

// program is an unpacked client, ready to start.
type program struct {
	// name and args are the command that starts it, and env what its
	// environment needs added.
	name string
	args []string
	env  []string
	// release lets go of the package once the client is gone.
	release func()
}

// unpack unpacks a package under work and returns its client.
func (t Test) unpack(ctx context.Context, pkg, work string) (program, error) {
	switch {
	case strings.HasSuffix(pkg, ".tar.xz"):
		if err := t.Run.Run(ctx, "tar", "-C", work, "-xJf", pkg); err != nil {
			return program{}, fmt.Errorf("unpacking: %w", err)
		}

		programs, _ := filepath.Glob(filepath.Join(work, "*", "meridian"))
		if len(programs) == 0 {
			return program{}, errors.New("the package has no meridian in its folder")
		}

		return program{
			name:    "xvfb-run",
			args:    []string{"-a", "-s", "-screen 0 1280x1024x24", programs[0]},
			env:     []string{"GDK_BACKEND=x11", "LIBGL_ALWAYS_SOFTWARE=1"},
			release: func() {},
		}, nil
	case strings.HasSuffix(pkg, ".dmg"):
		mount := filepath.Join(work, "dmg")

		err := t.Run.Run(ctx, "hdiutil", "attach", "-quiet", "-nobrowse", "-mountpoint", mount, pkg)
		if err != nil {
			return program{}, fmt.Errorf("attaching the disk image: %w", err)
		}

		return program{
			name: filepath.Join(mount, "Meridian 59.app", "Contents", "MacOS", "meridian"),
			// The app may hold the image a moment after it's killed.
			release: func() {
				_ = t.Run.Run(context.WithoutCancel(ctx), "hdiutil", "detach", "-quiet", "-force", mount)
			},
		}, nil
	}

	return program{}, fmt.Errorf("unknown package: %s", pkg)
}

// Start starts a program with this process's standard output and error.
func Start(env []string, name string, args ...string) (Client, error) {
	cmd := exec.Command(name, args...) //nolint:gosec // the client out of the package under test

	cmd.Env = append(os.Environ(), env...)
	cmd.Stdout = os.Stdout
	cmd.Stderr = os.Stderr

	if err := cmd.Start(); err != nil {
		return nil, err
	}

	started := &process{cmd: cmd, exited: make(chan struct{})}
	go func() {
		_ = cmd.Wait()

		close(started.exited)
	}()

	return started, nil
}

type process struct {
	cmd    *exec.Cmd
	exited chan struct{}
}

func (p *process) Exited() <-chan struct{} { return p.exited }

func (p *process) Stop() {
	_ = p.cmd.Process.Signal(syscall.SIGTERM)
	<-p.exited
}
