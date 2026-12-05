// Package actions speaks GitHub Actions' workflow commands: annotations on a
// job's log and a step's outputs.
package actions

import (
	"fmt"
	"io"
	"os"
)

// outputsMode is the mode of a step's outputs file this process has to make.
const outputsMode = 0o644

// Errorf writes an error annotation.
func Errorf(w io.Writer, format string, args ...any) {
	fmt.Fprintf(w, "::error::%s\n", fmt.Sprintf(format, args...))
}

// FileErrorf writes an error annotation on a line of a file.
func FileErrorf(w io.Writer, file string, line int, format string, args ...any) {
	fmt.Fprintf(w, "::error file=%s,line=%d::%s\n", file, line, fmt.Sprintf(format, args...))
}

// Warningf writes a warning annotation.
func Warningf(w io.Writer, format string, args ...any) {
	fmt.Fprintf(w, "::warning::%s\n", fmt.Sprintf(format, args...))
}

// Running reports whether this process runs in a GitHub Actions job.
func Running() bool {
	return os.Getenv("GITHUB_ACTIONS") == "true"
}

// SetOutputs adds name=value lines to the step's outputs, the file
// GITHUB_OUTPUT names. Outside a job, where there is none, they go to fallback.
func SetOutputs(fallback io.Writer, lines ...string) (err error) {
	w := fallback

	if path := os.Getenv("GITHUB_OUTPUT"); path != "" {
		//nolint:gosec // the runner's own file, which the runner names and reads
		file, openErr := os.OpenFile(path, os.O_APPEND|os.O_CREATE|os.O_WRONLY, outputsMode)
		if openErr != nil {
			return fmt.Errorf("step outputs: %w", openErr)
		}

		defer func() {
			if closeErr := file.Close(); err == nil && closeErr != nil {
				err = fmt.Errorf("step outputs: %w", closeErr)
			}
		}()

		w = file
	}

	for _, line := range lines {
		if _, err = fmt.Fprintln(w, line); err != nil {
			return fmt.Errorf("step outputs: %w", err)
		}
	}

	return nil
}
