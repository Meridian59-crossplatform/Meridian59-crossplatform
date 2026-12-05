// Command package-macos packages a macOS build as Meridian 59.app in a disk image.
//
//	package-macos <build directory> <version> <output directory>
//
// The build directory is a Release build (CMAKE_OSX_ARCHITECTURES="arm64;x86_64"
// for a universal app).
// It writes Meridian59-crossplatform-<version>-macos.dmg and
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
		fmt.Fprintln(os.Stderr, "package-macos:", err)
		os.Exit(1)
	}
}

func run(args []string) error {
	if len(args) != argCount {
		return errors.New("usage: package-macos <build directory> <version> <output directory>")
	}

	archive, err := pack.MacOS(pack.Options{Build: args[0], Version: args[1], Out: args[2], Log: os.Stderr})
	if err != nil {
		return err
	}

	fmt.Fprintln(os.Stdout, archive)

	return nil
}
