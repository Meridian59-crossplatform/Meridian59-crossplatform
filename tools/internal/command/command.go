// Package command runs external programs such as git, gh, changie and docker.
package command

import (
	"bytes"
	"context"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"strconv"
	"strings"
)

// Exec runs programs on this machine.
type Exec struct {
	// Dir is the directory the programs run in; empty means the current one.
	Dir string
}

// command is a program ready to run in Dir.
func (e Exec) command(ctx context.Context, name string, args []string) *exec.Cmd {
	cmd := exec.CommandContext(ctx, name, args...) //nolint:gosec // running what its callers name is what Exec is for
	cmd.Dir = e.Dir

	return cmd
}

// Run runs a program with this process's standard output and error.
func (e Exec) Run(ctx context.Context, name string, args ...string) error {
	cmd := e.command(ctx, name, args)
	cmd.Stdout = os.Stdout
	cmd.Stderr = os.Stderr

	if err := cmd.Run(); err != nil {
		return fmt.Errorf("%s: %w", Line(name, args...), err)
	}

	return nil
}

// Output runs a program and returns its standard output without the trailing
// newlines. The program's standard error isn't shown; a failure's error
// carries it.
func (e Exec) Output(ctx context.Context, name string, args ...string) (string, error) {
	cmd := e.command(ctx, name, args)

	var stdout, stderr bytes.Buffer

	cmd.Stdout = &stdout
	cmd.Stderr = &stderr
	err := cmd.Run()
	out := strings.TrimRight(stdout.String(), "\n")

	if err != nil {
		var exit *exec.ExitError
		if msg := strings.TrimSpace(stderr.String()); msg != "" && errors.As(err, &exit) {
			return out, fmt.Errorf("%s: %w: %s", Line(name, args...), err, msg)
		}

		return out, fmt.Errorf("%s: %w", Line(name, args...), err)
	}

	return out, nil
}

// CombinedOutput runs a program and returns its standard output and error
// together.
func (e Exec) CombinedOutput(ctx context.Context, name string, args ...string) (string, error) {
	out, err := e.command(ctx, name, args).CombinedOutput()
	if err != nil {
		return string(out), fmt.Errorf("%s: %w", Line(name, args...), err)
	}

	return string(out), nil
}

// Line is a command as one line, for messages and for comparing in tests:
// its words joined by spaces, quoted where a word is empty or has a space or
// a quote in it.
func Line(name string, args ...string) string {
	words := make([]string, 0, len(args)+1)
	for _, word := range append([]string{name}, args...) {
		if word == "" || strings.ContainsAny(word, " \t\n\"'") {
			word = strconv.Quote(word)
		}

		words = append(words, word)
	}

	return strings.Join(words, " ")
}
