<!-- markdownlint-disable -->
<div id="top"></div>
<!-- markdownlint-restore -->

# Contributing to Meridian59-crossplatform

Thanks for wanting to help. Questions, bug reports, ideas, docs and code are all welcome, and this page says how each of
them works here.

<!-- markdownlint-disable -->
<details>
  <summary>Table of Contents</summary>
  <ul>
    <li>
      <a href="#code-of-conduct">1. Code of Conduct</a>
    </li>
    <li>
      <a href="#asking-a-question">2. Asking a Question</a>
    </li>
    <li>
      <a href="#reporting-a-bug">3. Reporting a Bug</a>
    </li>
    <li>
      <a href="#suggesting-a-feature">4. Suggesting a Feature</a>
    </li>
    <li>
      <a href="#contributing-code">5. Contributing Code</a>
      <ul>
        <li>
          <a href="#commits-and-pull-requests">5.1. Commits and Pull Requests</a>
        </li>
        <li>
          <a href="#changelog">5.2. Changelog</a>
        </li>
      </ul>
    </li>
    <li>
      <a href="#improving-the-docs">6. Improving the Docs</a>
    </li>
  </ul>
</details>
<!-- markdownlint-restore -->

## Code of Conduct

Everyone taking part is expected to follow the [Code of Conduct](CODE_OF_CONDUCT.md).

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->

## Asking a Question

Check the [documentation](README.md#documentation) and the existing [issues](https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/issues)
first. If the answer isn't there,
[ask](https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/issues/new?labels=question&template=01_question.md).
Questions about the game itself, or about the server beyond running this project's image of it, are better asked
upstream, in [Meridian59/Meridian59](https://github.com/Meridian59/Meridian59).

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->

## Reporting a Bug

Search the [issues](https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/issues?q=label%3Abug) first,
in case it's already known. Otherwise
[open one](https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/issues/new?labels=bug&template=02_bug.md)
with the release, the system and its version, what you did, what you expected and what happened instead.
[Debugging](docs/debugging.md) shows how to get the client's log, which helps more than anything else.

A bug the Windows client has too, or one in the server itself, is upstream's: report it to
[Meridian59/Meridian59](https://github.com/Meridian59/Meridian59). Security problems go through the
[security policy](SECURITY.md) instead, never a public issue.

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->

## Suggesting a Feature

Open a
[feature request](https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/issues/new?labels=enhancement&template=03_feature.md)
that describes the problem it solves, not only the solution. This fork brings the client to more systems and ships
upstream's server in a container, and nothing else, so a change to the game or to how the client plays belongs
upstream.

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->

## Contributing Code

[Development](docs/development.md) explains how the code fits together, and [Building](docs/building.md) how to build
and test it. Before opening a pull request, check it builds, and the layer's tests and the linters pass:

```bash
task test
task lint
```

The client's sources stay as close to upstream as possible and the server is upstream's unmodified, so changes go
into the layer (`win32/`), the client's start (`app/`), the tools (`tools/`), the packaging, the server image's own
files (`server/`) or the build.
Changes that need discussing are best raised in an issue first. Small fixes can go straight to a pull request.

A Windows function the layer lacks goes in `win32/domain/`, in the folder of the Windows DLL that has it, with a
`_test.c` next to it that checks Windows' behavior. [Working in the Layer](docs/development.md#working-in-the-layer)
has the details.

### Commits and Pull Requests

Commit messages follow [Conventional Commits](https://www.conventionalcommits.org/) (`feat:`, `fix:`, `docs:`,
`chore:`). A pull request of one commit is titled after it; one of several gets a plain lowercase title in the same
spirit and is merged with a merge commit. Fill in the pull request template, and keep code, comments and docs in
English.

### Changelog

Every user-facing change gets a changelog entry, written with `task changelog:new`. Internal changes (CI, refactoring,
tests) get the `no changelog` label instead.

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->

## Improving the Docs

The [docs](README.md#documentation) are plain Markdown, and fixes to them are as welcome as code. Keep them short and concrete.

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->
