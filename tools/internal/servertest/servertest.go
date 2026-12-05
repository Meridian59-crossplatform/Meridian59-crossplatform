// Package servertest starts a server image on a new game and checks what the
// docs promise of it: it becomes healthy, makes its first account, answers
// maintenance commands, hands out its strings and rooms, saves the game when
// stopped and loads it when started again.
package servertest

import (
	"context"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"os"
	"path/filepath"
	"strings"
	"time"
)

// Entrypoint is the image's own program, which sends maintenance commands
// with its admin command.
const Entrypoint = "/m59/m59server"

const (
	account  = "tester"
	attempts = 60
	pause    = 2 * time.Second
	// exportMode is the mode of the folder the image exports into.
	exportMode = 0o755
)

// runner runs docker.
type runner interface {
	Run(ctx context.Context, name string, args ...string) error
	Output(ctx context.Context, name string, args ...string) (string, error)
	CombinedOutput(ctx context.Context, name string, args ...string) (string, error)
}

// Test is one check of an image.
type Test struct {
	// Run runs docker.
	Run runner
	// Image is the image to check.
	Image string
	// Name names the container and its saved game's volume, both removed
	// afterwards.
	Name string
	// User is the user:group the image writes its strings and rooms as.
	User string
	// Sleep waits between two looks at the server.
	Sleep func(time.Duration)
	// Stdout takes the result, and Stderr the server's logs when it fails.
	Stdout, Stderr io.Writer
}

// Do runs the check. The folder the image exports into is made under the
// system's temporary folder, which Docker must be able to mount.
func (t Test) Do(ctx context.Context) (err error) {
	work, err := os.MkdirTemp("", "server-test-")
	if err != nil {
		return fmt.Errorf("work folder: %w", err)
	}
	defer func() {
		cleanup := context.WithoutCancel(ctx)
		_, _ = t.Run.CombinedOutput(cleanup, "docker", "rm", "-f", t.Name)
		_, _ = t.Run.CombinedOutput(cleanup, "docker", "volume", "rm", t.Name)

		if removeErr := os.RemoveAll(work); err == nil && removeErr != nil {
			err = fmt.Errorf("work folder: %w", removeErr)
		}
	}()

	_, err = t.Run.Output(ctx, "docker", "run", "-d", "--name", t.Name, "-v", t.Name+":/m59/savegame",
		"-e", "M59_ACCOUNT="+account, "-e", "M59_PASSWORD="+account, t.Image)
	if err != nil {
		return fmt.Errorf("starting the server: %w", err)
	}

	if err = t.waitFor(ctx, "didn't become healthy", t.healthy); err != nil {
		return err
	}

	if err = t.waitFor(ctx, "didn't make its first account", t.logged("created the account "+account)); err != nil {
		return err
	}

	who, _ := t.Run.Output(ctx, "docker", "exec", t.Name, Entrypoint, "admin", "who")
	if !strings.Contains(who, "Maintenance") {
		return errors.New("the maintenance port doesn't answer")
	}

	if err = t.exports(ctx, filepath.Join(work, "out")); err != nil {
		return err
	}

	if err = t.restarts(ctx); err != nil {
		return err
	}

	fmt.Fprintln(t.Stdout, "The server image works.")

	return nil
}

// exports checks that the image hands out its strings and rooms, into the
// folder out.
func (t Test) exports(ctx context.Context, out string) error {
	if err := os.Mkdir(out, exportMode); err != nil { //nolint:gosec // the image's user has to get in
		return fmt.Errorf("work folder: %w", err)
	}

	err := t.Run.Run(ctx, "docker", "run", "--rm", "--user", t.User, "-v", out+":/out", t.Image, "export-resources")
	if err != nil {
		return fmt.Errorf("exporting the resources: %w", err)
	}

	for _, kind := range []string{".rsc", ".roo"} {
		found, err := has(out, kind)
		if err != nil {
			return fmt.Errorf("exported resources: %w", err)
		}

		if !found {
			return fmt.Errorf("export-resources wrote no %s files", kind)
		}
	}

	return nil
}

// restarts checks that the server saves the game when stopped and loads it
// when started again.
func (t Test) restarts(ctx context.Context) error {
	if _, err := t.Run.Output(ctx, "docker", "stop", t.Name); err != nil {
		return fmt.Errorf("stopping the server: %w", err)
	}

	if _, err := t.Run.Output(ctx, "docker", "start", t.Name); err != nil {
		return fmt.Errorf("starting the server again: %w", err)
	}

	return t.waitFor(ctx, "didn't load its saved game", t.logged("LoadAll loaded game"))
}

// waitFor looks until ok, for two minutes; then it fails with the server's
// logs on Stderr.
func (t Test) waitFor(ctx context.Context, what string, ok func(context.Context) bool) error {
	for tries := 0; !ok(ctx); tries++ {
		if err := ctx.Err(); err != nil {
			return err
		}

		if tries == attempts {
			logs, _ := t.Run.CombinedOutput(ctx, "docker", "logs", t.Name)
			fmt.Fprint(t.Stderr, logs)

			return errors.New("the server " + what)
		}

		t.Sleep(pause)
	}

	return nil
}

func (t Test) healthy(ctx context.Context) bool {
	status, err := t.Run.Output(ctx, "docker", "inspect", "-f", "{{.State.Health.Status}}", t.Name)

	return err == nil && status == "healthy"
}

func (t Test) logged(text string) func(context.Context) bool {
	return func(ctx context.Context) bool {
		logs, _ := t.Run.CombinedOutput(ctx, "docker", "logs", t.Name)

		return strings.Contains(logs, text)
	}
}

// has reports whether a file with this extension is anywhere under dir.
func has(dir, ext string) (bool, error) {
	found := false
	err := filepath.WalkDir(dir, func(path string, _ fs.DirEntry, err error) error {
		if err != nil {
			return err
		}

		if filepath.Ext(path) == ext {
			found = true

			return fs.SkipAll
		}

		return nil
	})

	return found, err
}
