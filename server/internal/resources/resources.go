// Package resources hands out what a client needs to match this server: its
// strings (.rsc) and rooms (.roo).
package resources

import (
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
)

// Export copies the strings and rooms of the server under root into the
// folder out, over files of the same names, and says on w what it copied.
func Export(root, out string, w io.Writer) error {
	if !writable(out) {
		return errors.New(out + " isn't a folder this user can write to; mount the client's resource folder there")
	}

	texts, err := copyAll(filepath.Join(root, "rsc", "*.rsc"), out)
	if err != nil {
		return err
	}

	rooms, err := copyAll(filepath.Join(root, "rooms", "*.roo"), out)
	if err != nil {
		return err
	}

	fmt.Fprintf(w, "Copied %d string files and %d rooms to %s\n", texts, rooms, out)

	return nil
}

// writable reports whether dir is a folder files can be made in.
func writable(dir string) bool {
	info, err := os.Stat(dir)
	if err != nil || !info.IsDir() {
		return false
	}

	probe, err := os.CreateTemp(dir, ".export-*")
	if err != nil {
		return false
	}

	_ = probe.Close()

	return os.Remove(probe.Name()) == nil
}

func copyAll(pattern, out string) (int, error) {
	names, err := filepath.Glob(pattern)
	if err != nil {
		return 0, fmt.Errorf("resources: %w", err)
	}

	if len(names) == 0 {
		return 0, errors.New("the server has no " + pattern)
	}

	for _, name := range names {
		if err := copyFile(name, filepath.Join(out, filepath.Base(name))); err != nil {
			return 0, fmt.Errorf("copying %s: %w", filepath.Base(name), err)
		}
	}

	return len(names), nil
}

func copyFile(from, to string) error {
	in, err := os.Open(from) //nolint:gosec // from is a file of the server's that the pattern matched
	if err != nil {
		return err
	}

	defer func() { _ = in.Close() }()

	info, err := in.Stat()
	if err != nil {
		return err
	}

	//nolint:gosec // to is that file's name in the folder the caller exports to
	out, err := os.OpenFile(to, os.O_WRONLY|os.O_CREATE|os.O_TRUNC, info.Mode().Perm())
	if err != nil {
		return err
	}

	if _, err := io.Copy(out, in); err != nil {
		_ = out.Close()

		return err
	}

	return out.Close()
}
