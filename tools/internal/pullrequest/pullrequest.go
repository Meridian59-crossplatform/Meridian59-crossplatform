// Package pullrequest opens the pull requests the workflows make, and starts
// their checks.
package pullrequest

import (
	"context"
	"errors"
	"fmt"
	"io"
	"os"
	"strings"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/actions"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/artifact"
)

// Checks are the workflows that check a pull request.
var Checks = []string{"build.yml", "lint.yml", "package.yml", "server.yml"}

// runner runs gh.
type runner interface {
	Run(ctx context.Context, name string, args ...string) error
	Output(ctx context.Context, name string, args ...string) (string, error)
}

// Request is a pull request to master from a pushed branch.
type Request struct {
	// Branch is the pushed branch.
	Branch string
	// Title is the pull request's title.
	Title string
	// Label is the label a new pull request gets.
	Label string
	// BodyFile is the file with the pull request's description.
	BodyFile string
	// Repository is the repository on GitHub, as owner/name.
	Repository string
	// IssueFile is where the description of the issue is written, when one
	// is opened instead.
	IssueFile string
}

// Open opens the pull request, or updates the one that's open for the
// branch, and starts its checks. Where the organization doesn't let workflows
// open pull requests, it opens an issue with the link to open it by hand
// instead, and says so on log.
func Open(ctx context.Context, run runner, req Request, log io.Writer) error {
	// No pull request for the branch is a failure of gh's, and an answer here.
	state, _ := run.Output(ctx, "gh", "pr", "view", req.Branch, "--json", "state", "-q", ".state")
	if strings.Contains(state, "OPEN") {
		err := run.Run(ctx, "gh", "pr", "edit", req.Branch, "--title", req.Title, "--body-file", req.BodyFile)
		if err != nil {
			return fmt.Errorf("updating the pull request: %w", err)
		}
	} else if err := run.Run(ctx, "gh", "pr", "create", "--base", "master", "--head", req.Branch,
		"--title", req.Title, "--label", req.Label, "--body-file", req.BodyFile); err != nil {
		if err := openIssue(ctx, run, req); err != nil {
			return err
		}

		actions.Warningf(log, "opened an issue instead: "+
			"allow GitHub Actions to create pull requests in the organization's settings")

		return nil
	}

	return RunChecks(ctx, run, req.Branch)
}

func openIssue(ctx context.Context, run runner, req Request) error {
	if req.Repository == "" {
		return errors.New("opening an issue instead of the pull request: GITHUB_REPOSITORY isn't set")
	}

	body, err := os.ReadFile(req.BodyFile)
	if err != nil {
		return fmt.Errorf("the pull request's description: %w", err)
	}

	text := fmt.Sprintf("Workflows here can't open pull requests, so this one needs opening by hand, labelled `%s`:\n"+
		"\nhttps://github.com/%s/compare/master...%s?expand=1\n\n%s", req.Label, req.Repository, req.Branch, body)
	if err = artifact.WriteFile(req.IssueFile, []byte(text)); err != nil {
		return fmt.Errorf("the issue's description: %w", err)
	}

	err = run.Run(ctx, "gh", "issue", "create", "--title", req.Title, "--label", req.Label,
		"--body-file", req.IssueFile)
	if err != nil {
		return fmt.Errorf("opening an issue instead of the pull request: %w", err)
	}

	return nil
}

// RunChecks starts the pull request checks on a branch. A pull request opened
// with the workflow's own token doesn't start workflows by itself; these
// report on its head commit.
func RunChecks(ctx context.Context, run runner, branch string) error {
	for _, workflow := range Checks {
		if err := run.Run(ctx, "gh", "workflow", "run", workflow, "--ref", branch); err != nil {
			return fmt.Errorf("starting the checks: %w", err)
		}
	}

	return nil
}
