#!/bin/sh
# Builds DMG-Converter on Linux (and on macOS, through build_mac.sh).
# The first build downloads the decoder and window libraries.
# On Debian and Ubuntu, anything missing is installed for you.
cd "$(dirname "$0")" || exit 1

if command -v apt-get >/dev/null 2>&1; then
    need=""
    for p in build-essential cmake libx11-dev libxext-dev libxft-dev libxinerama-dev \
             libxcursor-dev libxrender-dev libxfixes-dev libfontconfig1-dev; do
        dpkg -s "$p" >/dev/null 2>&1 || need="$need $p"
    done
    if [ -n "$need" ]; then
        echo "Installing:$need"
        sudo apt-get update && sudo apt-get install -y $need || exit 1
    fi
fi

if ! command -v cmake >/dev/null 2>&1; then
    echo "CMake and a C++ compiler are needed."
    echo "On a Mac: xcode-select --install, then brew install cmake"
    echo "Fedora:   sudo dnf install gcc-c++ cmake libX11-devel libXext-devel libXft-devel libXinerama-devel libXcursor-devel libXrender-devel libXfixes-devel fontconfig-devel"
    exit 1
fi

cmake -S . -B build-unix -DCMAKE_BUILD_TYPE=Release || exit 1
cmake --build build-unix -j 8 || exit 1
cp build-unix/DMG-Converter ./DMG-Converter || exit 1
echo
echo "Done!  ./DMG-Converter is ready."
