package tidy

import (
	"context"
	"errors"
	"io"
	"os"
	"path/filepath"
	"reflect"
	"strings"
	"sync"
	"testing"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/command/commandtest"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/repo"
)

const (
	root  = "/src/m59"
	build = "/src/m59/build/dev"
)

// compileCommands is a build's compile database: the fork's own files, one
// of them compiled twice and one named relative to the build, upstream's,
// Wine's, and a generated file under win32/ in the build tree.
const compileCommands = `[
  {"directory": "/src/m59/build/dev", "command": "c++ -c x", "file": "/src/m59/win32/main.cpp"},
  {"directory": "/src/m59/build/dev", "command": "c++ -c x", "file": "/src/m59/win32/domain/shell32.cpp"},
  {"directory": "/src/m59/build/dev", "command": "c++ -DTEST -c x", "file": "/src/m59/win32/domain/shell32.cpp"},
  {"directory": "/src/m59/build/dev", "command": "c++ -c x", "file": "../../app/start.cpp"},
  {"directory": "/src/m59/build/dev", "command": "c++ -c x", "file": "/src/m59/win32/infra/appkit/window.mm"},
  {"directory": "/src/m59/build/dev", "command": "cc -c x", "file": "/src/m59/clientd3d/client.c"},
  {"directory": "/src/m59/build/dev", "command": "cc -c x", "file": "/src/m59/build/dev/win32/res/client.c"},
  {"directory": "/src/m59/build/dev", "command": "cc -c x", "file": "/src/m59/build/dev/_deps/wine-src/dlls/tab.c"},
  {"directory": "/src/m59/build/dev", "command": "cc -c x", "file": "/src/m59/win32extra/x.c"},
  {"directory": "/src/m59/build/dev", "command": "cc -c x", "file": "/src/wine/win32/tab.c"}
]`

func TestUnitsAreTheForksOwn(t *testing.T) {
	units, err := Units([]byte(compileCommands), root, build)
	if err != nil {
		t.Fatal(err)
	}

	want := []string{"app/start.cpp", "win32/domain/shell32.cpp", "win32/infra/appkit/window.mm", "win32/main.cpp"}
	if !reflect.DeepEqual(units, want) {
		t.Errorf("units = %v, want %v", units, want)
	}
}

func TestUnitsOfABuildUnderTheLayer(t *testing.T) {
	database := `[{"directory": "/src/m59/win32/build", "file": "/src/m59/win32/build/gen.c"},
		{"directory": "/src/m59/win32/build", "file": "/src/m59/win32/main.cpp"}]`

	units, err := Units([]byte(database), root, "/src/m59/win32/build")
	if err != nil || !reflect.DeepEqual(units, []string{"win32/main.cpp"}) {
		t.Errorf("units = %v, %v", units, err)
	}
}

func TestUnitsOfABrokenDatabase(t *testing.T) {
	if _, err := Units([]byte("{"), root, build); err == nil || !strings.Contains(err.Error(), database) {
		t.Errorf("error = %v", err)
	}
}

func TestParse(t *testing.T) {
	output := strings.Join([]string{
		`/src/m59/win32/domain/shell32.cpp:12:3: error: the value returned by this function should not be ` +
			`disregarded; neglecting it may lead to errors [cert-err33-c,-warnings-as-errors]`,
		`   12 |   fclose(f);`,
		`      |   ^~~~~~`,
		`/src/m59/win32/domain/shell32.cpp:12:3: note: cast the expression to void to silence this warning`,
		`/src/m59/win32/domain/user32/../text.h:7:1: warning: 'atoi' used to convert a string [bugprone-a,cert-b]`,
		`/usr/include/stdio.h:1:1: error: unknown type name 'x' [clang-diagnostic-error]`,
		`12 warnings generated.`,
		`an odd line: with [brackets]`,
	}, "\n")

	want := []Finding{
		{
			"win32/domain/shell32.cpp", 12, 3,
			"the value returned by this function should not be disregarded; neglecting it may lead to errors",
			"cert-err33-c",
		},
		{"win32/domain/text.h", 7, 1, "'atoi' used to convert a string", "bugprone-a,cert-b"},
		{"/usr/include/stdio.h", 1, 1, "unknown type name 'x'", "clang-diagnostic-error"},
	}
	if found := Parse(output, root); !reflect.DeepEqual(found, want) {
		t.Errorf("found %v\n want %v", found, want)
	}

	line := "win32/domain/text.h:7:1: 'atoi' used to convert a string [bugprone-a,cert-b]"
	if got := want[1].String(); got != line {
		t.Errorf("String = %s, want %s", got, line)
	}
}

