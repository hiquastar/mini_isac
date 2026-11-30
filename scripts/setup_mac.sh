#!/usr/bin/env bash
# Install everything mini_isac needs on macOS. Needs Homebrew.
set -euo pipefail

if ! command -v brew >/dev/null 2>&1; then
    echo "Homebrew is missing. Install it from https://brew.sh first." >&2
    exit 1
fi

brew install czmq meson ninja pkg-config sox

echo "Done. Build with: meson setup build && ninja -C build"
