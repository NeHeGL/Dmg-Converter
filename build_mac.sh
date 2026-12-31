#!/bin/sh
# macOS build (untested: there is no Mac here to try it on).
# Needs the Xcode command line tools and CMake (brew install cmake).
cd "$(dirname "$0")" || exit 1
exec sh build_linux.sh
