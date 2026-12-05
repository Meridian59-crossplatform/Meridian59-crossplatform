#!/bin/sh
# What the client builds and its tests run with, on Debian 13 (as root).
set -eu
apt-get update -qq
apt-get install -y -qq --no-install-recommends build-essential ca-certificates cmake ninja-build pkgconf golang-go \
  bison flex libgtk-4-dev libcurl4-openssl-dev libfreetype-dev libopenal-dev libarchive-dev fonts-liberation \
  xvfb xauth libgl1-mesa-dri libegl-mesa0 xz-utils pipx
# clang-tidy for `ci tidy`, from PyPI: the version win32/.clang-tidy's checks are
# written for (tools/internal/tidy), on every system the same.  Debian 13's is 19.
PIPX_HOME=/opt/pipx PIPX_BIN_DIR=/usr/local/bin pipx install --quiet clang-tidy==23.1.6
