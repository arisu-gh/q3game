#!/bin/sh
# Builds the whole game into build/Release/. Linux needs SDL2 headers
# (Debian/Ubuntu: sudo apt install build-essential cmake libsdl2-dev).
set -e
cd "$(dirname "$0")"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release "$@"
cmake --build build --config Release --parallel
echo
echo "Done. Run the game: build/Release/play-hardline"
