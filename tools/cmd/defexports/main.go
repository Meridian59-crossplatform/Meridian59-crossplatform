// Command defexports writes a client module's exports by ordinal, from its
// .def file and the symbols its object files define, as the C table
// GetProcAddress reads.
//
//	defexports <file.def> <nm> <out.c> <object>...
package main

import (
	"fmt"
	"os"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/def"
)

// fixedArgs is how many arguments come before the object files.
const fixedArgs = 3

// usageError is the command line this command takes, as the error for
// another.
type usageError string

func (u usageError) Error() string { return "usage: " + string(u) }

func main() {
	if err := run(os.Args[1:]); err != nil {
		fmt.Fprintln(os.Stderr, "defexports:", err)
		os.Exit(1)
	}
}

func run(args []string) error {
	if len(args) < fixedArgs {
		return usageError("defexports <file.def> <nm> <out.c> <object>...")
	}

	return def.Generate(args[0], args[1], args[2], args[fixedArgs:])
}
