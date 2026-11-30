#!/usr/bin/env bash
# Install everything mini_isac needs on Ubuntu (server laptop or WSL client).
set -euo pipefail

sudo apt-get update
sudo apt-get install -y \
    build-essential meson ninja-build pkg-config \
    libczmq-dev \
    iw network-manager \
    sox \
    python3-matplotlib

echo "Done. Build with: meson setup build && ninja -C build"
