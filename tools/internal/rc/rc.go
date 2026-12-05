// Package rc prepares Windows resource scripts (.rc) for Wine's wrc on Linux
// and macOS.  The file names in resource statements ("bitmap\\ICON1.ICO") are
// resolved to the files on disk, matching case-insensitively and with either
// separator, and written relative to the prepared script, which is where wrc
// looks for them; everything else is copied byte for byte.
package rc

import (
	"fmt"
	"os"
	"path/filepath"
	"regexp"
	"strings"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/artifact"
)

// maxLatin1 is the last character Latin-1 has.
const maxLatin1 = 0xff

// Extra is a resource of the build's own, added after the script's.
type Extra struct {
	// Name is the resource's name or number.
	Name string
	// Type is its resource type, such as ICON.
	Type string
	// File is the path of the file it holds.
	File string
}

// statement matches <name> <TYPE> [options] "file" at the start of a line.
// The whitespace classes are spelled out to include the vertical tab.
var statement = regexp.MustCompile(`(?m)^([ \t\n\r\f\v]*[^ \t\n\r\f\v]+[ \t\n\r\f\v]+` +
	`(?:ICON|BITMAP|CURSOR|AVI|RCDATA|WAVE|FONT|HTML|PNG)\b[^"\r\n]*")([^"\r\n]+)(")`)

// separators splits a file name of a script into its path elements.
var separators = regexp.MustCompile(`[\\/]+`)

// Prepare writes the script src as dst, with the extras appended.
func Prepare(src, dst string, extras []Extra) error {
	data, err := os.ReadFile(src) //nolint:gosec // the script the build names
	if err != nil {
		return err
	}

	srcDir, err := absDir(src)
	if err != nil {
		return err
	}

	dstDir, err := absDir(dst)
	if err != nil {
		return err
	}

	out, err := Rewrite(data, srcDir, dstDir)
	if err != nil {
		return fmt.Errorf("%s: %w", src, err)
	}

	for _, extra := range extras {
		path, err := filepath.Abs(extra.File)
		if err != nil {
			return err
		}

		if path, err = filepath.Rel(dstDir, path); err != nil {
			return err
		}

		line, err := latin1(fmt.Sprintf("\r\n%s %s \"%s\"\r\n", extra.Name, extra.Type, path))
		if err != nil {
			return err
		}

		out = append(out, line...)
	}

	return artifact.WriteFile(dst, out)
}

// Rewrite returns a script with the file names of its resource statements,
// which are relative to srcDir, replaced by paths relative to dstDir.  Both
// directories are absolute.
func Rewrite(data []byte, srcDir, dstDir string) ([]byte, error) {
	var out []byte

	last := 0

	for _, m := range statement.FindAllSubmatchIndex(data, -1) {
		// Scripts are in a Windows code page; Latin-1 keeps every byte.
		name := strings.ReplaceAll(fromLatin1(data[m[4]:m[5]]), `\\`, `\`)

		path, ok := resolve(srcDir, name)
		if !ok {
			return nil, fmt.Errorf("resource file not found: %s", name)
		}

		path, err := filepath.Rel(dstDir, path)
		if err != nil {
			return nil, err
		}

		encoded, err := latin1(path)
		if err != nil {
			return nil, err
		}

		out = append(out, data[last:m[4]]...)
		out = append(out, encoded...)
		last = m[5]
	}

	return append(out, data[last:]...), nil
}

// resolve finds the file a script names, relative to base, comparing each
// path element with the directory's entries without regard to case.
func resolve(base, name string) (string, bool) {
	path := base

	for _, part := range separators.Split(name, -1) {
		switch part {
		case "":
			continue
		case ".", "..":
			path = filepath.Join(path, part)

			continue
		}

		entries, err := os.ReadDir(path)
		if err != nil {
			return "", false
		}

		match := ""

		for _, entry := range entries {
			if strings.EqualFold(entry.Name(), part) {
				match = entry.Name()

				break
			}
		}

		if match == "" {
			return "", false
		}

		path = filepath.Join(path, match)
	}

	return path, true
}

// absDir returns the absolute path of the directory a file is in.
func absDir(file string) (string, error) {
	abs, err := filepath.Abs(file)
	if err != nil {
		return "", err
	}

	return filepath.Dir(abs), nil
}

// fromLatin1 returns Latin-1 bytes as a string.
func fromLatin1(data []byte) string {
	runes := make([]rune, len(data))
	for i, b := range data {
		runes[i] = rune(b)
	}

	return string(runes)
}

// latin1 returns a string as Latin-1 bytes.
func latin1(s string) ([]byte, error) {
	out := make([]byte, 0, len(s))
	for _, r := range s {
		if r > maxLatin1 {
			return nil, fmt.Errorf("%q can't be written in the script's encoding (Latin-1)", s)
		}

		out = append(out, byte(r)) //nolint:gosec // at most maxLatin1
	}

	return out, nil
}
