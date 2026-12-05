# Development

## Layout

| Path                                 | What                                                                                         |
| ------------------------------------ | -------------------------------------------------------------------------------------------- |
| `clientd3d/`, `module/`, `include/`  | Meridian 59's client and its modules, as close to upstream as possible.                      |
| `external/`, `util/`, `blakston.pal` | What they build from, as upstream has it.                                                    |
| `win32/`                             | The Win32 layer and its tests. See [How It Works](how-it-works.md).                          |
| `app/`                               | The client's start on Linux and macOS, and this fork's entry in its About window.            |
| `cmake/`, `CMakeLists.txt`           | The build: it reads the client's and modules' nmake makefiles for their sources.             |
| `tools/`                             | The build's, packaging's and workflows' own tools, a Go module.                              |
| `packaging/`                         | The macOS app, the Flatpak and the Linux folder.                                             |
| `server/`                            | The server image: upstream's server at a pinned commit. See [Local Server](local-server.md). |
| `.github/upstream-paths.txt`         | The upstream paths this fork keeps.                                                          |
| `server/upstream-paths.txt`          | The upstream paths the server image builds from.                                             |

## Changing the Client

**The client's sources stay as close to upstream as possible.** They carry no `#ifdef`s for Linux or macOS: what the
client needs there goes into the layer, and what this fork adds to the client itself (its game folder, its About
entry) into `app/`. A real bug in the client is fixed upstream, in
[Meridian59/Meridian59](https://github.com/Meridian59/Meridian59), and reaches this fork with the next weekly merge.
That's also what keeps the merges free of conflicts.

## Working in the Layer

[How It Works](how-it-works.md#the-layers-structure) describes the layer's parts. When upstream starts using a part of
the Windows API the layer lacks, the build fails to link and names the function.

**Where a function goes.** In `win32/domain/`, where Windows has it: Microsoft's documentation of a function names its
DLL, and that's the folder (`user32/`, `gdi32/`, `kernel32/`), or the file for a DLL that has only one (`shell32.cpp`,
`winmm.cpp`). Wine's headers already declare the function, so it only needs its definition, with Windows' behavior.

**Where its test goes.** Next to the code, as `<name>_test.c`: a small Windows program that calls the API and checks
the results with `testing/check.h`. The build finds it by its name, so `win32/domain/user32/clipboard_test.c` is the
program `test_user32_clipboard` and ctest's `user32_clipboard`, and `win32/domain/shell32_test.c` is `shell32`.

**Which label it gets.** `headless`, which every test gets unless `win32/CMakeLists.txt` lists it:

- `native_tests` are the programs that are about GTK or AppKit itself, such as one that puts a window on screen. They
  get `native` instead.
- `both_hosts_tests` run on both, the second time as `<test>_native`.

A headless test can play what is outside the program, such as another program's copied text or the user's choice in a
menu, with `infra/headless/script.h`.

**When something belongs in the port.** When the domain needs something that GTK and AppKit each do their own way: a
window, the pointer, a system dialog, the clipboard. It becomes a method of the fitting role in `win32/domain/host/`,
and all three adapters in `win32/infra/` implement it. What both systems have in common (POSIX files, sockets and
threads, libcurl) the domain calls itself.

**Wine's code.** The downloaded sources aren't edited: what adapts them goes in `win32/wine/port/`. Code ported from
Wine goes in `win32/wine/derived/` and says which of Wine's files it follows, so everything under Wine's license stays
in `win32/wine/` ([Attribution](../ATTRIBUTION.md#wine)).

**The checks.** Every change needs to build and pass the layer's tests on Linux and macOS, and CI runs both:

```bash
task test                                 # builds, then runs the headless and the native tests
task lint                                 # the layering, then the linters
task tidy                                 # builds, then runs clang-tidy on the layer and app/
task fmt                                  # formats what the linters format
go -C tools run ./cmd/ci check-layers     # the layering alone
```

The layer's and `app/`'s C, C++ and Objective-C++ are formatted with clang-format, by `win32/.clang-format`:
`task fmt` (`trunk fmt`) applies it and `task lint` checks it. Upstream's directories keep upstream's formatting and
aren't checked.

`task tidy` (`ci tidy build/dev`) runs clang-tidy on the same code as the build compiled it, with the checks in
`win32/.clang-tidy`, which are the ones that find bugs and not the ones about style. CI runs it after the build, and a
finding fails it like a failing test.

`check-layers` names each `#include` that breaks the layering: the domain including an adapter's or a toolkit's
header, or an adapter including a domain header outside `domain/host/`. [Building](building.md#building-and-testing)
has the tests' labels, and [Debugging](debugging.md#the-layers-tests) how to run one alone.

## Changing the Tools

What the build, the packaging and the workflows run that isn't C or C++ is a Go command in `tools/cmd/`, with its code
and tests in `tools/internal/`, on the standard library only. The exceptions are three shell scripts:
`.github/scripts/install-linux-packages.sh` and `install-macos-packages.sh`, which install what the build needs, and
`packaging/linux/install.sh`, which installs a build under a prefix.

| Command                          | Does                                                                                               |
| -------------------------------- | -------------------------------------------------------------------------------------------------- |
| `rcprep`, `defexports`           | Prepare the resource scripts for `wrc`, and make the modules' export tables.                       |
| `icon`                           | Makes the app's icon and its badge for the splash screen.                                          |
| `package-linux`, `package-macos` | Make the packages ([Building](building.md#packages)).                                              |
| `game-folder`                    | Makes the game folder `task run:local` plays in ([Local Server](local-server.md#from-a-checkout)). |
| `fonttables`                     | Makes `win32/domain/gdi32/fonttables.inc` from what `win32/tools/fontprobe.c` measures on Windows. |
| `ci`                             | What the workflows and tasks run: `go -C tools run ./cmd/ci` lists its commands.                   |

CMake builds `rcprep`, `defexports` and `icon` into `<build>/tools` (`cmake/M59GoTools.cmake`). The tools' tests pin
what they make from this repository's own files:

```bash
cd tools && gofmt -l . && go vet ./... && go test ./...
```

`tools/go.mod`'s `go` line is the oldest Go the build accepts: CMake reads it, and [Building](building.md) names it.

## Changing the Server Image

**The server is upstream's, unmodified.** `server/` only builds and runs it: the Dockerfile, the compose file and the
image's entry point, `m59server`, which is a Go module of its own (`server/go.mod`, `server/cmd/m59server`) and is
checked like the tools, from `server/`. A bug in the server or the game code is fixed upstream, like one in the client.

[Building](building.md#the-server-image) has how to build the image and check it. CI builds it for x86_64 and arm64
and starts it whenever `server/` or `tools/` changes, and keeps it as the run's `server-<arch>` artifacts:
`docker load -i blakserv-<arch>.tar.gz` gives the image `blakserv:dev`.

## Commits and Changelog

Commits follow [Conventional Commits](https://www.conventionalcommits.org). A pull request adds a changelog entry with
`task changelog:new` ([Changie](https://changie.dev)), unless it's labelled `no changelog`:

- `Added`, `Changed`, `Deprecated`, `Removed`, `Fixed`, `Security` for this fork's own changes;
- `Upstream` for what comes from Meridian59/Meridian59, which the weekly merge writes itself.

## Upstream's Weekly Merge

Every Monday at 08:00 UTC, **Upstream Sync** merges upstream's `master` into a `sync/upstream` branch with
`ci upstream-sync` (`tools/cmd/ci`):

1. Nothing happens when upstream changed neither the client's paths (`.github/upstream-paths.txt`) nor the server's
   (`server/upstream-paths.txt`).
2. Of upstream's files, only the paths in `.github/upstream-paths.txt` are kept; this fork's own files win everywhere
   else.
3. The server image's pin, `UPSTREAM_COMMIT` in `server/Dockerfile`, moves to the merged commit. When only the server
   changed upstream, that's the whole change.
4. It writes an `Upstream` changelog entry with the range merged and whether it changes the client, the server or
   both, plus a `Changed` one when the version the client reports to servers changed, and batches the changelog for
   the next version.
5. It opens a pull request labelled `upstream`, and runs the build, lint, packaging and server image checks on it.

Review and merge it with a merge commit, never squashed, so git keeps knowing which upstream commits are in. A
conflict in a kept file opens an issue instead, to merge by hand: merge upstream's `master` into a branch, resolve, run
`changie batch auto` and `changie merge`, and open a pull request labelled `upstream`.

## Releasing

Versions follow [Semantic Versioning](https://semver.org). Changie picks the next one from the unreleased entries:
`Upstream` and `Fixed` make a patch release, `Added` and `Changed` a minor one.

A release happens when a pull request labelled `release` or `upstream` merges: **Release** tags the merge, builds every
package, starts each packaged client once, and publishes the release with the changelog's notes, `SHA256SUMS` and
build provenance attestations. It also builds the server image for x86_64 and arm64, starts it, and pushes it to
`ghcr.io/meridian59-crossplatform/blakserv` under the release's version and `latest`, with its own attestation.

- Each weekly merge's pull request is already a release pull request.
- For this fork's own changes, run **Prepare Release** (optionally with a version): it batches the changelog and opens
  a `chore(release): vX.Y.Z` pull request.

Both workflows open their pull requests with the workflow's own token, which needs the organization's **Allow GitHub
Actions to create and approve pull requests** setting. Without it, they push the branch and open an issue with the
link to open the pull request by hand.
