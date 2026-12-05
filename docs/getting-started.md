# Getting Started

> [!WARNING]
> This client is unofficial and experimental, and third-party clients are strictly forbidden on the official
> [Meridian59.com](https://meridian59.com) servers (101 and 102). If you use it there, you do so at your sole
> responsibility. See the [README](../README.md) for the full disclaimer.

## Installation

Every [release](https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/releases) has a package of the
client for each system, and the server as a container image to play on ([Local Server](local-server.md)).

| System                                                                      | Package                                                   |
| --------------------------------------------------------------------------- | --------------------------------------------------------- |
| macOS 12 or later, Apple Silicon or Intel                                   | `Meridian59-crossplatform-<version>-macos.dmg`            |
| Linux, any distribution with Flatpak, x86_64 or arm64                       | `Meridian59-crossplatform-<version>-linux-<arch>.flatpak` |
| Linux with GTK 4.18 or later (Debian 13, Fedora 42, Ubuntu 25.04 and newer) | `Meridian59-crossplatform-<version>-linux-<arch>.tar.xz`  |

### macOS

1. Open the disk image and drag **Meridian 59** to Applications.
2. Open the app. The app isn't signed by Apple, so macOS refuses it the first time: open _System Settings > Privacy &
   Security_, find the message about Meridian 59 near the bottom, and choose **Open Anyway**. macOS remembers the
   answer.

### Linux, Flatpak

```bash
flatpak install --user Meridian59-crossplatform-*.flatpak
flatpak run io.github.Meridian59_crossplatform.Meridian59_crossplatform
```

The Flatpak needs Flathub's GNOME runtime, which `flatpak install` offers to fetch. Meridian 59 then shows up among
your applications.

### Linux, folder

Unpack the `.tar.xz` anywhere and run `meridian` in it. The client needs GTK 4.18 or later, OpenAL, libarchive, libcurl
and the Liberation fonts, which on Debian and Ubuntu are:

```bash
sudo apt install libgtk-4-1 libopenal1 libarchive13t64 libcurl4t64 fonts-liberation
```

## The Game's Resources

The game's resources (artwork, music and sounds) aren't part of this project and have to come from elsewhere. The
strings and rooms come from the server you play on; [Local Server](local-server.md) shows how to get them from this
project's server image.

1. Start the client once. It makes its game folder, `~/.meridian59`, and says the resources are missing; choose **Yes**
   to open the folder.
2. Put the resources in `~/.meridian59/resource`, as they are. Leave out any `.dll` or `.exe` files: those are Windows
   programs, and the client brings its own modules.
3. Start the client again.

[Game Folder](game-folder.md) has more on the folder and what else lives there.

## Connecting

The client connects the way Meridian 59's Windows client does, with the same settings in `meridian.ini` in the game
folder.

The `[Comm]` section says where to connect: `ServerNumber` picks the server, `Domain` is its host name with `%d`
standing for the number, and `SocketPort` its port. Without `Domain`, the client connects to the official servers.

To play, run this project's server image on your own machine: [Local Server](local-server.md) has the three commands
and the settings that point the client at it.
