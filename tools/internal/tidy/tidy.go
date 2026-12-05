// Package tidy runs clang-tidy on this fork's own code, as a build compiled
// it.
//
// A build's compile_commands.json names every translation unit: upstream's
// client and modules, Wine's sources, the build's generated files, and the
// fork's own under win32/ and app/. Only the last are checked, by the
// .clang-tidy next to them.
package tidy

import (
	"context"
	"encoding/json"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"regexp"
	"sort"
	"strconv"
	"strings"
	"sync"
)

// Version is the clang-tidy the checks in win32/.clang-tidy are written for,
// and the one the install scripts in .github/scripts pin. Another major
// version knows other checks and finds other things.
const Version = "23.1.6"

// Program is clang-tidy's name on PATH.
const Program = "clang-tidy"

// database is the compile database's name in a build directory.
const database = "compile_commands.json"

// dirs are the folders of the fork's own code, relative to the checkout's
// root.
var dirs = []string{"win32", "app"}

// finding matches the line clang-tidy prints for a finding: its place, its
// message and the checks that made it. The notes that follow one aren't
// findings.
var finding = regexp.MustCompile(`^(.+):(\d+):(\d+): (?:warning|error): (.*) \[([^\] ]+)\]$`)

// version matches the version in what clang-tidy --version prints.
var version = regexp.MustCompile(`version (\d+)\.\d+\.\d+`)

// runner runs clang-tidy, and xcrun.
type runner interface {
	Output(ctx context.Context, name string, args ...string) (string, error)
	CombinedOutput(ctx context.Context, name string, args ...string) (string, error)
}

// Finding is something clang-tidy found.
type Finding struct {
	// File is the file it's in, relative to the checkout's root when it's
	// under it.
	File string
	// Line and Column are its place in the file, from 1.
	Line, Column int
	// Message says what is wrong.
	Message string
	// Check names the check, or the checks when one finding has several
	// names.
	Check string
}

// String is the finding as file:line:column: message [check].
func (f Finding) String() string {
	return fmt.Sprintf("%s:%d:%d: %s [%s]", f.File, f.Line, f.Column, f.Message, f.Check)
}

// Find returns the clang-tidy to run: the one named (CLANG_TIDY), or the
// one on PATH, which lookPath searches.
func Find(named string, lookPath func(string) (string, error)) (string, error) {
	if named != "" {
		return named, nil
	}

	program, err := lookPath(Program)
	if err != nil {
		return "", fmt.Errorf("%s isn't on PATH: install it with `pipx install %s==%s`, "+
			"or name one of the same major version in CLANG_TIDY", Program, Program, Version)
	}

	return program, nil
}

// SDK returns the macOS SDK that clang-tidy has to be told of, or nothing
// where it finds the system's headers itself. Apple's clang knows its SDK,
// so CMake leaves it out of the compile commands, and a clang-tidy that isn't
// Apple's then finds no <string>. Elsewhere than on macOS (goos), and when
// SDKROOT already names an SDK, which clang reads too, there is nothing to
// tell.
func SDK(ctx context.Context, run runner, goos, sdkroot string) (string, error) {
	if goos != "darwin" || sdkroot != "" {
		return "", nil
	}

	sdk, err := run.Output(ctx, "xcrun", "--show-sdk-path")
	if err != nil {
		return "", fmt.Errorf("the macOS SDK: %w", err)
	}

	return sdk, nil
}

// Units returns the translation units of a compile database that are the
// fork's own: under root's win32/ and app/ and not under the build directory,
// each once, sorted, relative to root.
func Units(data []byte, root, build string) ([]string, error) {
	var commands []struct {
		Directory string `json:"directory"`
		File      string `json:"file"`
	}

	if err := json.Unmarshal(data, &commands); err != nil {
		return nil, fmt.Errorf("%s: %w", database, err)
	}

	seen := map[string]bool{}

	var units []string

	for _, command := range commands {
		file := command.File
		if !filepath.IsAbs(file) {
			file = filepath.Join(command.Directory, file)
		}

		name, ok := own(file, root, build)
		if !ok || seen[name] {
			continue
		}

		seen[name] = true

		units = append(units, name)
	}

	sort.Strings(units)

	return units, nil
}

// own reports whether a file is one of the fork's own sources, and returns
// its name relative to root.
func own(file, root, build string) (string, bool) {
	if _, inside := within(file, build); inside {
		return "", false
	}

	name, inside := within(file, root)
	if !inside {
		return "", false
	}

	for _, dir := range dirs {
		if strings.HasPrefix(name, dir+"/") {
			return name, true
		}
	}

	return "", false
}

// within returns a file's name relative to dir, with slashes, and whether
// the file is under dir.
func within(file, dir string) (string, bool) {
	name, err := filepath.Rel(dir, file)
	if err != nil || name == ".." || strings.HasPrefix(name, ".."+string(filepath.Separator)) {
		return "", false
	}

	return filepath.ToSlash(name), true
}

