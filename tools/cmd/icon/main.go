// Command icon makes the app icon from the client's own
// (clientd3d/bitmap/icon1.ico), marked as this fork's with an "XPLAT" badge.
//
//	icon <icon.ico> <directory> <size>...
//
// writes <directory>/<size>.png for each size,
//
//	icon --ico <icon.ico> <out.ico>
//
// writes them as an icon of its own, 16 to 256 pixels, for the program's
// windows.
//
//	icon --badge <out.h>
//
// writes the badge alone as a C header, for the client to draw over its splash
// screen.
package main

import (
	"errors"
	"fmt"
	"os"
	"strconv"
	"strings"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/appicon"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/artifact"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/badge"
)

const (
	// icoFlag asks for an icon file in place of PNGs.
	icoFlag = "--ico"
	// badgeFlag asks for the badge as a C header.
	badgeFlag = "--badge"
	// badgeSize is the icon size whose badge the splash screen carries.
	badgeSize = 48
	// fixedArgs is how many arguments come before the sizes.
	fixedArgs = 2
)

// icoArgs and badgeArgs are the command lines for an icon file and for the
// badge's header.
var (
	icoArgs   = []string{icoFlag, "<icon.ico>", "<out.ico>"}
	badgeArgs = []string{badgeFlag, "<out.h>"}
)

func main() {
	if err := run(os.Args[1:]); err != nil {
		fmt.Fprintln(os.Stderr, "icon:", err)
		os.Exit(1)
	}
}

func run(args []string) error {
	if len(args) == len(icoArgs) && args[0] == icoFlag {
		return writeICO(args[1], args[2])
	}

	if len(args) == len(badgeArgs) && args[0] == badgeFlag {
		return writeBadge(args[1])
	}

	if len(args) < fixedArgs || args[0] == icoFlag || args[0] == badgeFlag {
		return errors.New("usage: icon <icon.ico> <directory> <size>... | icon " + strings.Join(icoArgs, " ") +
			" | icon " + strings.Join(badgeArgs, " "))
	}

	sizes := make([]int, 0, len(args)-fixedArgs)
	for _, arg := range args[fixedArgs:] {
		size, err := strconv.Atoi(arg)
		if err != nil {
			return fmt.Errorf("invalid size %q", arg)
		}

		sizes = append(sizes, size)
	}

	icon, err := appicon.Load(args[0])
	if err != nil {
		return err
	}

	return icon.WritePNGs(args[1], sizes)
}

func writeICO(source, target string) error {
	icon, err := appicon.Load(source)
	if err != nil {
		return err
	}

	data, err := icon.ICO()
	if err != nil {
		return err
	}

	return artifact.WriteFile(target, data)
}

func writeBadge(target string) error {
	data, err := badge.Header(badgeSize)
	if err != nil {
		return err
	}

	return artifact.WriteFile(target, data)
}
