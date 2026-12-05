<!-- markdownlint-disable -->
<div id="top"></div>
<!-- markdownlint-restore -->

# Attribution

This fork stands on Meridian 59 and on the open-source projects the client and the server image are built from.

<!-- markdownlint-disable -->
<details>
  <summary>Table of Contents</summary>
  <ul>
    <li>
      <a href="#meridian-59">1. Meridian 59</a>
    </li>
    <li>
      <a href="#built-from">2. Built From</a>
    </li>
    <li>
      <a href="#wine">3. Wine</a>
    </li>
    <li>
      <a href="#people">4. People</a>
    </li>
  </ul>
</details>
<!-- markdownlint-restore -->

## Meridian 59

The client and its modules are [Meridian 59](https://github.com/Meridian59/Meridian59)'s, by Andrew Kirmse and Chris
Kirmse and everyone who has contributed to it since, under the GNU General Public License, version 2. So are the
server, its game code, strings and rooms in the server image, built unmodified from the upstream commit the image's
`io.github.meridian59-crossplatform.upstream-commit` label names; the image carries the license as `/m59/LICENSE`.

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->

## Built From

| Project                                                                       | Used for                                                                      | License                   |
| ----------------------------------------------------------------------------- | ----------------------------------------------------------------------------- | ------------------------- |
| [Wine](https://www.winehq.org)                                                | Windows headers, controls, resource compiler, raster fonts. See [Wine](#wine) | LGPL 2.1 or later         |
| [GTK](https://www.gtk.org)                                                    | Windows, input and system dialogs on Linux                                    | LGPL 2.1 or later         |
| [OpenAL Soft](https://openal-soft.org)                                        | Sound                                                                         | LGPL 2.1 or later         |
| [libarchive](https://www.libarchive.org)                                      | Unpacking the server's update packages                                        | BSD 2-Clause              |
| [libcurl](https://curl.se)                                                    | The client's web requests                                                     | curl                      |
| [FreeType](https://freetype.org)                                              | Building the raster fonts                                                     | FreeType or GPL 2         |
| [zlib](https://zlib.net), [libpng](http://www.libpng.org/pub/png/libpng.html) | Images, as upstream builds them                                               | zlib, libpng              |
| [stb](https://github.com/nothings/stb)                                        | Ogg Vorbis music, as upstream builds it                                       | MIT or public domain      |
| [Liberation fonts](https://github.com/liberationfonts/liberation-fonts)       | Arial, Times New Roman and Courier New's metrics                              | SIL Open Font License 1.1 |
| [Go](https://go.dev)                                                          | The build's tools, and the server image's entry point                         | BSD 3-Clause              |
| [Debian](https://www.debian.org)                                              | The server image's base                                                       | Various, mostly GPL       |

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->

## Wine

[Wine](https://www.winehq.org)'s parts are under the GNU Lesser General Public License, version 2.1 or later, whose
text is in [`win32/wine/COPYING.LIB`](win32/wine/COPYING.LIB). They are in two places:

- **Wine 10.0's source release,** which the build downloads and uses unchanged: the Windows headers, the controls
  (`dlls/comctl32`), the system icons (`dlls/user32/resources`), the raster fonts (`fonts/`), and the tools `widl`,
  `wrc` and `sfnt2fon`. The controls, the icons and the fonts are part of the packaged client, and the headers and the
  tools are only used to build it.
- **`win32/wine/`** in this repository: what adapts those sources (`port/`), what they need when they run (`runtime/`),
  the tests of the controls (`tests/`), and the files ported from Wine (`derived/`):

  | File              | After Wine's                                   |
  | ----------------- | ---------------------------------------------- |
  | `scroll.cpp`      | `dlls/win32u/scroll.c`, `dlls/user32/scroll.c` |
  | `uitools.cpp`     | `dlls/user32/uitools.c`                        |
  | `tabbedtext.cpp`  | `dlls/user32/text.c`                           |
  | `winproc.cpp`     | `dlls/user32/winproc.c`                        |
  | `fontmetrics.cpp` | `dlls/win32u/freetype.c`, in part              |

[How It Works](docs/how-it-works.md#what-comes-from-wine) says what each part does.

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->

## People

<!-- markdownlint-disable -->
<div align="center">
  <a href="https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/graphs/contributors">
    <img src="https://contrib.rocks/image?repo=Meridian59-crossplatform/Meridian59-crossplatform">
  </a>
</div>
<!-- markdownlint-restore -->

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->
