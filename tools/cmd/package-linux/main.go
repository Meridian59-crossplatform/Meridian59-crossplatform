// Command package-linux packages a Linux build as a folder to run from anywhere, in a .tar.xz.
//
//	package-linux <build directory> <version> <output directory>
//
// It writes Meridian59-crossplatform-<version>-linux-<architecture>.tar.xz and
// prints its path.
package main

import (
	"errors"
	"fmt"
	"os"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/pack"
)

// argCount is how many arguments the command takes.
const argCount = 3

func main() {
	if err := run(os.Args[1:]); err != nil {
		fmt.Fprintln(os.Stderr, "package-linux:", err)
		os.Exit(1)
	}
}

func run(args []string) error {
	if len(args) != argCount {
		return errors.New("usage: package-linux <build directory> <version> <output directory>")
	}

	archive, err := pack.Linux(pack.Options{Build: args[0], Version: args[1], Out: args[2], Log: os.Stderr})
	if err != nil {
		return err
	}

	fmt.Fprintln(os.Stdout, archive)

	return nil
}
