// Package def writes a client module's exports as a C table: the names and
// ordinals of its module definition file (.def), each with the address of the
// symbol its object files define for it, which GetProcAddress reads
// (m59_ordinal_exports), and the module's DllMain for LoadLibrary.
//
// The modules' sources compile as C++, so their symbols are mangled: each
// name is found as its plain or mangled symbol, and the table refers to it by
// that assembler name.
package def

import (
	"errors"
	"fmt"
	"os"
	"os/exec"
	"regexp"
	"runtime"
	"sort"
	"strconv"
	"strings"
	"unicode"
	"unicode/utf8"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/artifact"
)

const (
	// entryPoint is the function LoadLibrary calls in a module.
	entryPoint = "DllMain"
	// exportsSection is the statement that starts a .def file's exports.
	exportsSection = "EXPORTS"
)

// Export is one entry of a .def file's EXPORTS section.
type Export struct {
	// Name is the exported name.
	Name string
	// Ordinal is its ordinal, or 0 without one.
	Ordinal int
}

var (
	keyword = regexp.MustCompile(`^[A-Z]+\b`)
	export  = regexp.MustCompile(`^(\w+)(?:\s*=\s*\w+)?\s*(?:@\s*(\d+))?`)
)

// Parse returns the exports of a .def file's text, in its order.
func Parse(text string) ([]Export, error) {
	var exports []Export

	inExports := false

	lines := strings.FieldsFunc(text, func(r rune) bool { return r == '\n' || r == '\r' })
	for _, line := range lines {
		line, _, _ = strings.Cut(line, ";") // a comment

		line = strings.TrimSpace(line)
		if line == "" {
			continue
		}

		if keyword.MatchString(line) {
			switch word := strings.Fields(line)[0]; word {
			case exportsSection, "LIBRARY", "DESCRIPTION", "HEAPSIZE", "STACKSIZE", "SECTIONS", "VERSION":
				inExports = word == exportsSection

				continue
			}
		}

		if !inExports {
			continue
		}

		m := export.FindStringSubmatch(line)
		if m == nil {
			continue
		}

		ordinal := 0

		if m[2] != "" {
			var err error
			if ordinal, err = strconv.Atoi(m[2]); err != nil {
				return nil, fmt.Errorf("%s: invalid ordinal: %w", m[1], err)
			}
		}

		exports = append(exports, Export{Name: m[1], Ordinal: ordinal})
	}

	return exports, nil
}

// Symbols is the set of global functions some object files define.
type Symbols struct {
	sorted []string
}

// ParseSymbols returns the functions nm lists: the text and weak symbols of
// its output, one "<address> <type> <name>" per line.
func ParseSymbols(nmOutput string) Symbols {
	seen := map[string]bool{}

	var names []string

	for _, line := range strings.Split(nmOutput, "\n") {
		parts := strings.Fields(line)
		if len(parts) < 3 || len(parts[1]) != 1 || !strings.Contains("TtWw", parts[1]) || seen[parts[2]] {
			continue
		}

		seen[parts[2]] = true
		names = append(names, parts[2])
	}

	sort.Strings(names)

	return Symbols{sorted: names}
}

// DefinedSymbols runs nm on object files and returns the functions they
// define.
func DefinedSymbols(nm string, objects []string) (Symbols, error) {
	// The global symbols the objects define themselves.
	defined := "--defined-only"
	if runtime.GOOS == "darwin" {
		defined = "-U"
	}

	//nolint:gosec // the build's own nm and object files
	out, err := exec.Command(nm, append([]string{"-g", defined}, objects...)...).Output()
	if err != nil {
		var exit *exec.ExitError
		if errors.As(err, &exit) && len(exit.Stderr) > 0 {
			return Symbols{}, fmt.Errorf("%s: %w: %s", nm, err, strings.TrimSpace(string(exit.Stderr)))
		}

		return Symbols{}, fmt.Errorf("%s: %w", nm, err)
	}

	return ParseSymbols(string(out)), nil
}

func (s Symbols) has(name string) bool {
	i := sort.SearchStrings(s.sorted, name)

	return i < len(s.sorted) && s.sorted[i] == name
}

// Find returns the symbol that defines an exported name: the name itself, or
// the first C++ function of that name in the global namespace, with or
// without the underscore Mach-O puts before every C symbol.
func (s Symbols) Find(name string) (string, bool) {
	for _, prefix := range []string{"", "_"} {
		if s.has(prefix + name) {
			return prefix + name, true
		}

		mangled := fmt.Sprintf("%s_Z%d%s", prefix, len(name), name)
		for _, symbol := range s.sorted {
			if rest, ok := strings.CutPrefix(symbol, mangled); ok && endsName(rest) {
				return symbol, true
			}
		}
	}

	return "", false
}

// endsName reports whether what follows a mangled name's characters is the
// function's parameter types, not more of a longer name.
func endsName(rest string) bool {
	if rest == "" {
		return true
	}

	next, _ := utf8.DecodeRuneInString(rest)
	alphanumeric := unicode.IsLetter(next) || unicode.IsNumber(next)

	return !alphanumeric || unicode.IsUpper(next) || strings.ContainsRune("vPRKicslfdbjtmyhaxeEz", next)
}

// Table returns the C source of a module's export table.  defFile is the
// .def file's path, for the source's header and for errors.
func Table(defFile string, exports []Export, symbols Symbols) (string, error) {
	// The loader's entry point too; ordinal 0, not exported by name.
	if _, ok := symbols.Find(entryPoint); ok && !exported(exports, entryPoint) {
		exports = append(exports[:len(exports):len(exports)], Export{Name: entryPoint})
	}

	lines := []string{"/* Generated by tools/cmd/defexports from " + strings.ReplaceAll(defFile, `\`, "/") + ". */", ""}

	var entries []string

	for i, e := range exports {
		symbol, ok := symbols.Find(e.Name)
		if !ok {
			return "", fmt.Errorf("%s: %s is exported but not defined", defFile, e.Name)
		}

		lines = append(lines, fmt.Sprintf(`extern char m59_export_%d __asm__("%s");`, i, symbol))
		entries = append(entries, fmt.Sprintf(`   {%d, "%s", &m59_export_%d},`, e.Ordinal, e.Name, i))
	}

	lines = append(lines, "",
		"struct m59_ordinal_export { unsigned short ordinal; const char *name; const void *address; };",
		`__attribute__((visibility("default"))) const struct m59_ordinal_export m59_ordinal_exports[] = {`)
	lines = append(lines, entries...)
	lines = append(lines, "   {0, 0, 0},", "};", "")

	return strings.Join(lines, "\n"), nil
}

func exported(exports []Export, name string) bool {
	for _, e := range exports {
		if e.Name == name {
			return true
		}
	}

	return false
}

// Generate writes the export table of the module defined by defFile and
// object files to out.  It leaves an up-to-date file alone, so what depends
// on it isn't rebuilt.
func Generate(defFile, nm, out string, objects []string) error {
	text, err := os.ReadFile(defFile) //nolint:gosec // the module's .def file, which the build names
	if err != nil {
		return err
	}

	exports, err := Parse(string(text))
	if err != nil {
		return fmt.Errorf("%s: %w", defFile, err)
	}

	symbols, err := DefinedSymbols(nm, objects)
	if err != nil {
		return err
	}

	table, err := Table(defFile, exports, symbols)
	if err != nil {
		return err
	}

	//nolint:gosec // the table's file, which the build names
	if current, err := os.ReadFile(out); err == nil && string(current) == table {
		return nil
	}

	return artifact.WriteFile(out, []byte(table))
}
