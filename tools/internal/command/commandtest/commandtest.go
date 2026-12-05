// Package commandtest has a stand-in for running external programs in tests:
// it records the commands and answers them with what the test scripted.
package commandtest

import (
	"context"
	"strings"
	"sync"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/command"
)

// Handler answers a command: what it prints and whether it fails.
type Handler func(args []string) (string, error)

// Runner records every command it's asked to run. A command succeeds and
// prints nothing unless a handler was set for it.
type Runner struct {
	mu       sync.Mutex
	calls    []string
	handlers []handler
}

type handler struct {
	prefix string
	fn     Handler
}

// Handle answers the commands whose line (command.Line) starts with prefix
// with fn, which gets the whole command, its name first. Of several matching
// prefixes the longest wins, and of equally long ones the latest.
func (r *Runner) Handle(prefix string, fn Handler) {
	r.mu.Lock()
	defer r.mu.Unlock()

	r.handlers = append(r.handlers, handler{prefix, fn})
}

// Stub answers the commands whose line starts with prefix with this output
// and error.
func (r *Runner) Stub(prefix, output string, err error) {
	r.Handle(prefix, func([]string) (string, error) { return output, err })
}

// Calls returns the commands run so far, one line each, in order.
func (r *Runner) Calls() []string {
	r.mu.Lock()
	defer r.mu.Unlock()

	return append([]string(nil), r.calls...)
}

// Run records the command; its output is dropped.
func (r *Runner) Run(_ context.Context, name string, args ...string) error {
	_, err := r.call(name, args)

	return err
}

// Output records the command and returns the scripted output without its
// trailing newlines.
func (r *Runner) Output(_ context.Context, name string, args ...string) (string, error) {
	out, err := r.call(name, args)

	return strings.TrimRight(out, "\n"), err
}

// CombinedOutput records the command and returns the scripted output.
func (r *Runner) CombinedOutput(_ context.Context, name string, args ...string) (string, error) {
	return r.call(name, args)
}

func (r *Runner) call(name string, args []string) (string, error) {
	line := command.Line(name, args...)

	r.mu.Lock()
	r.calls = append(r.calls, line)

	var fn Handler

	longest := -1
	for _, h := range r.handlers {
		if strings.HasPrefix(line, h.prefix) && len(h.prefix) >= longest {
			fn, longest = h.fn, len(h.prefix)
		}
	}
	r.mu.Unlock()

	if fn == nil {
		return "", nil
	}

	return fn(append([]string{name}, args...))
}
