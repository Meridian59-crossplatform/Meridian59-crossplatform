// Command ci is what the workflows in .github/workflows run, and what checks
// the same things on a developer's machine:
//
//	ci check-layers
//	    Check the Win32 layer's layering by its #includes.
//	ci tidy [-j jobs] <build directory>
//	    Run clang-tidy on the build's translation units under win32/ and
//	    app/, as many at once as there are processors unless -j says
//	    otherwise. The build needs its compile_commands.json, which the dev
//	    preset exports. CLANG_TIDY names the clang-tidy to run instead of the
//	    one on PATH.
//	ci release-prepare
//	    Pick the release's version and batch the changelog for it:
//	    VERSION_INPUT if given, otherwise what changie works out from the
//	    unreleased entries. Writes tag= and version= to GITHUB_OUTPUT.
//	ci release-notes <version>
//	    Print a release's notes: its changelog and the upstream commit it's
//	    built on.
//	ci open-pr <branch> <title> <label> <body file>
//	    Open (or update) a pull request from a pushed branch, and start its
//	    checks. Where the organization doesn't let workflows open pull
//	    requests, open an issue with the link to open it by hand instead.
//	ci run-checks <branch>
//	    Start the pull request checks on a branch.
//	ci upstream-sync
//	    Merge Meridian59/Meridian59's master into a sync/upstream branch made
//	    from the current HEAD. Exit status: 0 merged (branch committed),
//	    2 nothing for the client or the server changed, 3 conflicts in kept
//	    files (their names on standard output, the merge left in place).
//	    UPSTREAM_URL names another repository to merge from, for trying it
//	    out. `go run` turns every failure into status 1: build the command
//	    where the status matters.
//	ci server-test [-name name] <image>
//	    Start a server image on a new game and check what the docs promise.
//	ci smoke-test <package>
//	    Start a packaged client (a .tar.xz or a .dmg) on an empty game
//	    folder: it must make the folder and stay up for 10 seconds.
//
// Every command runs in the checkout's root, wherever it's started from:
// relative paths in its arguments are relative to the root.
package main

import (
	"context"
	"errors"
	"flag"
	"fmt"
	"os"
	"os/exec"
	"os/signal"
	"path/filepath"
	"runtime"
	"strings"
	"syscall"
	"time"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/actions"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/command"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/layers"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/pullrequest"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/release"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/repo"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/servertest"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/smoke"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/tidy"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/upstream"
)

const usage = `usage: ci <command> [arguments]

  check-layers
  tidy [-j jobs] <build directory>
  release-prepare
  release-notes <version>
  open-pr <branch> <title> <label> <body file>
  run-checks <branch>
  upstream-sync
  server-test [-name name] <image>
  smoke-test <package>`

const (
	// The exit statuses of upstream-sync that aren't failures.
	statusUnchanged = 2
	statusConflicts = 3
	// smokeUptime is how long smoke-test's client has to stay up.
	smokeUptime = 10 * time.Second
)

// A command returns the status to exit with when it didn't fail.
var commands = map[string]func(ctx context.Context, root string, args []string) (int, error){
	"check-layers":    checkLayers,
	"tidy":            tidyBuild,
	"release-prepare": releasePrepare,
	"release-notes":   releaseNotes,
	"open-pr":         openPR,
	"run-checks":      runChecks,
	"upstream-sync":   upstreamSync,
	"server-test":     serverTest,
	"smoke-test":      smokeTest,
}

func main() {
	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()

	status, err := run(ctx, os.Args[1:])
	if err != nil {
		if actions.Running() {
			actions.Errorf(os.Stderr, "%v", err)
		} else {
			fmt.Fprintln(os.Stderr, "ci:", err)
		}

		os.Exit(1)
	}

	os.Exit(status)
}

func run(ctx context.Context, args []string) (int, error) {
	if len(args) == 0 {
		return 0, errors.New(usage)
	}

	cmd, ok := commands[args[0]]
	if !ok {
		return 0, fmt.Errorf("unknown command %s\n%s", args[0], usage)
	}

	root, err := repo.Enter()
	if err != nil {
		return 0, err
	}

	return cmd(ctx, root, args[1:])
}

// arguments checks that a command got as many arguments as it names.
func arguments(args []string, names string, count int) error {
	if len(args) != count {
		return errors.New("usage: ci " + names)
	}

	return nil
}

func checkLayers(_ context.Context, root string, args []string) (int, error) {
	if err := arguments(args, "check-layers", 0); err != nil {
		return 0, err
	}

	found, err := layers.Check(os.DirFS(root), layers.Rules)
	if err != nil {
		return 0, err
	}

	if len(found) == 0 {
		return 0, nil
	}

	for _, v := range found {
		actions.FileErrorf(os.Stderr, v.File, v.Line, "%s", v)
	}

	return 0, errors.New("the Win32 layer's includes cross its layers")
}