func TestFind(t *testing.T) {
	onPath := func(name string) (string, error) { return "/usr/bin/" + name, nil }
	missing := func(string) (string, error) { return "", errors.New("not found") }

	if program, err := Find("/opt/llvm/bin/clang-tidy", missing); err != nil || program != "/opt/llvm/bin/clang-tidy" {
		t.Errorf("named: %s, %v", program, err)
	}

	if program, err := Find("", onPath); err != nil || program != "/usr/bin/clang-tidy" {
		t.Errorf("on PATH: %s, %v", program, err)
	}

	_, err := Find("", missing)
	if err == nil || !strings.Contains(err.Error(), "pipx install clang-tidy=="+Version) ||
		!strings.Contains(err.Error(), "CLANG_TIDY") {
		t.Errorf("missing: %v", err)
	}
}

// tree makes a checkout with a build that compiled these files, and returns
// its root and the build's directory.
func tree(t *testing.T, files ...string) (string, string) {
	t.Helper()

	root := t.TempDir()
	build := filepath.Join(root, "build", "dev")

	if err := os.MkdirAll(build, 0o755); err != nil {
		t.Fatal(err)
	}

	entries := make([]string, 0, len(files))
	for _, file := range files {
		entries = append(entries, `{"directory": "`+build+`", "file": "`+filepath.Join(root, file)+`"}`)
	}

	data := "[" + strings.Join(entries, ",") + "]"
	if err := os.WriteFile(filepath.Join(build, database), []byte(data), 0o644); err != nil {
		t.Fatal(err)
	}

	return root, build
}

func TestDoRunsEachUnitAndJoinsTheFindings(t *testing.T) {
	root, build := tree(t, "win32/b.cpp", "win32/a.cpp", "clientd3d/client.c", "app/start.cpp")

	// Both units include a header with a finding; b.cpp has one of its own,
	// which makes clang-tidy fail.
	header := filepath.Join(root, "win32/domain/x.h") + ":3:1: error: in a header [misc-x,-warnings-as-errors]\n"
	run := &commandtest.Runner{}
	run.Stub("clang-tidy --version", "LLVM version "+Version, nil)
	run.Stub("clang-tidy -p "+build+" --quiet "+filepath.Join(root, "win32/a.cpp"), header, errors.New("exit status 1"))
	run.Stub("clang-tidy -p "+build+" --quiet "+filepath.Join(root, "win32/b.cpp"),
		header+filepath.Join(root, "win32/b.cpp")+":9:2: error: in b [bugprone-y,-warnings-as-errors]\n",
		errors.New("exit status 1"))

	var out strings.Builder

	check := Check{Run: run, Program: "clang-tidy", Root: root, Jobs: 3, Stdout: &out}

	found, err := check.Do(context.Background(), build)
	if err != nil {
		t.Fatal(err)
	}

	want := []Finding{
		{"win32/b.cpp", 9, 2, "in b", "bugprone-y"},
		{"win32/domain/x.h", 3, 1, "in a header", "misc-x"},
	}
	if !reflect.DeepEqual(found, want) {
		t.Errorf("found %v, want %v", found, want)
	}

	if calls := run.Calls(); len(calls) != 4 {
		t.Errorf("ran %v, want the version and three units", calls)
	}

	if out.String() != "clang-tidy: 3 translation units\n" {
		t.Errorf("printed %q", out.String())
	}
}

func TestDoOnACleanBuild(t *testing.T) {
	root, build := tree(t, "win32/a.cpp")

	check := Check{Run: &commandtest.Runner{}, Program: "clang-tidy", Root: root, Stdout: io.Discard}
	if found, err := check.Do(context.Background(), build); err != nil || len(found) != 0 {
		t.Errorf("Do = %v, %v", found, err)
	}
}

func TestDoFailsWhenClangTidyDoes(t *testing.T) {
	root, build := tree(t, "win32/a.cpp", "win32/b.cpp")

	run := &commandtest.Runner{}
	run.Stub("clang-tidy -p "+build+" --quiet "+filepath.Join(root, "win32/b.cpp"),
		"Error while processing b.cpp.\n", errors.New("exit status 1"))

	check := Check{Run: run, Program: "clang-tidy", Root: root, Jobs: 2, Stdout: io.Discard}

	_, err := check.Do(context.Background(), build)
	if err == nil || !strings.Contains(err.Error(), "win32/b.cpp: exit status 1\nError while processing b.cpp.") {
		t.Errorf("error = %v", err)
	}
}

func TestDoNeedsTheDatabaseAndSomethingInIt(t *testing.T) {
	check := Check{Run: &commandtest.Runner{}, Program: "clang-tidy", Root: t.TempDir(), Stdout: io.Discard}
	if _, err := check.Do(context.Background(), check.Root); err == nil ||
		!strings.Contains(err.Error(), "CMAKE_EXPORT_COMPILE_COMMANDS") {
		t.Errorf("without a database: %v", err)
	}

	root, build := tree(t, "clientd3d/client.c")

	check.Root = root
	if _, err := check.Do(context.Background(), build); err == nil ||
		!strings.Contains(err.Error(), "names nothing under win32/ or app/") {
		t.Errorf("with nothing of the fork's: %v", err)
	}
}

