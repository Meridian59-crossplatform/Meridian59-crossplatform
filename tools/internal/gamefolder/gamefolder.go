// Package gamefolder makes a game folder for playing on the local server,
// apart from the player's own.
package gamefolder

import (
	"context"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strings"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/artifact"
)

// The extensions of the server's own files: its strings and its rooms.
const (
	stringsExt = ".rsc"
	roomsExt   = ".roo"
)

// notLinked are the files of the game's resources the folder doesn't link
// to: the strings and rooms, which are the server's here, and Windows
// programs.
var notLinked = []string{stringsExt, ".rsb", roomsExt, ".dll", ".exe"}

// runner runs docker.
type runner interface {
	Run(ctx context.Context, name string, args ...string) error
}

// Folder is a game folder to make.
type Folder struct {
	// Path is the folder.
	Path string
	// Image is the server's image, which the strings and rooms come from.
	Image string
	// Resources is the folder with the game's resources.
	Resources string
	// Port is the local server's game port.
	Port string
	// User is the user:group the image writes the strings and rooms as.
	User string
}

// Make makes the folder and returns its absolute path. Its resource/ links to
// the game's resources and takes its strings (.rsc) and rooms (.roo) from the
// image, so they match the server. Its meridian.ini, written when there is
// none, sends the client to the local server.
func (f Folder) Make(ctx context.Context, run runner) (string, error) {
	folder, err := filepath.Abs(f.Path)
	if err != nil {
		return "", fmt.Errorf("game folder: %w", err)
	}

	resource := filepath.Join(folder, "resource")
	if err = artifact.MkdirAll(resource); err != nil {
		return "", fmt.Errorf("game folder: %w", err)
	}

	if err = f.link(resource); err != nil {
		return "", fmt.Errorf("linking the game's resources: %w", err)
	}

	err = run.Run(ctx, "docker", "run", "--rm", "--user", f.User, "-v", resource+":/out", f.Image, "export-resources")
	if err != nil {
		return "", fmt.Errorf("the server's strings and rooms: %w", err)
	}

	ini := filepath.Join(folder, "meridian.ini")
	if _, statErr := os.Lstat(ini); statErr != nil {
		text := "[Comm]\nServerNumber=101\nDomain=m59-%d.localhost\nSocketPort=" + f.Port + "\n"
		if err = artifact.WriteFile(ini, []byte(text)); err != nil {
			return "", fmt.Errorf("meridian.ini: %w", err)
		}
	}

	entries, err := os.ReadDir(resource)
	if err != nil {
		return "", fmt.Errorf("game folder: %w", err)
	}

	for _, entry := range entries {
		if strings.EqualFold(filepath.Ext(entry.Name()), ".bgf") {
			return folder, nil
		}
	}

	return "", errors.New("no graphics in " + f.Resources + "; put the game's resources there, or name their folder")
}

// link replaces the links in the folder's resources with links to the game's
// own files, and removes the strings and rooms there.
func (f Folder) link(resource string) error {
	if err := unlink(resource); err != nil {
		return err
	}

	if source, ok := f.source(resource); ok {
		if err := linkFiles(source, resource); err != nil {
			return err
		}
	}

	return removeServerFiles(resource)
}

// unlink removes the links in a folder.
func unlink(dir string) error {
	entries, err := os.ReadDir(dir)
	if err != nil {
		return err
	}

	for _, entry := range entries {
		if entry.Type()&os.ModeSymlink != 0 {
			if err := os.Remove(filepath.Join(dir, entry.Name())); err != nil {
				return err
			}
		}
	}

	return nil
}

// linkFiles links the files of the game's resources in source into resource,
// over the files of their names there, but for the ones that aren't linked.
func linkFiles(source, resource string) error {
	entries, err := os.ReadDir(source)
	if err != nil {
		return err
	}

	for _, entry := range entries {
		if !entry.Type().IsRegular() && entry.Type()&os.ModeSymlink == 0 {
			continue
		}

		if contains(notLinked, strings.ToLower(filepath.Ext(entry.Name()))) {
			continue
		}

		link := filepath.Join(resource, entry.Name())
		if err := os.Remove(link); err != nil && !os.IsNotExist(err) {
			return err
		}

		if err := os.Symlink(filepath.Join(source, entry.Name()), link); err != nil {
			return err
		}
	}

	return nil
}

// removeServerFiles removes the strings and rooms in a folder.
func removeServerFiles(dir string) error {
	entries, err := os.ReadDir(dir)
	if err != nil {
		return err
	}

	for _, entry := range entries {
		ext := filepath.Ext(entry.Name())
		if entry.Type().IsRegular() && (ext == stringsExt || ext == roomsExt) {
			if err := os.Remove(filepath.Join(dir, entry.Name())); err != nil {
				return err
			}
		}
	}

	return nil
}

// source is the folder with the game's resources, when there is one and it
// isn't the folder's own.
func (f Folder) source(resource string) (string, bool) {
	source, err := filepath.Abs(f.Resources)
	if err != nil {
		return "", false
	}

	info, err := os.Stat(source)
	if err != nil || !info.IsDir() {
		return "", false
	}

	resolved, err := filepath.EvalSymlinks(source)
	if err != nil {
		return "", false
	}

	own, err := filepath.EvalSymlinks(resource)
	if err != nil || resolved == own {
		return "", false
	}

	return source, true
}

func contains(list []string, s string) bool {
	for _, item := range list {
		if item == s {
			return true
		}
	}

	return false
}
