// Package config adapts blakserv's configuration file, blakserv.cfg, to the
// image.
package config

import (
	"fmt"
	"os"
	"strings"
)

// MaintenancePort is the port the server takes maintenance commands on.
const MaintenancePort = "9998"

const (
	// pathColumn is the column the values of the keys naming folders start
	// in, and includeColumn that of the constants' file.
	pathColumn    = 21
	includeColumn = 10
	// fileMode lets blakserv, which runs as a user of its own, read the file.
	fileMode = 0o644
)

// paths are the keys that name folders and files, and their values under the
// image's root. Upstream's point into the source tree.
var paths = []struct {
	key string
	// column is where the value starts on the key's line.
	column int
	value  string
}{
	{"Bof", pathColumn, "/loadkod/"},
	{"Memmap", pathColumn, "/memmap/"},
	{"Rsc", pathColumn, "/rsc/"},
	{"Rooms", pathColumn, "/rooms/"},
	{"Motd", pathColumn, "/"},
	{"Channel", pathColumn, "/channel/"},
	{"LoadSave", pathColumn, "/savegame/"},
	{"Forms", pathColumn, "/"},
	{"Kodbase", pathColumn, "/kod"},
	{"PackageFile", pathColumn, "/"},
	{"Filename", includeColumn, "/kod/include/blakston.khd"},
}

// Edit rewrites the file at path with what change makes of its text.
func Edit(path string, change func(string) string) error {
	text, err := os.ReadFile(path) //nolint:gosec // path is the image's own blakserv.cfg
	if err != nil {
		return fmt.Errorf("configuration: %w", err)
	}

	//nolint:gosec // not a secret, and blakserv's user has to read it
	if err := os.WriteFile(path, []byte(change(string(text))), fileMode); err != nil {
		return fmt.Errorf("configuration: %w", err)
	}

	return nil
}

// ForImage turns upstream's file, which is for Windows, into the image's:
// without the carriage returns blakserv on Linux doesn't strip, with its
// paths under root, and with the maintenance port open to the container.
func ForImage(text, root string) string {
	lines := split(text)
	for i, line := range lines {
		line = strings.TrimSuffix(line, "\r")
		for _, path := range paths {
			if strings.HasPrefix(line, path.key+" ") {
				line = fmt.Sprintf("%-*s", path.column, path.key) + root + path.value

				break
			}
		}

		lines[i] = line
	}

	text = join(lines)
	text = Set(text, "Socket", "MaintenancePort", MaintenancePort)
	// Who may connect to it: each non-zero byte must match. The local machine
	// and Docker's private networks, which a published port arrives from.
	text = Set(text, "Socket", "MaintenanceMask", "127.0.0.1;172.0.0.0;192.168.0.0;10.0.0.0")
	// The server's logs go to files in channel/, which the entry point
	// follows; unflushed, they'd stay in memory.
	return Set(text, "Channel", "Flush", "Yes")
}

// Set gives a key a value inside its section, which is added when the file
// has none; a key appended at the end of the file would land in the last
// section and never be read.
func Set(text, section, key, value string) string {
	header := "[" + section + "]"
	lines := split(text)
	found := false

	for _, line := range lines {
		if strings.HasPrefix(line, header) {
			found = true

			break
		}
	}

	if !found {
		lines = append(lines, "", header)
	}

	out := make([]string, 0, len(lines)+1)

	inside := false
	for _, line := range lines {
		starts := !inside && strings.HasPrefix(line, header)
		switch {
		case starts:
			inside = true
		case inside && strings.HasPrefix(line, "["):
			inside = false
		case inside && strings.HasPrefix(line, key+" "):
			continue
		}

		out = append(out, line)
		if strings.HasPrefix(line, header) {
			out = append(out, key+"                "+value)
		}
	}

	return join(out)
}

// split is the text's lines; join puts them back, each ended by a newline.
func split(text string) []string {
	if text == "" {
		return nil
	}

	return strings.Split(strings.TrimSuffix(text, "\n"), "\n")
}

func join(lines []string) string {
	if len(lines) == 0 {
		return ""
	}

	return strings.Join(lines, "\n") + "\n"
}
