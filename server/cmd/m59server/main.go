// Command m59server is the image's entry point.
//
//	m59server run
//	    Start the server. A new game (an empty savegame/) gets the account
//	    M59_ACCOUNT with the password M59_PASSWORD and one character slot.
//	    Stopping the container saves the game.
//	m59server export-resources [dir]
//	    Copy what a client needs to match this server, its strings (.rsc) and
//	    rooms (.roo), into dir (/out).
//	m59server admin <command>...
//	    Send commands to the running server's maintenance port and print the
//	    replies (docker exec).
//	m59server configure
//	    Image build only: blakserv.cfg for the image's paths.
//
// Environment for run:
//
//	M59_ACCOUNT, M59_PASSWORD
//	    The first account (meridian, meridian); an empty M59_ACCOUNT makes
//	    none.
//	M59_LOGINS_PER_ADDRESS
//	    Logins the server takes from one address, when upstream's default is
//	    too few; every client behind Docker's port mapping shares one.
package main

import (
	"context"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"time"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/server/internal/config"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/server/internal/maintenance"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/server/internal/resources"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/server/internal/supervisor"
)

const (
	name = "m59server"
	// root is where the image keeps the server and its game.
	root  = "/m59"
	usage = "usage: m59server run | export-resources [dir] | admin <command>... | configure"
	// runCommand is the command when none is named.
	runCommand = "run"
	// statusUsage is the exit status for a command line this program doesn't
	// understand.
	statusUsage = 2
	// startAttempts is how many times, a second apart, a starting server's
	// maintenance port is tried.
	startAttempts = 120
)

// errUsage is a command line this program doesn't understand.
var errUsage = errors.New(usage)

func main() {
	status, err := run(os.Args[1:])
	if errors.Is(err, errUsage) {
		fmt.Fprintln(os.Stderr, usage)
		os.Exit(statusUsage)
	}

	if err != nil {
		fmt.Fprintf(os.Stderr, "%s: %v\n", name, err)
		os.Exit(1)
	}

	os.Exit(status)
}

// run returns the status to exit with when nothing failed: the server's own
// for run.
func run(args []string) (int, error) {
	command := runCommand
	if len(args) > 0 {
		command, args = args[0], args[1:]
	}

	port := maintenance.Local(config.MaintenancePort)

	switch command {
	case "configure":
		return 0, config.Edit(filepath.Join(root, "blakserv.cfg"), func(text string) string {
			return config.ForImage(text, root)
		})
	case runCommand:
		server := supervisor.Server{
			Name:             name,
			Root:             root,
			Port:             port,
			Account:          env("M59_ACCOUNT", "meridian"),
			Password:         env("M59_PASSWORD", "meridian"),
			LoginsPerAddress: os.Getenv("M59_LOGINS_PER_ADDRESS"),
			Attempts:         startAttempts,
			Pause:            time.Second,
			Stdout:           os.Stdout,
			Stderr:           os.Stderr,
		}

		return server.Run()
	case "export-resources":
		out := "/out"
		if len(args) > 0 && args[0] != "" {
			out = args[0]
		}

		return 0, resources.Export(root, out, os.Stdout)
	case "admin":
		conn, err := port.Dial(context.Background(), 1, 0)
		if err != nil {
			return 0, errors.New("the server isn't running")
		}

		defer func() { _ = conn.Close() }()

		for _, command := range args {
			reply, err := conn.Send(command)
			fmt.Fprint(os.Stdout, reply)

			if err != nil {
				return 0, err
			}
		}

		return 0, nil
	}

	return 0, errUsage
}

// env is a variable's value, or what it is when the variable isn't set; a
// variable set to nothing is nothing.
func env(name, unset string) string {
	if value, ok := os.LookupEnv(name); ok {
		return value
	}

	return unset
}
