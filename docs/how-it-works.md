# How It Works

The client in `clientd3d/` and its modules in `module/` are Meridian 59's Windows sources, kept as close to upstream as
possible: they differ only in a few portability changes, none of them specific to Linux or macOS.
Underneath them, `win32/` provides the part of the Windows API they call, so a change upstream makes to the client
reaches Linux and macOS with nothing to port.

## The Layer

`libm59win32` is one shared library, used by the client and its modules alike, so they share one set of window
handles, one message queue and one set of loaded modules, as they would on Windows.

| Part                    | Does                                                                                                                                                                                                                                                                                                             |
| ----------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `win32/domain/`         | The Windows API itself, independent of the system, in a folder per Windows DLL: windows, messages, dialogs, menus and the clipboard in `user32/`, GDI in `gdi32/`, files, settings, threads and modules in `kernel32/`, Direct3D 9 on OpenGL 3.3 in `d3d9/`, and a file each for the small ones (`shell32.cpp`). |
| `win32/domain/host/`    | What the domain needs from the desktop it runs on, as interfaces.                                                                                                                                                                                                                                                |
| `win32/infra/gtk/`      | Linux: top-level windows, input, menus, the clipboard and system dialogs with GTK 4.                                                                                                                                                                                                                             |
| `win32/infra/appkit/`   | macOS: the same with AppKit.                                                                                                                                                                                                                                                                                     |
| `win32/infra/headless/` | The same with no display at all, for the layer's tests.                                                                                                                                                                                                                                                          |
| `win32/wine/`           | What comes from Wine. See [below](#what-comes-from-wine).                                                                                                                                                                                                                                                        |
| `win32/main.cpp`        | The program's entry, which joins the domain and the system's side of the layer.                                                                                                                                                                                                                                  |
| `win32/include/`        | The MSVC C runtime's headers that the client's sources expect, and wrappers around a few of Wine's Windows headers.                                                                                                                                                                                              |
| `win32/testing/`        | What the layer's tests share. The tests themselves are next to the code they cover.                                                                                                                                                                                                                              |

The layer draws child windows and controls itself, into one surface per top-level window, the way Windows does,
because the client draws on them with GDI and expects Windows' exact behavior. GTK and AppKit only provide the
top-level windows, input and the system's own dialogs. The room view's Direct3D frames go over that surface with
OpenGL. When the client paints its window with GDI and then presents its next frame, the frame shows, as on Windows,
where the last to draw wins; GDI's drawing shows in the room view only when no frame follows it.

## The Layer's Structure

The layer is split so that Windows' behavior doesn't know which desktop it runs on:

- **The domain,** `win32/domain/`, is Windows' behavior in portable C++. A function lives where Windows has it:
  `CreateWindowEx` in `user32/`, `TextOut` in `gdi32/`, `ShellExecute` in `shell32.cpp`.
- **The port,** `win32/domain/host/`, is what the domain needs from the desktop, with a header per role: top-level
  windows, input, screens, fonts, choosers, menus, the clipboard, the event loop, OpenGL and the desktop's own
  services. `host.h` joins the roles into one `Host`, and `events.h` is what a host reports back to the domain: input,
  focus, resizing and closing.
- **The adapters,** `win32/infra/`, each implement `Host`: `gtk/` on Linux, `appkit/` on macOS, and `headless/` without
  a display.
- **The composition root,** `win32/main.cpp`, is the one file that knows both sides. It tells the domain how to make
  its host, which is the system's adapter, or the headless one when `M59_HOST=headless` is set.

The domain doesn't include an adapter's or a toolkit's header, and an adapter includes nothing of the domain but
`domain/host/`. The build holds the first rule, since only the adapter is compiled with the toolkit's include paths,
and `check-layers` reads every `#include` for both ([Development](development.md#working-in-the-layer)).

Copying text out of the client goes through all of them:

1. The client calls `OpenClipboard`, `EmptyClipboard`, `SetClipboardData` and `CloseClipboard`, which are in
   `win32/domain/user32/clipboard.cpp`. `SetClipboardData` keeps the data in the process by format, as Windows'
   clipboard does.
2. `CloseClipboard` turns the text into UTF-8 and calls `host::Get().SetClipboardText()`, which the port declares in
   `win32/domain/host/clipboard.h`.
3. The host is the adapter `main.cpp` chose. `win32/infra/gtk/clipboard.cpp` gives the text to GDK's clipboard,
   `win32/infra/appkit/clipboard.mm` to the general pasteboard, and `win32/infra/headless/clipboard.cpp` keeps it in a
   string that a test can read.

Pasting uses the same port the other way: `OpenClipboard` asks the host with `GetClipboardText()` for text another
program copied, and that text replaces what the client's clipboard held.

## The Client's Start

`app/` is the part of the program that is this fork's own and isn't the layer. `app/start.cpp` runs before the client's
`WinMain`: it makes the [game folder](game-folder.md) and moves into it, and offers to open the folder when the game's resources
are missing.

`app/about.cpp` adds this fork's entry to the client's About window: its icon, name and version, the upstream commit
it's built on and a link to the repository. A `WH_CALLWNDPROCRET` hook adds it when the dialog has handled
`WM_INITDIALOG`, the way a Windows program adds to a dialog that isn't its own, so `clientd3d/about.c` stays as upstream
has it.

`app/splash.cpp` draws this fork's badge over the splash screen the game folder has. The same kind of hook sees the
splash screen's button made and subclasses the main window, which draws the badge after the client painted, so
the badge doesn't need a change in `clientd3d/statoffl.c` either.

## What Comes from Wine

The build downloads [Wine](https://www.winehq.org) 10.0's source release, pinned by its hash, and uses parts of it
unchanged:

- the Windows headers, and the ones Wine generates from its interface definitions with its own `widl`;
- `wrc`, Wine's resource compiler, for the client's and the modules' `.rc` files, which the layer embeds and loads as
  Windows loads a program's resources;
- the controls (`comctl32`): buttons, edit fields, list and combo boxes, list views, tabs, trackbars, property sheets
  and the rest;
- the raster fonts (MS Sans Serif, System, Small Fonts and others), built with `sfnt2fon`, so dialogs measure as on
  Windows;
- the system icons that message boxes show.

`win32/wine/` holds what this repository itself has of Wine:

| Part       | Does                                                                                                                                                                                                                                  |
| ---------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `port/`    | The little that adapts the downloaded sources: a header included first in them (`wine_prelude.h`), what `comctl32` gets from elsewhere in Wine (`m59_guids.c`, `m59_stubs.c`), and Wine's structured exception macros as plain C.     |
| `runtime/` | What those sources need when they run: Wine's debug channels, its 16-bit wide-string functions, the thread block they read the last error from, and `comctl32`'s start before `WinMain`.                                              |
| `derived/` | Files ported from Wine's `user32` and `win32u`: scroll bars, the classic look's drawing (`DrawEdge`, `DrawFrameControl`), text with tab stops, messages between ANSI and Unicode window procedures, and a system font's text metrics. |
| `tests/`   | The tests of Wine's controls on the layer.                                                                                                                                                                                            |

[Attribution](../ATTRIBUTION.md#wine) has the license of Wine's parts.

## Modules and Files

The client loads its modules (`admin`, `char`, `chess`, `dm`, `mailnews`, `merintr`) by name, as `.dll` files in
`resource/`. They're shared libraries built from the same sources, named as the client expects, with the functions
their `.def` files export. The layer finds them next to the program, so the game folder doesn't hold them.

File names are Windows': backslashes become slashes, a drive letter means the game folder, and a name is matched to an
existing file ignoring case, since the game's resources come with mixed-case names.

## The Server

The server image is separate from all of this: `server/Dockerfile` fetches upstream's repository at a pinned commit and
builds the server, the compiler for its game code and the game code with upstream's own makefiles, with no changes to
the source. The image's entry point, `m59server` (`server/cmd/m59server`), adapts upstream's configuration file to the
image, makes a new game's first account and saves the game when the container stops. The weekly merge moves the pin to
the commit it merges, so the client and the server image of one release come from the same upstream commit.

The client reaches a local server by a name under `.localhost`, which the layer always resolves to the local machine,
as Windows does.

## What Isn't There

The layer covers what the client and its modules use, not Windows in general. A change upstream that calls a function
the layer doesn't have fails to link on Linux and macOS, naming the function, and that's where the layer grows.

Windows programs (`.exe`, Windows `.dll`) don't run, so a server's update packages that need Windows' updater
(`club.exe`) can't be applied.
