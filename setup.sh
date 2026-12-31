#!/bin/sh
# DMG Converter: setup for Linux and macOS. "sh setup.sh" for the menu, or name what you want: sh setup.sh app | build | shortcuts
# It prepares what is needed the first time. Tested on Ubuntu; macOS is untested.
cd "$(dirname "$0")" || exit 1

# macOS: install what is missing with Homebrew, as apt does on Ubuntu (not tried on a real Mac)
mac_brew() {
    command -v brew >/dev/null 2>&1 && return 0
    for b in /opt/homebrew/bin/brew /usr/local/bin/brew; do [ -x "$b" ] && { eval "$("$b" shellenv)"; return 0; }; done
    printf 'Homebrew installs the missing tools (https://brew.sh). Install it now? [y/N] '
    read -r a; case "$a" in y|Y) ;; *) return 1 ;; esac
    /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)" || return 1
    for b in /opt/homebrew/bin/brew /usr/local/bin/brew; do [ -x "$b" ] && { eval "$("$b" shellenv)"; return 0; }; done
    return 1
}
if [ "$(uname -s)" = Darwin ]; then
    if ! xcode-select -p >/dev/null 2>&1; then
        echo "Apple's command line tools are needed. Finish the window that opens, then run this again."
        xcode-select --install; exit 1
    fi
    command -v cmake >/dev/null 2>&1 || { mac_brew && brew install cmake; }
fi

build() (
set -e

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
)

do_app() {
[ -x "DMG-Converter" ] || build || return 1
"./DMG-Converter"
}

do_shortcuts() {
[ -x "DMG-Converter" ] || build || return 1
for dir in "${SETUP_SHORTCUT_DIR:-$HOME/.local/share/applications}" "${SETUP_SHORTCUT_DIR:-$HOME/Desktop}"; do
    mkdir -p "$dir"
    printf '[Desktop Entry]\nType=Application\nName=DMG Converter\nExec="%s"\nPath=%s\nIcon=%s\nTerminal=false\n' \
        "$PWD/DMG-Converter" "$PWD" "$PWD/icon.png" > "$dir/DMG Converter.desktop"
    chmod 755 "$dir/DMG Converter.desktop"
done
echo "Shortcuts added."
}

DO="$1"
if [ -z "$DO" ]; then
    printf '\n  DMG Converter\n\n'
    echo '    1. Start app'
    echo '    2. Build the program'
    echo '    3. Add to the applications menu and desktop'
    printf '\n  Pick a number, or Enter to quit: '
    read -r n
    case "$n" in
        1) DO=app ;;
        2) DO=build ;;
        3) DO=shortcuts ;;
        *) exit 0 ;;
    esac
fi
case "$DO" in
    app) do_app ;;
    build) build ;;
    shortcuts) do_shortcuts ;;
    *) echo "Use: sh setup.sh app | build | shortcuts"; exit 2 ;;
esac
