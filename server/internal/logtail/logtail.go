// Package logtail copies what is appended to a set of log files to one
// writer, line by line.
package logtail

import (
	"bytes"
	"context"
	"io"
	"os"
	"path/filepath"
	"sort"
	"time"
)

// Tail follows the files a pattern matches, from their start, files that
// appear later included.
type Tail struct {
	pattern string
	out     io.Writer
	files   map[string]*file
}

type file struct {
	offset int64
	// partial is the start of a line whose end isn't written yet.
	partial []byte
}

// New makes a Tail of the files matching pattern (as filepath.Glob) to out.
func New(pattern string, out io.Writer) *Tail {
	return &Tail{pattern: pattern, out: out, files: map[string]*file{}}
}

// Follow copies until ctx is done, looking every interval, and then once
// more for what was written last.
func (t *Tail) Follow(ctx context.Context, interval time.Duration) {
	ticker := time.NewTicker(interval)
	defer ticker.Stop()

	for {
		t.Poll()

		select {
		case <-ctx.Done():
			t.Poll()

			return
		case <-ticker.C:
		}
	}
}

// Poll copies the lines completed since the last look. A file that got
// shorter is copied from its start again.
func (t *Tail) Poll() {
	names, _ := filepath.Glob(t.pattern)
	sort.Strings(names)

	for _, name := range names {
		state := t.files[name]
		if state == nil {
			state = &file{}
			t.files[name] = state
		}

		t.read(name, state)
	}
}

func (t *Tail) read(name string, state *file) {
	f, err := os.Open(name) //nolint:gosec // name is a log file the pattern matched
	if err != nil {
		return
	}

	defer func() { _ = f.Close() }()

	info, err := f.Stat()
	if err != nil {
		return
	}

	if info.Size() < state.offset {
		state.offset, state.partial = 0, nil
	}

	if info.Size() == state.offset {
		return
	}

	added, err := io.ReadAll(io.NewSectionReader(f, state.offset, info.Size()-state.offset))
	if err != nil && len(added) == 0 {
		return
	}

	state.offset += int64(len(added))
	added = append(state.partial, added...)
	end := bytes.LastIndexByte(added, '\n') + 1
	state.partial = append([]byte(nil), added[end:]...)
	_, _ = t.out.Write(added[:end])
}
