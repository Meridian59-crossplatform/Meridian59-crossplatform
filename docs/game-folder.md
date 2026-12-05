# Game Folder

The client runs in its game folder, `~/.meridian59`, on Linux and macOS alike and whichever package it came from. The
Windows client runs in its install folder and keeps everything there; this client keeps the same things here, and the
program and its modules stay where they were installed.

## What's in It

| Path            | What                                                                        |
| --------------- | --------------------------------------------------------------------------- |
| `resource/`     | The game's resources: artwork, music, sounds, strings and rooms. See below. |
| `meridian.ini`  | The client's settings, written when it exits. The same file as on Windows.  |
| `mail/`         | Mail, the map the client remembers, and the profanity filter's list.        |
| `download/`     | Update packages from the server, while the client unpacks them.             |
| `help/`, `ads/` | Made by the client, as on Windows.                                          |

The client makes the folder and its subfolders the first time it starts.

## Resources

The game's artwork, music and sounds aren't part of this project and have to come from elsewhere. Put them in
`resource/` as they are, and leave out any `.dll` or `.exe` files: those are Windows programs. The strings (`.rsc`)
and rooms (`.roo`) have to be the ones of the server you play on, and this project's server image hands its own out
([Local Server](local-server.md)). The client loads its own modules from where
it was installed, even when a file of the same name is in `resource/`, so a stray Windows `.dll` there does no harm.
The splash screen is the one in `resource/splash.bgf`, with this fork's badge drawn over its bottom right corner.

When `resource/` has none of the game's graphics, the client says so at startup and offers to open the folder, then
exits.

## Getting to It

A folder whose name starts with a dot is hidden on both systems. In Finder, **Go > Go to Folder** with `~/.meridian59`
opens it; most Linux file managers show hidden folders with Ctrl+H.

`meridian.ini` is a plain text file. The client writes its settings when it exits, so edit the file while the client
isn't running, or your changes are overwritten.

## Another Folder

`MERIDIAN59_HOME` names another folder to use instead, for a second set of settings or a second server with its own
strings and rooms:

```bash
MERIDIAN59_HOME=~/m59-test meridian
```

The Flatpak can only reach `~/.meridian59`, so another folder has to be granted first, and the variable passed with
`--env`:

```bash
flatpak override --user --filesystem=~/m59-test io.github.Meridian59_crossplatform.Meridian59_crossplatform
flatpak run --env=MERIDIAN59_HOME=$HOME/m59-test io.github.Meridian59_crossplatform.Meridian59_crossplatform
```

## Starting Over

Quit the client and delete `meridian.ini` to get the default settings back, or the whole folder to start from nothing.
Keep `resource/` if you don't want to put the resources back.
