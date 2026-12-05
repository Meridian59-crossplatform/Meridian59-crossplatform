package pullrequest

import (
	"bytes"
	"context"
	"errors"
	"os"
	"path/filepath"
	"reflect"
	"testing"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/command/commandtest"
)

func request(t *testing.T) Request {
	t.Helper()
	dir := t.TempDir()

	body := filepath.Join(dir, "0.2.0.md")
	if err := os.WriteFile(body, []byte("## 0.2.0\n\n- A bug.\n"), 0o644); err != nil {
		t.Fatal(err)
	}

	return Request{
		Branch:     "release/v0.2.0",
		Title:      "chore(release): v0.2.0",
		Label:      "release",
		BodyFile:   body,
		Repository: "Meridian59-crossplatform/Meridian59-crossplatform",
		IssueFile:  filepath.Join(dir, "issue.md"),
	}
}

var checks = []string{
	"gh workflow run build.yml --ref release/v0.2.0",
	"gh workflow run lint.yml --ref release/v0.2.0",
	"gh workflow run package.yml --ref release/v0.2.0",
	"gh workflow run server.yml --ref release/v0.2.0",
}

func TestOpenCreatesThePullRequest(t *testing.T) {
	req := request(t)
	run := &commandtest.Runner{}
	run.Stub("gh pr view", "", errors.New("no pull requests found"))

	var log bytes.Buffer
	if err := Open(context.Background(), run, req, &log); err != nil {
		t.Fatal(err)
	}

	want := append([]string{
		"gh pr view release/v0.2.0 --json state -q .state",
		`gh pr create --base master --head release/v0.2.0 --title "chore(release): v0.2.0" --label release ` +
			`--body-file ` + req.BodyFile,
	}, checks...)
	if got := run.Calls(); !reflect.DeepEqual(got, want) {
		t.Errorf("commands:\n got %q\nwant %q", got, want)
	}

	if log.Len() != 0 {
		t.Errorf("log = %q", log.String())
	}
}

func TestOpenUpdatesAnOpenPullRequest(t *testing.T) {
	req := request(t)
	run := &commandtest.Runner{}
	run.Stub("gh pr view", "OPEN\n", nil)

	if err := Open(context.Background(), run, req, &bytes.Buffer{}); err != nil {
		t.Fatal(err)
	}

	want := append([]string{
		"gh pr view release/v0.2.0 --json state -q .state",
		`gh pr edit release/v0.2.0 --title "chore(release): v0.2.0" --body-file ` + req.BodyFile,
	}, checks...)
	if got := run.Calls(); !reflect.DeepEqual(got, want) {
		t.Errorf("commands:\n got %q\nwant %q", got, want)
	}
}

func TestOpenCreatesAnewAfterAMergedPullRequest(t *testing.T) {
	req := request(t)
	run := &commandtest.Runner{}
	run.Stub("gh pr view", "MERGED\n", nil)

	if err := Open(context.Background(), run, req, &bytes.Buffer{}); err != nil {
		t.Fatal(err)
	}

	if got := run.Calls()[1]; got[:12] != "gh pr create" {
		t.Errorf("second command = %q", got)
	}
}

func TestOpenFallsBackToAnIssue(t *testing.T) {
	req := request(t)
	run := &commandtest.Runner{}
	run.Stub("gh pr view", "", errors.New("no pull requests found"))
	run.Stub("gh pr create", "", errors.New("GitHub Actions is not permitted to create or approve pull requests"))

	var log bytes.Buffer
	if err := Open(context.Background(), run, req, &log); err != nil {
		t.Fatal(err)
	}

	want := []string{
		"gh pr view release/v0.2.0 --json state -q .state",
		`gh pr create --base master --head release/v0.2.0 --title "chore(release): v0.2.0" --label release ` +
			`--body-file ` + req.BodyFile,
		`gh issue create --title "chore(release): v0.2.0" --label release --body-file ` + req.IssueFile,
	}
	if got := run.Calls(); !reflect.DeepEqual(got, want) {
		t.Errorf("commands:\n got %q\nwant %q", got, want)
	}

	issue, err := os.ReadFile(req.IssueFile)
	if err != nil {
		t.Fatal(err)
	}

	wantIssue := "Workflows here can't open pull requests, so this one needs opening by hand, labelled `release`:\n" +
		"\n" +
		"https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/compare/" +
		"master...release/v0.2.0?expand=1\n" +
		"\n" +
		"## 0.2.0\n\n- A bug.\n"
	if string(issue) != wantIssue {
		t.Errorf("issue:\n got %q\nwant %q", issue, wantIssue)
	}

	wantLog := "::warning::opened an issue instead: " +
		"allow GitHub Actions to create pull requests in the organization's settings\n"
	if log.String() != wantLog {
		t.Errorf("log = %q", log.String())
	}
}

func TestOpenFailsWhenTheIssueCantBeOpenedEither(t *testing.T) {
	run := &commandtest.Runner{}
	run.Stub("gh pr view", "", errors.New("none"))
	run.Stub("gh pr create", "", errors.New("not permitted"))
	run.Stub("gh issue create", "", errors.New("not permitted"))

	if err := Open(context.Background(), run, request(t), &bytes.Buffer{}); err == nil {
		t.Fatal("no error")
	}
}

func TestOpenFailsWhenTheUpdateFails(t *testing.T) {
	run := &commandtest.Runner{}
	run.Stub("gh pr view", "OPEN", nil)
	run.Stub("gh pr edit", "", errors.New("exit status 1"))

	if err := Open(context.Background(), run, request(t), &bytes.Buffer{}); err == nil {
		t.Fatal("no error")
	}

	if got := len(run.Calls()); got != 2 {
		t.Errorf("%d commands, want 2", got)
	}
}

func TestRunChecksStopsAtTheFirstFailure(t *testing.T) {
	run := &commandtest.Runner{}
	run.Stub("gh workflow run lint.yml", "", errors.New("exit status 1"))

	if err := RunChecks(context.Background(), run, "release/v0.2.0"); err == nil {
		t.Fatal("no error")
	}

	if got := run.Calls(); !reflect.DeepEqual(got, checks[:2]) {
		t.Errorf("commands = %q", got)
	}
}
