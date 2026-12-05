package main

import (
	"context"
	"strings"
	"testing"
)

func TestRunRefusesWhatItDoesntKnow(t *testing.T) {
	tests := []struct {
		args    []string
		message string
	}{
		{nil, "usage: ci <command>"},
		{[]string{"deploy"}, "unknown command deploy"},
		{[]string{"check-layers", "win32"}, "usage: ci check-layers"},
		{[]string{"tidy"}, "usage: ci tidy [-j jobs] <build directory>"},
		{[]string{"release-notes"}, "usage: ci release-notes <version>"},
		{[]string{"open-pr", "branch", "title"}, "usage: ci open-pr <branch> <title> <label> <body file>"},
		{[]string{"run-checks"}, "usage: ci run-checks <branch>"},
		{[]string{"upstream-sync", "now"}, "usage: ci upstream-sync"},
		{[]string{"server-test"}, "usage: ci server-test [-name name] <image>"},
		{[]string{"smoke-test"}, "usage: ci smoke-test <package>"},
	}
	for _, test := range tests {
		_, err := run(context.Background(), test.args)
		if err == nil || !strings.HasPrefix(err.Error(), test.message) {
			t.Errorf("ci %v: error = %v, want %s", test.args, err, test.message)
		}
	}
}

func TestEveryCommandIsInTheUsage(t *testing.T) {
	for name := range commands {
		if !strings.Contains(usage, "\n  "+name) {
			t.Errorf("the usage doesn't name %s", name)
		}
	}
}
