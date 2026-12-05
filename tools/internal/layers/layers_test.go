package layers

import (
	"os"
	"strings"
	"testing"
	"testing/fstest"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/repo"
)

// file is a file of these lines.
func file(lines ...string) *fstest.MapFile {
	return &fstest.MapFile{Data: []byte(strings.Join(lines, "\n") + "\n")}
}

func TestCheckPassesALayeredTree(t *testing.T) {
	tree := fstest.MapFS{
		"win32/domain/user32/window.cpp": file(`#include "host/host.h"`, `#include <stdio.h>`, `#include "gdiplus.h"`),
		"win32/domain/host/host.h":       file(`// infra/gtk is only mentioned`),
		"win32/domain/user32/window_test.c": file(
			`#include "../../infra/headless/host.h"`, `#include <gtk/gtk.h>`),
		"win32/domain/notes.txt": file(`#include <gtk/gtk.h>`),
		"win32/wine/font.c":      file(`#include "windef.h"`),
		"win32/infra/gtk/window.c": file(
			`#include <gtk/gtk.h>`, `#include "domain/host/host.h"`, `#include "../../domain/host/port.h"`),
		"win32/infra/appkit/window.m": file(`#import <AppKit/AppKit.h>`, `#include "domain/host/host.h"`),
		"win32/infra/headless/host.c": file(`#include "domain/host/host.h"`, `#include "infra/headless/surface.h"`),
	}

	found, err := Check(tree, Rules)
	if err != nil {
		t.Fatal(err)
	}

	for _, v := range found {
		t.Errorf("unexpected: %s", v)
	}
}

func TestCheckNamesEachBadInclude(t *testing.T) {
	tree := fstest.MapFS{
		"win32/domain/user32/window.cpp": file(
			`#include <stdio.h>`, `  #  include "infra/gtk/window.h"`, `#include <gtk/gtk.h>`),
		"win32/wine/font.inc":        file(`#include "../infra/headless/host.h"`),
		"win32/domain/gdi32/font.mm": {Data: []byte("#import <CoreText/CoreText.h>")},
		"win32/infra/gtk/window.c":   file(`#include "domain/user32/window.h"`, `#include "../../domain/hostile.h"`),
		"win32/infra/headless/host.c": file(
			`#include <glib.h>`, `#include "infra/gtk/window.h"`, `#include "../appkit/x.h"`),
	}

	found, err := Check(tree, Rules)
	if err != nil {
		t.Fatal(err)
	}

	want := []string{
		`win32/domain/user32/window.cpp:2: the domain includes an adapter's header:   #  include "infra/gtk/window.h"`,
		`win32/wine/font.inc:1: the domain includes an adapter's header: #include "../infra/headless/host.h"`,
		`win32/domain/gdi32/font.mm:1: the domain includes a toolkit's header: #import <CoreText/CoreText.h>`,
		`win32/domain/user32/window.cpp:3: the domain includes a toolkit's header: #include <gtk/gtk.h>`,
		`win32/infra/gtk/window.c:1: an adapter includes a domain header outside the port: ` +
			`#include "domain/user32/window.h"`,
		`win32/infra/gtk/window.c:2: an adapter includes a domain header outside the port: ` +
			`#include "../../domain/hostile.h"`,
		`win32/infra/headless/host.c:1: the headless host includes a toolkit's header: #include <glib.h>`,
		`win32/infra/headless/host.c:2: the headless host includes another adapter's header: ` +
			`#include "infra/gtk/window.h"`,
	}
	if len(found) != len(want) {
		t.Errorf("found %d violations, want %d", len(found), len(want))
	}

	for i, v := range found {
		if i < len(want) && v.String() != want[i] {
			t.Errorf("violation %d:\n got %s\nwant %s", i, v, want[i])
		}
	}
}

func TestCheckWithoutTheFolders(t *testing.T) {
	found, err := Check(fstest.MapFS{"README.md": file("x")}, Rules)
	if err != nil || len(found) != 0 {
		t.Errorf("Check = %v, %v", found, err)
	}
}

func TestThisTreeIsLayered(t *testing.T) {
	root, err := repo.Root(".")
	if err != nil {
		t.Skip(err)
	}

	found, err := Check(os.DirFS(root), Rules)
	if err != nil {
		t.Fatal(err)
	}

	for _, v := range found {
		t.Error(v)
	}
}
