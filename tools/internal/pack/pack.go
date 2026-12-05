// Package pack makes the release archives from a finished build: the Linux
// folder to run from anywhere, in a .tar.xz, and the macOS app in a disk
// image.
package pack

import (
	"bufio"
	"errors"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"strings"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/artifact"
)

const (
	// AppID is the application's identifier: the macOS bundle's, and the
	// name of the Linux desktop entry.
	AppID = "io.github.Meridian59_crossplatform.Meridian59_crossplatform"

	archiveName = "Meridian59-crossplatform"
	clientIcon  = "clientd3d/bitmap/icon1.ico"

	// The modes of a package's files: the ones to run, and the rest.
	programMode = 0o755
	dataMode    = 0o644
)

// Options says what to package and where to.
type Options struct {
	// Build is the CMake build directory, a finished Release build.
	Build string
	// Version is the version in the archive's name.
	Version string
	// Out is the directory the archive is written to; it is made if missing.
	Out string
	// Log receives the output of the commands that are run.
	Log io.Writer
}

// build is a CMake build directory.
type build struct {
	dir string
}

// run returns the path of a file in the directory the build runs from.
func (b build) run(elem ...string) string {
	return filepath.Join(append([]string{b.dir, "run"}, elem...)...)
}

// cacheValue returns a variable of the build's CMake cache, or "" if the
// cache doesn't have it.
func (b build) cacheValue(name string) (string, error) {
	file, err := os.Open(filepath.Join(b.dir, "CMakeCache.txt"))
	if err != nil {
		return "", err
	}

	defer func() { _ = file.Close() }()

	scanner := bufio.NewScanner(file)
	for scanner.Scan() {
		if value, ok := cacheEntry(scanner.Text(), name); ok {
			return value, nil
		}
	}

	return "", scanner.Err()
}

// cacheEntry returns the value of a CMake cache line (<name>:<TYPE>=<value>)
// if it sets the given variable.
func cacheEntry(line, name string) (string, bool) {
	rest, ok := strings.CutPrefix(line, name+":")
	if !ok {
		return "", false
	}

	kind, value, ok := strings.Cut(rest, "=")
	if !ok || strings.TrimFunc(kind, func(r rune) bool { return r >= 'A' && r <= 'Z' }) != "" {
		return "", false
	}

	return value, true
}

// sourceDir returns the source tree the build was configured from.
func (b build) sourceDir() (string, error) {
	dir, err := b.cacheValue("CMAKE_HOME_DIRECTORY")
	if err != nil {
		return "", err
	}

	if dir == "" {
		return "", fmt.Errorf("%s: not a configured CMake build directory", b.dir)
	}

	return dir, nil
}

// glob returns the files that match a pattern, which is an error if none do.
func glob(pattern string) ([]string, error) {
	files, err := filepath.Glob(pattern)
	if err != nil {
		return nil, err
	}

	if len(files) == 0 {
		return nil, fmt.Errorf("no files match %s", pattern)
	}

	return files, nil
}

// install copies files into a directory, which it makes if missing, with the
// given permissions.
func install(dir string, mode os.FileMode, files ...string) error {
	if err := artifact.MkdirAll(dir); err != nil {
		return err
	}

	for _, file := range files {
		if err := copyFile(file, filepath.Join(dir, filepath.Base(file)), mode); err != nil {
			return err
		}
	}

	return nil
}

// copyFile copies a file and sets the copy's permissions.
func copyFile(src, dst string, mode os.FileMode) (err error) {
	in, err := os.Open(src) //nolint:gosec // a file of the build or the source tree being packaged
	if err != nil {
		return err
	}

	defer func() { _ = in.Close() }()

	out, err := os.OpenFile(dst, os.O_WRONLY|os.O_CREATE|os.O_TRUNC, mode) //nolint:gosec // its copy in the package
	if err != nil {
		return err
	}

	defer func() { err = errors.Join(err, out.Close()) }()

	if _, err = io.Copy(out, in); err != nil {
		return err
	}

	return out.Chmod(mode)
}

// copyFiles copies files into a directory, keeping their permissions.
func copyFiles(dir string, files ...string) error {
	for _, file := range files {
		info, err := os.Stat(file)
		if err != nil {
			return err
		}

		if err := copyFile(file, filepath.Join(dir, filepath.Base(file)), info.Mode().Perm()); err != nil {
			return err
		}
	}

	return nil
}

// command runs a program, with its output going to the log.
func command(log io.Writer, name string, args ...string) error {
	cmd := exec.Command(name, args...) //nolint:gosec // the packaging tools this package names

	cmd.Stdout, cmd.Stderr = log, log
	if err := cmd.Run(); err != nil {
		return fmt.Errorf("%s: %w", name, err)
	}

	return nil
}

// output runs a program and returns what it prints, without the trailing
// newline.
func output(name string, args ...string) (string, error) {
	out, err := exec.Command(name, args...).Output() //nolint:gosec // the packaging tools this package names
	if err != nil {
		return "", fmt.Errorf("%s: %w", name, err)
	}

	return strings.TrimRight(string(out), "\n"), nil
}
