# Building

## Prerequisites

- CMake 3.24 or later, Ninja, a C and C++20 compiler, Go 1.22 or later, bison 3 and flex. Go builds the build's own
  tools (`tools/`), which use its standard library only, so that doesn't need the network.
- **Linux:** GTK 4.18 or later, libcurl, FreeType, OpenAL Soft, libarchive and the Liberation fonts. On Debian 13:

  ```bash
  sudo apt install build-essential cmake ninja-build pkgconf golang-go bison flex libgtk-4-dev libcurl4-openssl-dev \
    libfreetype-dev libopenal-dev libarchive-dev fonts-liberation
  ```

  `.github/scripts/install-linux-packages.sh` installs exactly what CI uses, Xvfb for the tests included.

- **macOS:** Xcode's command line tools, and from Homebrew:

  ```bash
  brew install cmake ninja go bison flex freetype
  ```

  macOS's own bison is 2.3; the build finds Homebrew's. OpenAL Soft and libarchive are built from source as part of
  the build, so the app doesn't depend on Homebrew to run.

[Task](https://taskfile.dev), Go and the other tools CI uses are pinned in `mise.toml`; `mise install` installs them.
`task tidy` also needs clang-tidy 23, which CI installs with `pipx install clang-tidy==23.1.6`.

## Building and Testing

```bash
task build    # cmake --preset dev && cmake --build --preset dev
task test     # builds, then runs the layer's tests
task run      # starts the client from the build
```

`task run:local` starts it on a server of its own instead, built and run with Docker ([Local Server](local-server.md)).

The layer's tests run with ctest, in two groups by label:

- `headless` tests run on the layer's own host that doesn't need a display, and are most of them.
- `native` tests run on GTK or AppKit and need a display. On Linux without one, `task test` runs them under Xvfb.

```bash
ctest --preset dev -L headless
ctest --preset dev -L native
```

[Debugging](debugging.md#the-layers-tests) shows how to run one test alone, and
[Development](development.md#working-in-the-layer) where a test goes.

The `dev` preset builds into `build/dev` with debug information and the layer's tests. `build/dev/run` is laid out as
an installed client: `meridian`, `libm59win32`, the modules in `resource/` and the raster fonts in `fonts/`. Running it
uses the game folder like a packaged client; set `MERIDIAN59_HOME` to keep a development folder apart.

The first configure downloads Wine 10.0's source release (32 MB, pinned by its hash), and on macOS OpenAL Soft's and
libarchive's. To build offline, unpack Wine's release and pass its directory:

```bash
cmake --preset dev -DFETCHCONTENT_SOURCE_DIR_WINE=/path/to/wine-10.0
```

## Packages

```bash
VERSION=0.0.0 task package:linux   # dist/Meridian59-crossplatform-0.0.0-linux-<arch>.tar.xz
VERSION=0.0.0 task package:macos   # dist/Meridian59-crossplatform-0.0.0-macos.dmg, universal
```

Both are commands in `tools/` (`tools/cmd/package-linux`, `tools/cmd/package-macos`) that package a finished Release
build.

The Flatpak builds with `flatpak-builder` from `packaging/linux/io.github.Meridian59_crossplatform.Meridian59_crossplatform.yml`,
which needs Flathub's GNOME 51 SDK and its Go extension (`org.freedesktop.Sdk.Extension.golang//26.08`);
`--install-deps-from` installs what is missing:

```bash
flatpak-builder --user --install --install-deps-from=flathub --force-clean build/flatpak packaging/linux/io.github.Meridian59_crossplatform.Meridian59_crossplatform.yml
```

`packaging/linux/install.sh` installs a build under a prefix the way the Flatpak does, with the desktop entry, icons
and metainfo, for distribution packages.

## The Server Image

The server image builds with Docker from `server/Dockerfile`, which fetches upstream's repository at the commit pinned
in it and builds the server and its game code unmodified:

```bash
docker build --tag blakserv server
go -C tools run ./cmd/ci server-test blakserv  # what CI checks: it starts, makes its account, saves and loads
```

[Local Server](local-server.md#from-a-checkout) has the tasks that build it, start it and run the client on it.
