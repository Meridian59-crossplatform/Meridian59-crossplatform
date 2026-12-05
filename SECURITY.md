<!-- markdownlint-disable -->
<div id="top"></div>
<!-- markdownlint-restore -->

# Security Policy

<!-- markdownlint-disable -->
<details>
  <summary>Table of Contents</summary>
  <ul>
    <li>
      <a href="#supported-versions">1. Supported Versions</a>
    </li>
    <li>
      <a href="#reporting-a-vulnerability">2. Reporting a Vulnerability</a>
    </li>
    <li>
      <a href="#what-counts">3. What Counts</a>
    </li>
    <li>
      <a href="#what-happens-next">4. What Happens Next</a>
    </li>
  </ul>
</details>
<!-- markdownlint-restore -->

## Supported Versions

Fixes go into the latest release only. Please check that a problem is still there in it before reporting.

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->

## Reporting a Vulnerability

Report it privately through a
[GitHub Security Advisory](https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/security/advisories/new),
never in a public issue, discussion or pull request. Please include:

- what an attacker can do, and what they need to do it;
- the steps to reproduce it;
- the release, and the system and its version.

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->

## What Counts

Anything in this fork's own code (the Win32 layer, the packages, the server image's own files, the build and the
workflows) that lets someone run code, read or change files, or get at what the client holds, such as:

- a server, an update package or a game file that makes the client do more than the Windows client would;
- the server image exposing its maintenance port, or more of the machine it runs on, than its documentation says;
- a package, image or workflow that ships or runs something it shouldn't.

A problem in the client's or the server's own sources is upstream's: report it to
[Meridian59/Meridian59](https://github.com/Meridian59/Meridian59) as its maintainers ask, and it reaches this fork
with the next weekly merge. Bugs that don't expose anything belong in a regular
[issue](https://github.com/Meridian59-crossplatform/Meridian59-crossplatform/issues/new/choose).

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->

## What Happens Next

The maintainer replies to a report within a few working days, works on a fix in the private advisory with you, and
releases it as soon as it's ready. The advisory is published once a fixed release is out, crediting you unless you'd
rather not be named.

<!-- markdownlint-disable -->
<p align="right"><a href="#top">(back to top)</a></p>
<!-- markdownlint-restore -->
