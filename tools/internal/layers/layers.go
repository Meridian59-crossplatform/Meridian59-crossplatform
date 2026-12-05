// Package layers checks the Win32 layer's layering by its #includes.
//
// The domain (win32/domain, with Wine's parts in win32/wine) knows no adapter
// and no toolkit, and an adapter (win32/infra/*) knows nothing of the domain
// but its port (win32/domain/host). The headless host (win32/infra/headless)
// is an adapter with no toolkit, and knows no other adapter. The test programs
// next to the code (*_test.c) belong to no layer and aren't checked.
package layers

import (
	"bufio"
	"errors"
	"fmt"
	"io/fs"
	"path"
	"regexp"
	"strings"
)

// include matches a line up to the quote or bracket that opens an included
// header's name.
const include = `^[[:space:]]*#[[:space:]]*(include|import)[[:space:]]*[<"]`

// toolkit matches the start of a toolkit header's name.
const toolkit = `(gtk|gdk|gdk-pixbuf|glib|glib-unix|glib-object|gio|pango|cairo|epoxy|fontconfig|` +
	`AppKit|Cocoa|CoreText|Carbon)[/.]`

// The layers' folders, relative to the checkout's root.
const (
	domainDir   = "win32/domain"
	wineDir     = "win32/wine"
	adaptersDir = "win32/infra"
	headlessDir = "win32/infra/headless"
)

// extensions are the files checked.
var extensions = []string{".h", ".c", ".cpp", ".m", ".mm", ".inc"}

// Rule forbids the files under some folders an include.
type Rule struct {
	// What says what is wrong with such an include.
	What string
	// Header is a regular expression for the start of the forbidden header's
	// name, as written after the include's quote or bracket.
	Header string
	// Dirs are the folders the rule holds in, relative to the checkout's root.
	Dirs []string
}

// Rules are the Win32 layer's.
var Rules = []Rule{
	{"the domain includes an adapter's header", `([./]*/)?infra/`, []string{domainDir, wineDir}},
	{"the domain includes a toolkit's header", toolkit, []string{domainDir, wineDir}},
	{
		"an adapter includes a domain header outside the port",
		`([./]*/)?domain/([^h]|h[^o]|ho[^s]|hos[^t]|host[^/])`,
		[]string{adaptersDir},
	},
	{"the headless host includes a toolkit's header", toolkit, []string{headlessDir}},
	{
		"the headless host includes another adapter's header",
		`([./]*/)?infra/(gtk|appkit)/`,
		[]string{headlessDir},
	},
}

// Violation is an include that breaks a rule.
type Violation struct {
	// File is the including file, relative to the checkout's root.
	File string
	// Line is the include's line in it, from 1.
	Line int
	// What is the broken rule's What.
	What string
	// Text is the line itself.
	Text string
}

// String is the violation as file:line: what: text.
func (v Violation) String() string {
	return fmt.Sprintf("%s:%d: %s: %s", v.File, v.Line, v.What, v.Text)
}

// Check returns the includes under root that break rules, rule by rule and
// file by file. A folder a rule names that isn't there breaks nothing.
func Check(root fs.FS, rules []Rule) ([]Violation, error) {
	var found []Violation

	for _, rule := range rules {
		forbidden, err := regexp.Compile(include + rule.Header)
		if err != nil {
			return nil, fmt.Errorf("rule %q: %w", rule.What, err)
		}

		for _, dir := range rule.Dirs {
			broken, walkErr := rule.check(root, dir, forbidden)
			if walkErr != nil && (!errors.Is(walkErr, fs.ErrNotExist) || !missing(root, dir)) {
				return nil, fmt.Errorf("checking %s: %w", dir, walkErr)
			}

			found = append(found, broken...)
		}
	}

	return found, nil
}

// check returns the includes under one of the rule's folders that forbidden
// matches, file by file.
func (r Rule) check(root fs.FS, dir string, forbidden *regexp.Regexp) ([]Violation, error) {
	var found []Violation

	err := fs.WalkDir(root, dir, func(name string, entry fs.DirEntry, err error) error {
		if err != nil {
			return err
		}

		if entry.IsDir() || !checked(name) {
			return nil
		}

		lines, err := matches(root, name, forbidden)
		if err != nil {
			return err
		}

		for _, line := range lines {
			found = append(found, Violation{File: name, Line: line.number, What: r.What, Text: line.text})
		}

		return nil
	})

	return found, err
}

// checked reports whether a file is one whose includes count.
func checked(name string) bool {
	if strings.HasSuffix(name, "_test.c") {
		return false
	}

	ext := path.Ext(name)
	for _, known := range extensions {
		if ext == known {
			return true
		}
	}

	return false
}

func missing(root fs.FS, dir string) bool {
	_, err := fs.Stat(root, dir)

	return errors.Is(err, fs.ErrNotExist)
}

type match struct {
	number int
	text   string
}

func matches(root fs.FS, name string, pattern *regexp.Regexp) ([]match, error) {
	file, err := root.Open(name)
	if err != nil {
		return nil, err
	}

	defer func() { _ = file.Close() }()

	var found []match

	reader := bufio.NewReader(file)
	for number := 1; ; number++ {
		text, err := reader.ReadString('\n')

		text = strings.TrimRight(text, "\r\n")
		if pattern.MatchString(text) {
			found = append(found, match{number, text})
		}

		if err != nil {
			break
		}
	}

	return found, nil
}
