// Command rcprep copies a resource script so that Wine's wrc can read it on
// Linux and macOS: the file names in its resource statements are resolved to
// the files on disk, relative to the copy.
//
//	rcprep <in.rc> <out.rc> [<name> <type> <file>]...
//
// Each <name> <type> <file> adds a resource of the build's own after the
// script's.
package main

import (
	"fmt"
	"os"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/rc"
)

const (
	// fixedArgs is how many arguments come before the extras, and extraArgs
	// how many each extra takes.
	fixedArgs = 2
	extraArgs = 3
)

// usageError is the command line this command takes, as the error for
// another.
type usageError string

func (u usageError) Error() string { return "usage: " + string(u) }

func main() {
	if err := run(os.Args[1:]); err != nil {
		fmt.Fprintln(os.Stderr, "rcprep:", err)
		os.Exit(1)
	}
}

func run(args []string) error {
	if len(args) < fixedArgs || (len(args)-fixedArgs)%extraArgs != 0 {
		return usageError("rcprep <in.rc> <out.rc> [<name> <type> <file>]...")
	}

	extras := make([]rc.Extra, 0, (len(args)-fixedArgs)/extraArgs)
	for i := fixedArgs; i < len(args); i += extraArgs {
		extras = append(extras, rc.Extra{Name: args[i], Type: args[i+1], File: args[i+2]})
	}

	return rc.Prepare(args[0], args[1], extras)
}
