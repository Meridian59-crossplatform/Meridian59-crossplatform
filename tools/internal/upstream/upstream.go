// Package upstream merges Meridian59/Meridian59 into this fork.
package upstream

import (
	"context"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"regexp"
	"sort"
	"strings"
	"time"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/artifact"
)

const (
	// URL is the repository merged from.
	URL = "https://github.com/Meridian59/Meridian59.git"
	// Branch is the branch the merge is committed on.
	Branch = "sync/upstream"

	compare = "https://github.com/Meridian59/Meridian59/compare"
	// The upstream paths this fork keeps, and the ones the server image
	// builds from, as git pathspecs.
	keptPaths   = ".github/upstream-paths.txt"
	serverPaths = "server/upstream-paths.txt"
	dockerfile  = "server/Dockerfile"
	entries     = ".changes/unreleased"

	// endOfOptions is what git's arguments are paths after.
	endOfOptions = "--"
	// shortCommit is how many characters of a commit's hash are shown.
	shortCommit = 8
)

// Outcome is how a sync ended.
type Outcome int

const (
	// Merged is a merge committed on the branch.
	Merged Outcome = iota
	// Unchanged is upstream having changed nothing the client or the server
	// builds from; nothing was done.
	Unchanged
	// Conflicts is a merge with conflicts in files this fork keeps; their
	// names were printed and the merge is left in place.
	Conflicts
)

// runner runs git.
type runner interface {
	Run(ctx context.Context, name string, args ...string) error
	Output(ctx context.Context, name string, args ...string) (string, error)
}

// Sync is one merge of upstream's master.
type Sync struct {
	// Run runs git in Dir.
	Run runner
	// Dir is the checkout's root.
	Dir string
	// URL is the repository to merge from; empty means URL.
	URL string
	// Now is the time the changelog entries carry.
	Now time.Time
	// Stdout takes what the sync has to say: the conflicting files' names,
	// or one line on what it did.
	Stdout io.Writer
}

var pin = regexp.MustCompile(`(?m)^ARG UPSTREAM_COMMIT=.*$`)

// Do merges upstream's master into the branch, made from the current HEAD,
// keeping only the kept paths from upstream and this fork's files everywhere
// else, and moves the server image to the merged commit. It writes the
// changelog entries for the merge and commits.
func (s Sync) Do(ctx context.Context) (Outcome, error) {
	kept, err := s.pathspecs(keptPaths)
	if err != nil {
		return 0, err
	}

	server, err := s.pathspecs(serverPaths)
	if err != nil {
		return 0, err
	}

	base, head, err := s.fetch(ctx)
	if err != nil {
		return 0, err
	}

	changes := s.changes(ctx, base, head, kept, server)
	if changes == "" {
		fmt.Fprintf(s.Stdout, "Nothing the client or the server builds from changed upstream since %s.\n", base)

		return Unchanged, nil
	}

	conflicts, err := s.merge(ctx, head, kept)
	if err != nil {
		return 0, err
	}

	if conflicts != "" {
		fmt.Fprintln(s.Stdout, conflicts)

		return Conflicts, nil
	}

	if err := s.commit(ctx, base, head, changes); err != nil {
		return 0, err
	}

	return Merged, nil
}

// fetch fetches upstream's master and returns the commit last merged and
// upstream's.
func (s Sync) fetch(ctx context.Context) (base, head string, err error) {
	url := s.URL
	if url == "" {
		url = URL
	}

	if err = s.Run.Run(ctx, "git", "fetch", "-q", "--no-tags", url, "master"); err != nil {
		return "", "", fmt.Errorf("fetching upstream: %w", err)
	}

	head, err = s.Run.Output(ctx, "git", "rev-parse", "FETCH_HEAD")
	if err != nil {
		return "", "", fmt.Errorf("upstream's commit: %w", err)
	}

	base, err = s.Run.Output(ctx, "git", "merge-base", "HEAD", head)
	if err != nil {
		return "", "", fmt.Errorf("the commit last merged: %w", err)
	}

	return base, head, nil
}

