// Package release prepares a release's changelog and writes its notes.
package release

import (
	"context"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"regexp"
	"strings"
)

// Upstream is the repository this fork follows.
const Upstream = "https://github.com/Meridian59/Meridian59"

// shortCommit is how many characters of a commit's hash the notes show.
const shortCommit = 8

// runner runs git and changie.
type runner interface {
	Run(ctx context.Context, name string, args ...string) error
	Output(ctx context.Context, name string, args ...string) (string, error)
}

var semver = regexp.MustCompile(`^[0-9]+\.[0-9]+\.[0-9]+([-+].+)?$`)

// Prepare picks the release's version and batches the changelog in dir for
// it: the version asked for, with or without a leading v, or when that's
// empty what changie works out from the unreleased entries. It returns the
// version without the v.
func Prepare(ctx context.Context, run runner, dir, asked string) (string, error) {
	entries, err := filepath.Glob(filepath.Join(dir, ".changes", "unreleased", "*.yaml"))
	if err != nil {
		return "", fmt.Errorf("unreleased changelog entries: %w", err)
	}

	if len(entries) == 0 {
		return "", errors.New("there are no unreleased changelog entries")
	}

	var version string
	if asked != "" {
		version = asked
		if version[0] == 'v' || version[0] == 'V' {
			version = version[1:]
		}

		if !semver.MatchString(version) {
			return "", fmt.Errorf("'%s' is not a semantic version", asked)
		}
	} else {
		next, err := run.Output(ctx, "changie", "next", "auto")
		if err != nil {
			return "", fmt.Errorf("next version: %w", err)
		}

		version = strings.TrimPrefix(next, "v")
	}

	if _, err := run.Output(ctx, "git", "rev-parse", "-q", "--verify", "refs/tags/v"+version); err == nil {
		return "", fmt.Errorf("tag v%s already exists", version)
	}

	if err := run.Run(ctx, "changie", "batch", version); err != nil {
		return "", fmt.Errorf("batching the changelog: %w", err)
	}

	if err := run.Run(ctx, "changie", "merge"); err != nil {
		return "", fmt.Errorf("merging the changelog: %w", err)
	}

	return version, nil
}

// Notes writes a release's notes: its changelog in dir, without the heading,
// and the upstream commit the release is built on.
func Notes(ctx context.Context, run runner, dir, version string, w io.Writer) error {
	if err := run.Run(ctx, "git", "fetch", "-q", Upstream+".git", "master"); err != nil {
		return fmt.Errorf("fetching upstream: %w", err)
	}

	commit, err := run.Output(ctx, "git", "merge-base", "HEAD", "FETCH_HEAD")
	if err != nil {
		return fmt.Errorf("upstream commit: %w", err)
	}

	//nolint:gosec // the changelog of the version being released, in the checkout
	changes, err := os.ReadFile(filepath.Join(dir, ".changes", version+".md"))
	if err != nil {
		return fmt.Errorf("the version's changelog: %w", err)
	}

	_, body, _ := strings.Cut(string(changes), "\n")

	short := commit
	if len(short) > shortCommit {
		short = short[:shortCommit]
	}

	_, err = fmt.Fprintf(w, "%s\nBuilt on [Meridian59/Meridian59@%s](%s/commit/%s).\n", body, short, Upstream, commit)
	if err != nil {
		return fmt.Errorf("writing the notes: %w", err)
	}

	return nil
}
