# Debugging

## The Client's Own Output

The client writes what it's doing (connecting, loading modules, the server's messages) when its debug setting is on,
in `meridian.ini`:

```ini
[Special]
Debug=1
```

Its output then goes to the terminal the client was started from and to `debug.txt` in the game folder. Start it from
a terminal to see it as it happens:

- **Linux:** `meridian`, or `flatpak run io.github.Meridian59_crossplatform.Meridian59_crossplatform`.
- **macOS:** `"/Applications/Meridian 59.app/Contents/MacOS/meridian"`.

The renderer writes `d3dlog.txt` in the game folder on every start: the OpenGL driver it found and what it chose.

## The Layer's Output

The common controls from Wine have Wine's debug channels. `M59_WINEDEBUG` selects them, with the syntax of Wine's
`WINEDEBUG`:

```bash
M59_WINEDEBUG=+listview,+header meridian   # trace two controls
M59_WINEDEBUG=warn+all meridian            # every warning
```

The channels are the controls' names: `listview`, `listbox`, `combo`, `edit`, `tab`, `trackbar`, `tooltips`,
`propsheet` and the rest of Wine's `dlls/comctl32`.

On Linux, GTK's own tools apply: `GTK_DEBUG=interactive` opens the GTK inspector next to the client, and
`GDK_BACKEND=x11` runs it under XWayland instead of Wayland, which helps tell a GTK or compositor issue from the
layer's.

## Debuggers

A Debug build (`task build`) has full debug information for the client, its modules and the layer.

```bash
gdb --args build/dev/run/meridian      # Linux
lldb -- build/dev/run/meridian         # macOS
```

`task debug:local` does the same on the local server, logged in. `task server:logs` follows the server's side of the
session, and `task server:admin -- <command>` asks the server itself, for example `who` or `show status`
([Local Server](local-server.md#from-a-checkout)).

The modules load when the client enters the game, so breakpoints in them are pending until then. `LIBGL_ALWAYS_SOFTWARE=1`
runs the room view on Mesa's software OpenGL on Linux, which rules the graphics driver in or out.

## The Layer's Tests

Each test is a small Windows program next to the code it covers, `win32/domain/<dll>/<name>_test.c`, built as
`build/dev/run/tests/test_<dll>_<name>`. The ones for Wine's controls are in `win32/wine/tests/` and built as
`test_comctl32_<name>`. [Building](building.md#building-and-testing) runs them all. To run one alone:

```bash
ctest --preset dev -R user32_edit
M59_HOST=headless build/dev/run/tests/test_user32_edit   # directly, on the headless host as ctest runs it
build/dev/run/tests/test_user32_edit                     # on the desktop
```

A test prints the checks that fail and how many it made. The tests of controls also write what they drew as `.bmp`
files into the directory they run in, which is `build/dev/run/tests` under ctest.

The interactive ones, `user32_hello`, `user32_menu` and `d3d9_window`, stay open to be watched and close after
`M59_TEST_SECONDS` seconds (2 under ctest).

## Reporting a Bug

[Open an issue](https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/issues/new?labels=bug&template=02_bug.md)
with the release you run, the system and its version, what you did and what
happened, and `debug.txt` with `Debug=1` set if the client was connecting or playing. Leave your account's name and
password out of anything you attach.
