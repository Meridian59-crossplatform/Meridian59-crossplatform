// Command fonttables writes Windows' font tables for the Win32 layer
// (win32/domain/gdi32/fonttables.inc) from what win32/tools/fontprobe.c
// prints on Windows.  It is run by hand when the fonts are measured again.
//
//	fonttables <fontprobe output> <out.inc>
package main

import (
	"errors"
	"fmt"
	"os"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/artifact"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/fonttables"
)

// argCount is how many arguments the command takes.
const argCount = 2

func main() {
	if err := run(os.Args[1:]); err != nil {
		fmt.Fprintln(os.Stderr, "fonttables:", err)
		os.Exit(1)
	}
}

func run(args []string) error {
	if len(args) != argCount {
		return errors.New("usage: fonttables <fontprobe output> <out.inc>")
	}

	source, err := os.Open(args[0]) //nolint:gosec // the file the command line names
	if err != nil {
		return err
	}

	defer func() { _ = source.Close() }()

	tables, err := fonttables.Generate(source)
	if err != nil {
		return fmt.Errorf("%s: %w", args[0], err)
	}

	return artifact.WriteFile(args[1], []byte(tables))
}