// changes says what the commits from base to head change, of the client and
// the server; nothing when they change neither.
func (s Sync) changes(ctx context.Context, base, head string, kept, server []string) string {
	// git diff --quiet fails when the paths differ.
	differ := func(paths []string) bool {
		_, err := s.Run.Output(ctx, "git", append([]string{"diff", "--quiet", base, head, endOfOptions}, paths...)...)

		return err != nil
	}

	clientChanged, serverChanged := differ(kept), differ(server)

	switch {
	case clientChanged && serverChanged:
		return "the client and the server"
	case clientChanged:
		return "the client"
	case serverChanged:
		return "the server"
	}

	return ""
}

// merge merges head into the branch without committing, keeps the merge to
// the kept paths, and returns the names of the files left in conflict.
func (s Sync) merge(ctx context.Context, head string, kept []string) (conflicts string, err error) {
	if err = s.Run.Run(ctx, "git", "checkout", "-q", "-B", Branch); err != nil {
		return "", fmt.Errorf("the branch: %w", err)
	}
	// A merge with conflicts fails; what conflicts in kept files is looked at
	// below, and the rest is resolved by taking this fork's files.
	_, _ = s.Run.Output(ctx, "git", "merge", "-q", "--no-ff", "--no-commit", head)

	if err = s.dropUnkept(ctx, kept); err != nil {
		return "", err
	}

	conflicts, err = s.Run.Output(ctx, "git", "diff", "--name-only", "--diff-filter=U")
	if err != nil {
		return "", fmt.Errorf("the merge's conflicts: %w", err)
	}

	return conflicts, nil
}

// commit moves the server image to the merged commit, writes the changelog
// entries for the merge and commits it.
func (s Sync) commit(ctx context.Context, base, head, changes string) error {
	// The server image is upstream's server at the merged commit.
	if err := s.pin(head); err != nil {
		return err
	}

	if err := s.Run.Run(ctx, "git", "add", dockerfile); err != nil {
		return fmt.Errorf("the server image's commit: %w", err)
	}

	count, err := s.Run.Output(ctx, "git", "rev-list", "--count", base+".."+head)
	if err != nil {
		return fmt.Errorf("counting upstream's commits: %w", err)
	}

	if err = s.writeEntries(ctx, base, head, count, changes); err != nil {
		return err
	}

	if err = s.Run.Run(ctx, "git", "add", entries); err != nil {
		return fmt.Errorf("the changelog entries: %w", err)
	}

	message := "chore(upstream): merge Meridian59/Meridian59@" + short(head)
	if err = s.Run.Run(ctx, "git", "commit", "-q", "-m", message); err != nil {
		return fmt.Errorf("committing the merge: %w", err)
	}

	fmt.Fprintf(s.Stdout, "Merged %s upstream commits (%s...%s).\n", count, short(base), short(head))

	return nil
}

// pathspecs reads a list of git pathspecs: the file's words, without its
// comment lines.
func (s Sync) pathspecs(name string) ([]string, error) {
	text, err := os.ReadFile(filepath.Join(s.Dir, name)) //nolint:gosec // one of the checkout's two lists of paths
	if err != nil {
		return nil, fmt.Errorf("upstream paths: %w", err)
	}

	var specs []string

	for _, line := range strings.Split(string(text), "\n") {
		if !strings.HasPrefix(line, "#") {
			specs = append(specs, strings.Fields(line)...)
		}
	}

	return specs, nil
}

