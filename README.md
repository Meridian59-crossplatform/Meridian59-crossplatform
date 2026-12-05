<!-- markdownlint-disable -->
<div id="top"></div>

<div align="center">
  <a href="https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/releases/latest">
    <img src="https://img.shields.io/github/v/release/Meridian59-crossplatform/Meridian59-crossplatform.svg?style=for-the-badge" alt="Release" height="28">
  </a>
  <a href="https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/actions/workflows/build.yml">
    <img src="https://img.shields.io/github/actions/workflow/status/Meridian59-crossplatform/Meridian59-crossplatform/build.yml?branch=master&style=for-the-badge" alt="Build" height="28">
  </a>
  <a href="https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/issues">
    <img src="https://img.shields.io/github/issues/Meridian59-crossplatform/Meridian59-crossplatform.svg?style=for-the-badge" alt="Issues" height="28">
  </a>
  <a href="https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/blob/master/LICENSE">
    <img src="https://img.shields.io/badge/license-GPL--2.0-blue.svg?style=for-the-badge" alt="License" height="28">
  </a>
  <br>
  <br>
  <img src="docs/assets/icon.png" alt="Logo" width="128" height="128">
  <h3>Meridian59-crossplatform</h3>
  <p>The Meridian 59 client on Linux and macOS, and its server in a container to play against.</p>
  <br>
  <p>
    <a href="https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/issues/new?labels=question&template=01_question.md">Ask a Question</a>
    &bullet;
    <a href="https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/issues/new?labels=bug&template=02_bug.md">Report a Bug</a>
    &bullet;
    <a href="https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/issues/new?labels=enhancement&template=03_feature.md">Request a Feature</a>
  </p>
</div>
<details>
  <summary>Table of Contents</summary>
  <ul>
    <li>
      <a href="#about-the-project">1. About the Project</a>
    </li>
    <li>
      <a href="#quick-start">2. Quick Start</a>
    </li>
    <li>
      <a href="#documentation">3. Documentation</a>
    </li>
    <li>
      <a href="#contributing">4. Contributing</a>
    </li>
    <li>
      <a href="#license">5. License</a>
    </li>
  </ul>
</details>
<!-- markdownlint-restore -->

> [!WARNING]
> **Unofficial and experimental.** This is a fork of Meridian 59's open-source client, kept as an experiment in running
> the client on Linux and macOS. The server image is upstream's open-source server, unmodified. None of it is affiliated
> with or endorsed by [Meridian59.com](https://meridian59.com) or the original authors.
>
> **Not for the official servers.** Third-party clients are strictly forbidden on the official
> [Meridian59.com](https://meridian59.com) servers (101 and 102). Nothing here is meant to push anyone into using this
> client there. If you do, you do so at your sole responsibility.
>
> **No artwork, music or sounds.** Neither the client's packages nor the server image contain the game's artwork,
> music or sounds. Those have to come from elsewhere.

## About the Project

[Meridian 59](https://github.com/Meridian59/Meridian59) is an open-source MMORPG whose client is written for Windows.
This fork builds that same client for Linux and macOS without rewriting it: the client's sources stay as upstream has
them apart from a few portability fixes, and a layer underneath provides the part of the Windows API they use, drawn
with GTK 4 on Linux and AppKit on macOS, with Direct3D 9 on OpenGL.

- Every Monday a pull request brings in what changed upstream, and merging it releases a new version.
- macOS gets a universal app in a disk image, for Apple Silicon and Intel.
- Linux gets a Flatpak that runs on any distribution, and a plain folder for distributions with GTK 4.18 or later.
- Every release also has upstream's server, unmodified and at the same upstream commit as the client, as a container
  image to play against on your own machine.

Windows players should use the original client from [Meridian59/Meridian59](https://github.com/Meridian59/Meridian59);
this fork doesn't build or ship one.

<!-- markdownlint-disable -->
<div align="center">
  <img src="docs/assets/screenshot-macos.png" alt="The client on macOS, in The Streets of Tos" width="760">
</div>
<!-- markdownlint-restore -->

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->

## Quick Start

1. Download the package for your system from the
   [latest release](https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/releases/latest), and install
   it:

   - **macOS:** open the `.dmg` and drag **Meridian 59** to Applications. The app isn't signed by Apple, so the first
     time, open it, then allow it under _System Settings > Privacy & Security > Open Anyway_.
   - **Linux, Flatpak:**

     ```bash
     flatpak install --user Meridian59-crossplatform-*.flatpak
     ```

   - **Linux, folder:** unpack the `.tar.xz` anywhere and run `meridian` in it.

2. Start the client once. It makes its game folder, `~/.meridian59`, and tells you the game's resources are missing.

3. Put the game's resources (artwork, music and sounds) in `~/.meridian59/resource`. They aren't part of this
   project and have to come from elsewhere.

4. Start the client again.

That's the client running. To play, it needs a server: this project's server image, on your own machine.

- **With the packaged client:** [Local Server](docs/local-server.md) has the three steps: start the image, copy its
  strings and rooms to the client, and point the client at it.
- **From a checkout,** with [Docker](https://docs.docker.com/get-started/get-docker/) and the
  [build's prerequisites](docs/building.md):

  ```bash
  task run:local
  ```

  builds the client and the server, starts the server and logs the client in to it.

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->

## Documentation

- [Getting Started](docs/getting-started.md): installing the client, where the game's resources go, and connecting.
- [Game Folder](docs/game-folder.md): `~/.meridian59`, what's in it and how to get to it.
- [Local Server](docs/local-server.md): the server image, and playing on it with the client.
- [How It Works](docs/how-it-works.md): the Win32 layer, what it's built from and what it leaves out.
- [Building](docs/building.md): building the client and the server image, and running the layer's tests.
- [Debugging](docs/debugging.md): the client's and the layer's debug output, and debuggers.
- [Troubleshooting](docs/troubleshooting.md): what can go wrong and what to do about it.
- [Development](docs/development.md): how the repository is laid out, working in the layer and the tools, upstream's
  weekly merge, and releasing.

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->

## Contributing

Contributions are welcome, from a typo in the docs to a part of the Windows API the client needs. Please read the
[contributing guidelines](CONTRIBUTING.md) first, and see [Development](docs/development.md) for how the code is laid
out, how it's tested and how upstream's changes come in. Fixes to the client or the server themselves belong
upstream, in [Meridian59/Meridian59](https://github.com/Meridian59/Meridian59), and reach this fork with the next
weekly merge.

To report a vulnerability, please follow the [security policy](SECURITY.md) instead of opening an issue.

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->

## License

Distributed under the GNU General Public License, version 2, as Meridian 59 itself. See [`LICENSE`](LICENSE). The
layer builds parts of [Wine](https://www.winehq.org), which is under the GNU Lesser General Public License, version 2.1
or later. [Attribution](ATTRIBUTION.md) lists everything the client and the server image are built from.

"Meridian" is a registered trademark of its owners, who don't endorse this project.

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->
