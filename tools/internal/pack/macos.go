package pack

import (
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strings"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/appicon"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/artifact"
)

const (
	appName    = "Meridian 59"
	infoPlist  = "packaging/macos/Info.plist.in"
	volumeName = appName
	// retina is how many pixels a point is on a high-density display.
	retina = 2
)

// MacOS packages a macOS build as Meridian 59.app in a disk image,
// Meridian59-crossplatform-<version>-macos.dmg, next to the licence and a
// link to /Applications.  The build is a Release build, universal if it was
// configured for both architectures.  It returns the disk image's path.
func MacOS(o Options) (image string, err error) {
	b := build{dir: o.Build}

	top, err := b.sourceDir()
	if err != nil {
		return "", err
	}

	work, err := os.MkdirTemp("", "meridian59-package-")
	if err != nil {
		return "", err
	}

	defer func() { err = errors.Join(err, os.RemoveAll(work)) }()

	app := filepath.Join(work, appName+".app")
	if err = appBundle(o, b, top, work, app); err != nil {
		return "", err
	}

	contents, err := imageFolder(top, work)
	if err != nil {
		return "", err
	}

	if err = sign(o, app); err != nil {
		return "", err
	}

	if err = os.Rename(app, filepath.Join(contents, filepath.Base(app))); err != nil {
		return "", err
	}

	if err = os.Symlink("/Applications", filepath.Join(contents, "Applications")); err != nil {
		return "", err
	}

	if err = artifact.MkdirAll(o.Out); err != nil {
		return "", err
	}

	image = filepath.Join(o.Out, archiveName+"-"+o.Version+"-macos.dmg")
	if err = os.Remove(image); err != nil && !errors.Is(err, os.ErrNotExist) {
		return "", err
	}

	err = command(o.Log, "hdiutil", "create", "-quiet", "-volname", volumeName, "-srcfolder", contents,
		"-format", "UDZO", "-fs", "HFS+", image)
	if err != nil {
		return "", err
	}

	return image, nil
}

// imageFolder makes the folder the disk image is made of, with the licences
// that go next to the app: the game's, and Wine's for the parts of it the
// layer is built with (ATTRIBUTION.md says which).
func imageFolder(top, work string) (string, error) {
	contents := filepath.Join(work, "dmg")
	if err := artifact.MkdirAll(contents); err != nil {
		return "", err
	}

	for name, source := range map[string]string{
		"LICENSE.txt":    filepath.Join(top, "LICENSE"),
		"ATTRIBUTION.md": filepath.Join(top, "ATTRIBUTION.md"),
		"COPYING.LIB":    filepath.Join(top, "win32", "wine", "COPYING.LIB"),
	} {
		if err := copyFile(source, filepath.Join(contents, name), dataMode); err != nil {
			return "", err
		}
	}

	return contents, nil
}

// appBundle makes the app: the program, the layer and the modules in
// Contents/MacOS, the fonts and the icon in Contents/Resources.
func appBundle(o Options, b build, top, work, app string) error {
	macOS := filepath.Join(app, "Contents", "MacOS")
	resources := filepath.Join(app, "Contents", "Resources")

	for _, dir := range []string{filepath.Join(macOS, "resource"), filepath.Join(resources, "fonts")} {
		if err := artifact.MkdirAll(dir); err != nil {
			return err
		}
	}

	modules, err := glob(b.run("resource", "*.dll"))
	if err != nil {
		return err
	}

	fonts, err := glob(b.run("fonts", "*.fon"))
	if err != nil {
		return err
	}

	if err = copyFiles(macOS, b.run("meridian"), b.run("libm59win32.dylib")); err != nil {
		return err
	}

	if err = copyFiles(filepath.Join(macOS, "resource"), modules...); err != nil {
		return err
	}

	if err = copyFiles(filepath.Join(resources, "fonts"), fonts...); err != nil {
		return err
	}

	minimum, err := b.cacheValue("CMAKE_OSX_DEPLOYMENT_TARGET")
	if err != nil {
		return err
	}

	template, err := os.ReadFile(filepath.Join(top, infoPlist)) //nolint:gosec // the source tree's own template
	if err != nil {
		return err
	}

	plist := fillTemplate(string(template), map[string]string{
		"@APP_ID@":         AppID,
		"@VERSION@":        strings.TrimPrefix(o.Version, "v"),
		"@MINIMUM_SYSTEM@": minimum,
	})
	if err = artifact.WriteFile(filepath.Join(app, "Contents", "Info.plist"), []byte(plist)); err != nil {
		return err
	}

	return appIcon(o, top, work, filepath.Join(resources, "AppIcon.icns"))
}

// fillTemplate replaces each placeholder's first occurrence in every line.
func fillTemplate(template string, values map[string]string) string {
	lines := strings.SplitAfter(template, "\n")
	for i, line := range lines {
		for placeholder, value := range values {
			line = strings.Replace(line, placeholder, value, 1)
		}

		lines[i] = line
	}

	return strings.Join(lines, "")
}

// appIcon writes the app's .icns: every size one holds, at both pixel
// densities, from the client's own icon.
func appIcon(o Options, top, work, icns string) error {
	icon, err := appicon.Load(filepath.Join(top, clientIcon))
	if err != nil {
		return err
	}

	iconset := filepath.Join(work, "AppIcon.iconset")
	if err = artifact.MkdirAll(iconset); err != nil {
		return err
	}

	for _, size := range []int{16, 32, 128, 256, 512} {
		for density, pixels := range map[string]int{"": size, "@2x": size * retina} {
			png, err := icon.PNG(pixels)
			if err != nil {
				return err
			}

			name := fmt.Sprintf("icon_%dx%d%s.png", size, size, density)
			if err := artifact.WriteFile(filepath.Join(iconset, name), png); err != nil {
				return err
			}
		}
	}

	return command(o.Log, "iconutil", "-c", "icns", "-o", icns, iconset)
}

// sign signs the app ad hoc: Apple Silicon runs only signed code, and a
// signature with the bundle's identifier keeps what macOS remembers about the
// app across updates.
func sign(o Options, app string) error {
	macOS := filepath.Join(app, "Contents", "MacOS")

	modules, err := glob(filepath.Join(macOS, "resource", "*.dll"))
	if err != nil {
		return err
	}

	args := append([]string{"--force", "--sign", "-"}, modules...)
	if err := command(o.Log, "codesign", append(args, filepath.Join(macOS, "libm59win32.dylib"))...); err != nil {
		return err
	}

	return command(o.Log, "codesign", "--force", "--sign", "-", "--identifier", AppID, app)
}
