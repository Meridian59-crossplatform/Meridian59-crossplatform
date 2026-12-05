package command

import (
	"context"
	"strings"
	"testing"
)

func TestLine(t *testing.T) {
	got := Line("gh", "pr", "edit", "sync/upstream", "--title", "chore: a title", "")

	want := `gh pr edit sync/upstream --title "chore: a title" ""`
	if got != want {
		t.Errorf("Line = %s, want %s", got, want)
	}
}

func TestOutput(t *testing.T) {
	out, err := Exec{}.Output(context.Background(), "sh", "-c", "echo one; echo two; echo hidden >&2")
	if err != nil {
		t.Fatal(err)
	}

	if out != "one\ntwo" {
		t.Errorf("Output = %q", out)
	}
}

func TestOutputFailure(t *testing.T) {
	_, err := Exec{}.Output(context.Background(), "sh", "-c", "echo why >&2; exit 3")
	if err == nil {
		t.Fatal("no error")
	}

	for _, part := range []string{"exit status 3", "why"} {
		if !strings.Contains(err.Error(), part) {
			t.Errorf("error %q doesn't have %q", err, part)
		}
	}
}

func TestCombinedOutputInDir(t *testing.T) {
	dir := t.TempDir()

	out, err := Exec{Dir: dir}.CombinedOutput(context.Background(), "sh", "-c", "pwd; echo err >&2")
	if err != nil {
		t.Fatal(err)
	}

	if !strings.Contains(out, "err") || !strings.Contains(out, dir[strings.LastIndex(dir, "/"):]) {
		t.Errorf("CombinedOutput = %q", out)
	}
}

func TestRunFailure(t *testing.T) {
	if err := (Exec{}).Run(context.Background(), "sh", "-c", "exit 1"); err == nil {
		t.Fatal("no error")
	}
}