// dropUnkept undoes the merge outside the kept paths: this fork's file where
// it has the path, no file otherwise.
func (s Sync) dropUnkept(ctx context.Context, kept []string) error {
	ours, err := s.paths(ctx, "ls-tree", "-r", "--name-only", "HEAD")
	if err != nil {
		return err
	}

	keep, err := s.paths(ctx, append([]string{"ls-files", endOfOptions}, kept...)...)
	if err != nil {
		return err
	}

	merged, err := s.paths(ctx, "ls-files")
	if err != nil {
		return err
	}

	names := make([]string, 0, len(merged))
	for name := range merged {
		if !keep[name] {
			names = append(names, name)
		}
	}

	sort.Strings(names)

	for _, name := range names {
		if ours[name] {
			if err := s.Run.Run(ctx, "git", "checkout", "-q", "HEAD", endOfOptions, name); err != nil {
				return fmt.Errorf("restoring %s: %w", name, err)
			}

			continue
		}

		if err := s.Run.Run(ctx, "git", "rm", "-q", "-f", "--cached", endOfOptions, name); err != nil {
			return fmt.Errorf("removing %s: %w", name, err)
		}

		if err := os.Remove(filepath.Join(s.Dir, name)); err != nil && !os.IsNotExist(err) {
			return fmt.Errorf("removing %s: %w", name, err)
		}
	}

	if err := s.Run.Run(ctx, "git", "clean", "-fdq"); err != nil {
		return fmt.Errorf("cleaning up after the merge: %w", err)
	}

	return nil
}

// paths is the set of paths a git command lists, one a line.
func (s Sync) paths(ctx context.Context, args ...string) (map[string]bool, error) {
	out, err := s.Run.Output(ctx, "git", args...)
	if err != nil {
		return nil, fmt.Errorf("listing files: %w", err)
	}

	set := map[string]bool{}

	for _, name := range strings.Split(out, "\n") {
		if name != "" {
			set[name] = true
		}
	}

	return set, nil
}

// pin sets the upstream commit the server image builds.
func (s Sync) pin(commit string) error {
	path := filepath.Join(s.Dir, dockerfile)

	text, err := os.ReadFile(path) //nolint:gosec // the checkout's server/Dockerfile
	if err != nil {
		return fmt.Errorf("the server image's commit: %w", err)
	}

	text = pin.ReplaceAllLiteral(text, []byte("ARG UPSTREAM_COMMIT="+commit))
	if err := artifact.WriteFile(path, text); err != nil {
		return fmt.Errorf("the server image's commit: %w", err)
	}

	return nil
}

// writeEntries writes one changelog entry for the range, saying what it
// changes, and one more when the version the client reports to servers
// changed.
func (s Sync) writeEntries(ctx context.Context, base, head, count, changes string) error {
	dir := filepath.Join(s.Dir, entries)
	if err := artifact.MkdirAll(dir); err != nil {
		return fmt.Errorf("the changelog entries: %w", err)
	}

	now := s.Now.UTC().Format("2006-01-02T15:04:05") + ".000000+00:00"

	entry := fmt.Sprintf("kind: Upstream\n"+
		"body: \"Meridian59/Meridian59 [%s...%s](%s/%s...%s), %s commits, changing %s.\"\n"+
		"time: %s\n", short(base), short(head), compare, base, head, count, changes, now)
	if err := artifact.WriteFile(filepath.Join(dir, "upstream-sync.yaml"), []byte(entry)); err != nil {
		return fmt.Errorf("the changelog entries: %w", err)
	}

	was, is := s.clientVersion(ctx, base), s.clientVersion(ctx, head)
	if was == is {
		return nil
	}

	entry = fmt.Sprintf("kind: Changed\n"+
		"body: The client reports version %s to servers (was %s); "+
		"servers built from then on may refuse older clients.\n"+
		"time: %s\n", is, was, now)
	if err := artifact.WriteFile(filepath.Join(dir, "changed-client-version.yaml"), []byte(entry)); err != nil {
		return fmt.Errorf("the changelog entries: %w", err)
	}

	return nil
}

// clientVersion is the version the client reports to servers at a commit, as
// major.minor; a part clientd3d/client.h doesn't define there is empty.
func (s Sync) clientVersion(ctx context.Context, commit string) string {
	header, _ := s.Run.Output(ctx, "git", "show", commit+":clientd3d/client.h")

	return revision(header, "MAJOR_REV") + "." + revision(header, "MINOR_REV")
}

func revision(header, name string) string {
	define := regexp.MustCompile(`(?m)^#define ` + name + ` *([0-9]*)`)
	if match := define.FindStringSubmatch(header); match != nil {
		return match[1]
	}

	return ""
}

func short(commit string) string {
	if len(commit) > shortCommit {
		return commit[:shortCommit]
	}

	return commit
}
