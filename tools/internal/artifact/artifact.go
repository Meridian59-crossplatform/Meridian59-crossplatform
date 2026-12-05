// Package artifact writes what the tools make: files and folders that every
// user of the machine may read, as a compiler's output is.
package artifact

import "os"

const (
	fileMode = 0o644
	dirMode  = 0o755
)

// WriteFile writes data to the file at path, in place of what it held.
func WriteFile(path string, data []byte) error {
	return os.WriteFile(path, data, fileMode) //nolint:gosec // build output and repository files, not secrets
}

// MkdirAll makes the folder at path, with the parents it lacks.
func MkdirAll(path string) error {
	return os.MkdirAll(path, dirMode) //nolint:gosec // folders of build output, for every user to enter
}