// Parse returns the findings in what clang-tidy printed, with the files
// under root relative to it.
func Parse(output, root string) []Finding {
	var found []Finding

	for _, text := range strings.Split(output, "\n") {
		match := finding.FindStringSubmatch(strings.TrimRight(text, "\r"))
		if match == nil {
			continue
		}

		file := filepath.Clean(match[1])
		if name, inside := within(file, root); inside {
			file = name
		}

		line, _ := strconv.Atoi(match[2])
		column, _ := strconv.Atoi(match[3])
		check := strings.TrimSuffix(match[5], ",-warnings-as-errors")

		found = append(found, Finding{File: file, Line: line, Column: column, Message: match[4], Check: check})
	}

	return found
}

// Check is one run of clang-tidy over a build's own translation units.
type Check struct {
	// Run runs clang-tidy.
	Run runner
	// Program is the clang-tidy to run.
	Program string
	// Root is the checkout's root.
	Root string
	// SDK is the macOS SDK the units are compiled with, when clang-tidy
	// wouldn't find it by itself (SDK).
	SDK string
	// Jobs is how many translation units are checked at once; less than one
	// means one.
	Jobs int
	// Stdout takes the progress.
	Stdout io.Writer
}

// Do checks the fork's own translation units of the build in a directory and
// returns what clang-tidy found, each finding once, by file and line. A unit
// clang-tidy fails on without naming a finding is an error.
func (c Check) Do(ctx context.Context, build string) ([]Finding, error) {
	data, err := os.ReadFile(filepath.Join(build, database)) //nolint:gosec // the build directory its caller names
	if err != nil {
		return nil, fmt.Errorf("the build has no compile database (CMAKE_EXPORT_COMPILE_COMMANDS): %w", err)
	}

	units, err := Units(data, c.Root, build)
	if err != nil {
		return nil, err
	}

	if len(units) == 0 {
		return nil, fmt.Errorf("%s names nothing under win32/ or app/", filepath.Join(build, database))
	}

	if note := c.mismatch(ctx); note != "" {
		fmt.Fprintln(c.Stdout, note)
	}

	fmt.Fprintf(c.Stdout, "%s: %d translation units\n", Program, len(units))

	results := make([]result, len(units))
	queue := make(chan int)

	var workers sync.WaitGroup

	for range max(c.Jobs, 1) {
		workers.Add(1)

		go func() {
			defer workers.Done()

			for i := range queue {
				results[i] = c.unit(ctx, build, units[i])
			}
		}()
	}

	for i := range units {
		queue <- i
	}

	close(queue)
	workers.Wait()

	return merge(results)
}

// mismatch says so when the clang-tidy to run isn't of the major version
// the checks are written for.
func (c Check) mismatch(ctx context.Context) string {
	out, err := c.Run.CombinedOutput(ctx, c.Program, "--version")
	if err != nil {
		return ""
	}

	match := version.FindStringSubmatch(out)
	if match == nil || strings.HasPrefix(Version, match[1]+".") {
		return ""
	}

	return fmt.Sprintf("%s: this is version %s; the checks are written for %s, and the findings can differ",
		Program, strings.TrimPrefix(match[0], "version "), Version)
}

// result is what clang-tidy made of one translation unit.
type result struct {
	found []Finding
	err   error
}

// unit checks one translation unit.
func (c Check) unit(ctx context.Context, build, unit string) result {
	args := []string{"-p", build, "--quiet"}
	if c.SDK != "" {
		// Before the unit's own arguments, so an SDK they name wins.
		args = append(args, "--extra-arg-before=-isysroot", "--extra-arg-before="+c.SDK)
	}

	out, err := c.Run.CombinedOutput(ctx, c.Program, append(args, filepath.Join(c.Root, unit))...)
	found := Parse(out, c.Root)

	// With findings clang-tidy exits with a failure too: only one that
	// names none is its own.
	if err != nil && len(found) == 0 {
		return result{err: fmt.Errorf("%s: %w\n%s", unit, err, strings.TrimSpace(out))}
	}

	return result{found: found}
}

// merge joins the units' results: the first failure, or every finding once,
// since a header's findings come with every unit that includes it.
func merge(results []result) ([]Finding, error) {
	seen := map[Finding]bool{}

	var found []Finding

	for _, r := range results {
		if r.err != nil {
			return nil, r.err
		}

		for _, f := range r.found {
			if !seen[f] {
				seen[f] = true

				found = append(found, f)
			}
		}
	}

	sort.Slice(found, func(i, j int) bool {
		a, b := found[i], found[j]
		if a.File != b.File {
			return a.File < b.File
		}

		if a.Line != b.Line {
			return a.Line < b.Line
		}

		if a.Column != b.Column {
			return a.Column < b.Column
		}

		return a.Check < b.Check
	})

	return found, nil
}
