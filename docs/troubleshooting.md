# Troubleshooting

## The client says the game's resources are missing

`~/.meridian59/resource` has none of the game's graphics. Put the resources there, not in a folder inside it, and
start the client again. See [Game Folder](game-folder.md).

## macOS says the app can't be opened

The app isn't signed by Apple. Open it once, then choose **Open Anyway** under _System Settings > Privacy & Security_.
If macOS says the app is damaged, the download kept its quarantine mark through a tool that doesn't handle it; clear it
with:

```bash
xattr -dr com.apple.quarantine "/Applications/Meridian 59.app"
```

## The folder package doesn't start on Linux

It needs GTK 4.18 or later. `meridian` saying a library is missing, or GTK refusing to start, means the distribution's
GTK is older or a package from [Getting Started](getting-started.md) is missing. The Flatpak brings its own GTK and
runs on any distribution.

## Text looks wrong or overflows

The client's fonts are Windows' Arial, Times New Roman and Courier New, which the layer maps to the Liberation fonts.
Without them, text falls back to whatever the system has and loses its metrics. Install `fonts-liberation` (Debian,
Ubuntu) or `liberation-fonts` (Fedora); the Flatpak and the macOS app don't need them.

## No sound

The client plays through OpenAL Soft, which uses PipeWire, PulseAudio or ALSA on Linux and Core Audio on macOS. Check
the client's sound and music options in its **Options** menu, then the system's output. With the Flatpak,
`flatpak info --show-permissions io.github.Meridian59_crossplatform.Meridian59_crossplatform` should list `pulseaudio`.

## The room view is black or slow

The room view uses OpenGL 3.3. On Linux, a missing or broken driver shows as a black view or a message about the
software renderer, and `d3dlog.txt` in the game folder says what the client found. `LIBGL_ALWAYS_SOFTWARE=1` tries
Mesa's software renderer, which works anywhere but slowly. `GDK_BACKEND=x11` runs the client under XWayland instead of
Wayland, which helps with some compositors.

## Black boxes instead of characters, or `<Unknown>` names

The client's strings aren't the server's. They have to match the server you play on: with this project's server image,
run its `export-resources` command again ([Local Server](local-server.md)), which you also need after moving to
another version of the image.

## It connects to the wrong server

The client picks its server from `ServerNumber`, `Domain` and `SocketPort` in `meridian.ini`, and without `Domain` that
means the official servers. [Local Server](local-server.md) has the settings for the server image.

## It can't connect to the local server

Check the server is up with `docker ps`: its status says `healthy` once it takes logins, which is a few seconds after
it starts. `docker logs blakserv` shows why it stopped if it did. The settings in [Local Server](local-server.md) send
the client to port 5959 on this machine, so the container has to publish that port.

## Settings don't stick

The client writes `meridian.ini` when it exits, over changes made while it ran. Edit the file with the client closed.
