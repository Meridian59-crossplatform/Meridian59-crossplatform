// Command game-folder makes a game folder for playing on the local server,
// apart from ~/.meridian59:
//
//	game-folder <folder> <image> [resources]
//
// Its resource/ links to the game's resources in [resources]
// (~/.meridian59/resource by default) and takes its strings (.rsc) and rooms
// (.roo) from <image>, so they match the server. Its meridian.ini, written
// when there is none, sends the client to the local server, on the port
// M59_PORT names (5959). Relative paths are relative to the checkout's root.
package main

import (
	"context"
	"errors"
	"fmt"
	"os"
	"os/signal"
	"path/filepath"
	"syscall"

	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/command"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/gamefolder"
	"github.com/Meridian59-crossplatform/Meridian59-crossplatform/tools/internal/repo"
)

// The command takes minArgs arguments, or maxArgs with the resources' folder.
const (
	minArgs = 2
	maxArgs = 3
)

func main() {
	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()

	if err := run(ctx, os.Args[1:]); err != nil {
		fmt.Fprintln(os.Stderr, "game-folder:", err)
		os.Exit(1)
	}
}

func run(ctx context.Context, args []string) error {
	if len(args) < minArgs || len(args) > maxArgs {
		return errors.New("usage: game-folder <folder> <image> [resources]")
	}

	if _, err := repo.Enter(); err != nil {
		return err
	}

	folder := gamefolder.Folder{
		Path:  args[0],
		Image: args[1],
		Port:  os.Getenv("M59_PORT"),
		User:  fmt.Sprintf("%d:%d", os.Getuid(), os.Getgid()),
	}
	if folder.Port == "" {
		folder.Port = "5959"
	}

	if len(args) == maxArgs {
		folder.Resources = args[2]
	} else {
		home, err := os.UserHomeDir()
		if err != nil {
			return fmt.Errorf("the game's resources: %w", err)
		}

		folder.Resources = filepath.Join(home, ".meridian59", "resource")
	}

	path, err := folder.Make(ctx, command.Exec{})
	if err != nil {
		return err
	}

	fmt.Fprintln(os.Stdout, path)

	return nil
}
