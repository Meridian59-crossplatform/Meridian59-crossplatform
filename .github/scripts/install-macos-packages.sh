#!/bin/sh
# What the client builds with on macOS, from Homebrew: bison 3 (the system's is
# 2.3), FreeType for the build's own tools, and Go for the ones in tools/.
# OpenAL Soft and libarchive are built from source (cmake/M59Dependencies.cmake).
set -eu
brew install --quiet bison flex freetype go ninja pipx
# clang-tidy for `ci tidy`, from PyPI: the version win32/.clang-tidy's checks are
# written for (tools/internal/tidy), the same as on Linux.  Homebrew's llvm has
# whichever is the latest.
PIPX_BIN_DIR="$(brew --prefix)/bin" pipx install --quiet clang-tidy==23.1.6
