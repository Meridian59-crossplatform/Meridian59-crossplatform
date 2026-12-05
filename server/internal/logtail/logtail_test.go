package logtail

import (
	"bytes"
	"context"
	"os"
	"path/filepath"
	"sync"
	"testing"
	"time"
)

func appendTo(t *testing.T, path, text string) {
	t.Helper()

	f, err := os.OpenFile(path, os.O_APPEND|os.O_CREATE|os.O_WRONLY, 0o644)
	if err != nil {
		t.Fatal(err)
	}
	defer func() { _ = f.Close() }()

	if _, err := f.WriteString(text); err != nil {
		t.Fatal(err)
	}
}

func TestPoll(t *testing.T) {
	dir := t.TempDir()

	var out bytes.Buffer

	tail := New(filepath.Join(dir, "*.txt"), &out)
	expect := func(want string) {
		t.Helper()
		tail.Poll()

		if out.String() != want {
			t.Errorf("copied %q, want %q", out.String(), want)
		}

		out.Reset()
	}

	expect("")
	appendTo(t, filepath.Join(dir, "log.txt"), "from before\nhalf a ")
	appendTo(t, filepath.Join(dir, "notes.md"), "not a log\n")
	expect("from before\n")
	expect("")
	appendTo(t, filepath.Join(dir, "log.txt"), "line\n")
	appendTo(t, filepath.Join(dir, "error.txt"), "a file that came later\n")
	expect("a file that came later\nhalf a line\n")

	if err := os.WriteFile(filepath.Join(dir, "log.txt"), []byte("started over\n"), 0o644); err != nil {
		t.Fatal(err)
	}

	expect("started over\n")
}

// buffer is a bytes.Buffer to write to from one goroutine and read from
// another.
type buffer struct {
	mu  sync.Mutex
	buf bytes.Buffer
}

func (b *buffer) Write(p []byte) (int, error) {
	b.mu.Lock()
	defer b.mu.Unlock()

	return b.buf.Write(p)
}

func (b *buffer) String() string {
	b.mu.Lock()
	defer b.mu.Unlock()

	return b.buf.String()
}

func TestFollowCopiesTheLastLinesWhenDone(t *testing.T) {
	dir := t.TempDir()

	var out buffer

	ctx, cancel := context.WithCancel(context.Background())
	done := make(chan struct{})

	go func() {
		New(filepath.Join(dir, "*.txt"), &out).Follow(ctx, time.Hour)
		close(done)
	}()

	appendTo(t, filepath.Join(dir, "log.txt"), "the last line\n")
	cancel()
	<-done

	if out.String() != "the last line\n" {
		t.Errorf("copied %q", out.String())
	}
}
