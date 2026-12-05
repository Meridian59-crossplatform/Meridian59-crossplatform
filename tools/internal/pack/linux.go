package pack

import (
	"errors"
	"os"
	"path/filepath"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/appicon"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/artifact"
)

// linuxIconSize is the size in pixels of the icon in the Linux folder.
const linuxIconSize = 256

// Linux packages a Linux build as a folder to run from anywhere:
// Meridian59-crossplatform-<version>-linux-<architecture>.tar.xz, with the
// program, its modules and fonts, the licence and the icon.  It returns the
// archive's path.
func Linux(o Options) (archive string, err error) {
	b := build{dir: o.Build}

	top, err := b.sourceDir()
	if err != nil {
		return "", err
	}

	machine, err := output("uname", "-m")
	if err != nil {
		return "", err
	}

	name := archiveName + "-" + o.Version + "-linux-" + machine

	work, err := os.MkdirTemp("", "meridian59-package-")
	if err != nil {
		return "", err
	}

	defer func() { err = errors.Join(err, os.RemoveAll(work)) }()

	dir := filepath.Join(work, name)
	if err = linuxFolder(b, top, dir); err != nil {
		return "", err
	}

	if err = artifact.MkdirAll(o.Out); err != nil {
		return "", err
	}

	archive = filepath.Join(o.Out, name+".tar.xz")
	if err = command(o.Log, "tar", "-C", work, "-cJf", archive, name); err != nil {
		return "", err
	}

	return archive, nil
}

// linuxFolder fills dir with what the archive holds.
func linuxFolder(b build, top, dir string) error {
	modules, err := glob(b.run("resource", "*.dll"))
	if err != nil {
		return err
	}

	fonts, err := glob(b.run("fonts", "*.fon"))
	if err != nil {
		return err
	}

	if err = install(dir, programMode, b.run("meridian"), b.run("libm59win32.so")); err != nil {
		return err
	}

	err = install(dir, dataMode, filepath.Join(top, "LICENSE"), filepath.Join(top, "ATTRIBUTION.md"),
		filepath.Join(top, "win32", "wine", "COPYING.LIB"))
	if err != nil {
		return err
	}

	if err = install(filepath.Join(dir, "resource"), dataMode, modules...); err != nil {
		return err
	}

	if err = install(filepath.Join(dir, "fonts"), dataMode, fonts...); err != nil {
		return err
	}

	icon, err := appicon.Load(filepath.Join(top, clientIcon))
	if err != nil {
		return err
	}

	png, err := icon.PNG(linuxIconSize)
	if err != nil {
		return err
	}

	return artifact.WriteFile(filepath.Join(dir, "meridian59.png"), png)
}