func tidyBuild(ctx context.Context, root string, args []string) (int, error) {
	flags := flag.NewFlagSet("tidy", flag.ContinueOnError)

	jobs := flags.Int("j", runtime.NumCPU(), "how many translation units to check at once")
	if err := flags.Parse(args); err != nil {
		return 0, err
	}

	if err := arguments(flags.Args(), "tidy [-j jobs] <build directory>", 1); err != nil {
		return 0, err
	}

	build, err := filepath.Abs(flags.Arg(0))
	if err != nil {
		return 0, err
	}

	program, err := tidy.Find(os.Getenv("CLANG_TIDY"), exec.LookPath)
	if err != nil {
		return 0, err
	}

	sdk, err := tidy.SDK(ctx, command.Exec{}, runtime.GOOS, os.Getenv("SDKROOT"))
	if err != nil {
		return 0, err
	}

	check := tidy.Check{Run: command.Exec{}, Program: program, Root: root, SDK: sdk, Jobs: *jobs, Stdout: os.Stdout}

	found, err := check.Do(ctx, build)
	if err != nil || len(found) == 0 {
		return 0, err
	}

	for _, f := range found {
		if actions.Running() {
			actions.FileErrorf(os.Stderr, f.File, f.Line, "%s", f)
		} else {
			fmt.Fprintln(os.Stderr, f)
		}
	}

	return 0, fmt.Errorf("clang-tidy's findings in the fork's own code: %d", len(found))
}

func releasePrepare(ctx context.Context, root string, args []string) (int, error) {
	if err := arguments(args, "release-prepare", 0); err != nil {
		return 0, err
	}

	version, err := release.Prepare(ctx, command.Exec{}, root, os.Getenv("VERSION_INPUT"))
	if err != nil {
		return 0, err
	}

	return 0, actions.SetOutputs(os.Stdout, "tag=v"+version, "version="+version)
}

func releaseNotes(ctx context.Context, root string, args []string) (int, error) {
	if err := arguments(args, "release-notes <version>", 1); err != nil {
		return 0, err
	}

	return 0, release.Notes(ctx, command.Exec{}, root, args[0], os.Stdout)
}

func openPR(ctx context.Context, _ string, args []string) (int, error) {
	names := []string{"<branch>", "<title>", "<label>", "<body file>"}
	if err := arguments(args, "open-pr "+strings.Join(names, " "), len(names)); err != nil {
		return 0, err
	}

	request := pullrequest.Request{
		Branch:     args[0],
		Title:      args[1],
		Label:      args[2],
		BodyFile:   args[3],
		Repository: os.Getenv("GITHUB_REPOSITORY"),
		IssueFile:  "issue.md",
	}

	return 0, pullrequest.Open(ctx, command.Exec{}, request, os.Stdout)
}

func runChecks(ctx context.Context, _ string, args []string) (int, error) {
	if err := arguments(args, "run-checks <branch>", 1); err != nil {
		return 0, err
	}

	return 0, pullrequest.RunChecks(ctx, command.Exec{}, args[0])
}

func upstreamSync(ctx context.Context, root string, args []string) (int, error) {
	if err := arguments(args, "upstream-sync", 0); err != nil {
		return 0, err
	}

	sync := upstream.Sync{
		Run:    command.Exec{},
		Dir:    root,
		URL:    os.Getenv("UPSTREAM_URL"),
		Now:    time.Now(),
		Stdout: os.Stdout,
	}

	outcome, err := sync.Do(ctx)
	if err != nil {
		return 0, err
	}

	switch outcome {
	case upstream.Unchanged:
		return statusUnchanged, nil
	case upstream.Conflicts:
		return statusConflicts, nil
	}

	return 0, nil
}

func serverTest(ctx context.Context, _ string, args []string) (int, error) {
	flags := flag.NewFlagSet("server-test", flag.ContinueOnError)

	name := flags.String("name", fmt.Sprintf("blakserv-test-%d", os.Getpid()),
		"the container's and its volume's name")
	if err := flags.Parse(args); err != nil {
		return 0, err
	}

	if err := arguments(flags.Args(), "server-test [-name name] <image>", 1); err != nil {
		return 0, err
	}

	test := servertest.Test{
		Run:    command.Exec{},
		Image:  flags.Arg(0),
		Name:   *name,
		User:   fmt.Sprintf("%d:%d", os.Getuid(), os.Getgid()),
		Sleep:  time.Sleep,
		Stdout: os.Stdout,
		Stderr: os.Stderr,
	}

	return 0, test.Do(ctx)
}

func smokeTest(ctx context.Context, _ string, args []string) (int, error) {
	if err := arguments(args, "smoke-test <package>", 1); err != nil {
		return 0, err
	}

	test := smoke.Test{Run: command.Exec{}, Start: smoke.Start, Uptime: smokeUptime, Stdout: os.Stdout}

	return 0, test.Do(ctx, args[0])
}
