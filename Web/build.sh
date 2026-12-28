#!/usr/bin/env bash
set -euo pipefail
# Build the engine for the browser demos in site/play. Needs Emscripten (tested with 3.1.6).
#
#   Web/build.sh
#
# Writes site/play/engine.js (renders a program to a WAV) and site/play/editor/live.wasm (plays live).
# The plugin's source is not changed. below-the-floor.patch is applied to a copy, and lets the editor
# demo close the filter past the 311 Hz floor of the real machine. It is off unless the page turns it on.
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/Plugin/Source"
cp -R "$ROOT/Plugin/Source/S950" "$ROOT/Plugin/Source/S1000" "$TMP/Plugin/Source/"
cp -R "$ROOT/Headless" "$TMP/Headless"
cp "$ROOT"/Web/*.cpp "$TMP/"
cd "$TMP"
patch -s -p1 < "$ROOT/Web/below-the-floor.patch"
ENGINE="Plugin/Source/S950/Engine.cpp Plugin/Source/S950/Voice.cpp"
em++ -std=c++17 -O3 -w -I. -IHeadless -o engine.js offline.cpp Headless/S950Headless.cpp $ENGINE \
  -s SINGLE_FILE=1 -s MODULARIZE=1 -s EXPORT_NAME=Atlantis -s FORCE_FILESYSTEM=1 -s ENVIRONMENT=web,node \
  -s ALLOW_MEMORY_GROWTH=1 -s DISABLE_EXCEPTION_CATCHING=0 -s EXPORTED_RUNTIME_METHODS='["ccall","FS"]'
em++ -std=c++17 -O3 -w -fno-exceptions --no-entry -I. -IHeadless -o live.wasm live.cpp $ENGINE \
  -s STANDALONE_WASM=1 -s ALLOW_MEMORY_GROWTH=1
cp engine.js "$ROOT/site/play/engine.js"
cp live.wasm "$ROOT/site/play/editor/live.wasm"
