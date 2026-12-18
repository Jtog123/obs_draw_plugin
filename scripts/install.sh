#!/bin/bash
# Builds obs-draw and installs it into the user OBS plugins directory.
set -euo pipefail

cd "$(dirname "$0")/.."

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j "$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

PLUGIN_DIR="$HOME/Library/Application Support/obs-studio/plugins/obs-draw.plugin"
rm -rf "$PLUGIN_DIR"
mkdir -p "$PLUGIN_DIR/Contents/MacOS" "$PLUGIN_DIR/Contents/Resources"
cp build/obs-draw "$PLUGIN_DIR/Contents/MacOS/obs-draw"
cp packaging/Info.plist "$PLUGIN_DIR/Contents/Info.plist"
cp -R data/locale "$PLUGIN_DIR/Contents/Resources/locale"

codesign --force --deep --sign - "$PLUGIN_DIR"

echo "Installed obs-draw to: $PLUGIN_DIR"
