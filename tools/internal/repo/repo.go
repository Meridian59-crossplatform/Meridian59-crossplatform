// Package repo finds the checkout the tools run in.
package repo

import (
	"errors"
	"fmt"
	"os"
	"path/filepath"
)

// Root returns the checkout's root: dir or the nearest folder above it that
// holds tools/go.mod.
func Root(dir string) (string, error) {
	dir, err := filepath.Abs(dir)
	if err != nil {
		return "", fmt.Errorf("checkout root: %w", err)
	}

	for at := dir; ; at = filepath.Dir(at) {
		if _, err := os.Stat(filepath.Join(at, "tools", "go.mod")); err == nil {
			return at, nil
		}

		if at == filepath.Dir(at) {
			return "", errors.New("checkout root: " + dir + " isn't in a checkout of this repository")
		}
	}
}

// Enter makes the checkout's root the working directory, as `go -C tools run`
// starts a tool in tools/, and returns it. Relative paths in a tool's
// arguments are relative to the root.
func Enter() (string, error) {
	root, err := Root(".")
	if err != nil {
		return "", err
	}

	if err := os.Chdir(root); err != nil {
		return "", fmt.Errorf("checkout root: %w", err)
	}

	return root, nil
}