func TestDoSaysWhenTheVersionIsAnother(t *testing.T) {
	root, build := tree(t, "win32/a.cpp")

	run := &commandtest.Runner{}
	run.Stub("clang-tidy --version", "Debian LLVM version 19.1.7\n  Optimized build.", nil)

	var out strings.Builder

	check := Check{Run: run, Program: "clang-tidy", Root: root, Stdout: &out}
	if _, err := check.Do(context.Background(), build); err != nil {
		t.Fatal(err)
	}

	if !strings.Contains(out.String(), "this is version 19.1.7; the checks are written for "+Version) {
		t.Errorf("printed %q", out.String())
	}
}

func TestSDK(t *testing.T) {
	run := &commandtest.Runner{}
	run.Stub("xcrun --show-sdk-path", "/Applications/Xcode.app/SDKs/MacOSX.sdk\n", nil)

	sdk, err := SDK(context.Background(), run, "darwin", "")
	if err != nil || sdk != "/Applications/Xcode.app/SDKs/MacOSX.sdk" {
		t.Errorf("on macOS: %q, %v", sdk, err)
	}

	for _, test := range [][2]string{{"linux", ""}, {"darwin", "/sdk"}} {
		if sdk, err := SDK(context.Background(), run, test[0], test[1]); err != nil || sdk != "" {
			t.Errorf("on %s with SDKROOT=%q: %q, %v", test[0], test[1], sdk, err)
		}
	}

	if calls := run.Calls(); len(calls) != 1 {
		t.Errorf("ran %v, want xcrun once", calls)
	}

	run.Stub("xcrun --show-sdk-path", "", errors.New("exit status 1"))

	if _, err := SDK(context.Background(), run, "darwin", ""); err == nil ||
		!strings.Contains(err.Error(), "the macOS SDK") {
		t.Errorf("without xcrun: %v", err)
	}
}

func TestDoNamesTheSDK(t *testing.T) {
	root, build := tree(t, "win32/infra/appkit/top.mm")

	run := &commandtest.Runner{}

	check := Check{Run: run, Program: "clang-tidy", Root: root, SDK: "/sdk", Stdout: io.Discard}
	if _, err := check.Do(context.Background(), build); err != nil {
		t.Fatal(err)
	}

	want := "clang-tidy -p " + build + " --quiet --extra-arg-before=-isysroot --extra-arg-before=/sdk " +
		filepath.Join(root, "win32/infra/appkit/top.mm")
	if calls := run.Calls(); len(calls) != 2 || calls[1] != want {
		t.Errorf("ran %v, want %s", calls, want)
	}
}

// limited counts how many commands run at once.
type limited struct {
	mu          sync.Mutex
	now, most   int
	once        sync.Once
	bothRunning chan struct{}
}

func (l *limited) Output(context.Context, string, ...string) (string, error) { return "", nil }

func (l *limited) CombinedOutput(_ context.Context, _ string, args ...string) (string, error) {
	if len(args) == 1 {
		return "", nil
	}

	l.mu.Lock()

	l.now++
	l.most = max(l.most, l.now)

	if l.now == 2 {
		l.once.Do(func() { close(l.bothRunning) })
	}
	l.mu.Unlock()

	// Hold the first until a second runs beside it.
	<-l.bothRunning

	l.mu.Lock()
	l.now--
	l.mu.Unlock()

	return "", nil
}

func TestDoRunsAsManyAtOnceAsJobs(t *testing.T) {
	root, build := tree(t, "win32/a.cpp", "win32/b.cpp", "win32/c.cpp", "win32/d.cpp")

	run := &limited{bothRunning: make(chan struct{})}

	check := Check{Run: run, Program: "clang-tidy", Root: root, Jobs: 2, Stdout: io.Discard}
	if _, err := check.Do(context.Background(), build); err != nil {
		t.Fatal(err)
	}

	if run.most != 2 {
		t.Errorf("%d ran at once, want 2", run.most)
	}
}

// The install scripts pin the clang-tidy the checks are written for.
func TestTheInstallScriptsPinTheVersion(t *testing.T) {
	root, err := repo.Root(".")
	if err != nil {
		t.Skip(err)
	}

	for _, script := range []string{"install-linux-packages.sh", "install-macos-packages.sh"} {
		data, err := os.ReadFile(filepath.Join(root, ".github", "scripts", script))
		if err != nil {
			t.Fatal(err)
		}

		if !strings.Contains(string(data), "clang-tidy=="+Version) {
			t.Errorf("%s doesn't install clang-tidy==%s", script, Version)
		}
	}
}
