#!/bin/bash
# Fetches the headers required to build obs-draw against the installed OBS.app.
# Tested with OBS Studio 33.0.3 (Qt 6.11.1) on macOS arm64.
set -euo pipefail

cd "$(dirname "$0")/.."
DEPS_DIR="$PWD/.deps"
OBS_VERSION="33.0.3"
QT_DEPS_TAG="2026-10-23"
mkdir -p "$DEPS_DIR"

if [ ! -f "$DEPS_DIR/obs-studio-$OBS_VERSION/libobs/obs.h" ]; then
	echo "Downloading OBS Studio $OBS_VERSION headers..."
	mkdir -p "$DEPS_DIR/obs-studio-$OBS_VERSION/frontend"
	curl -sL --max-time 300 -o "$DEPS_DIR/obs.tar.gz" \
		"https://github.com/obsproject/obs-studio/archive/refs/tags/$OBS_VERSION.tar.gz"
	tar xzf "$DEPS_DIR/obs.tar.gz" -C "$DEPS_DIR" \
		"obs-studio-$OBS_VERSION/libobs" "obs-studio-$OBS_VERSION/frontend/api"
	rm -f "$DEPS_DIR/obs.tar.gz"
fi

if [ ! -f "$DEPS_DIR/obs-studio-$OBS_VERSION/libobs/obsconfig.h" ]; then
	cat > "$DEPS_DIR/obs-studio-$OBS_VERSION/libobs/obsconfig.h" <<'EOF'
#pragma once

#define OBS_DATA_PATH "/Applications/OBS.app/Contents/Resources"
#define OBS_PLUGIN_PATH "~/Library/Application Support/obs-studio/plugins"
#define OBS_PLUGIN_DESTINATION "plugins"
#define OBS_RELEASE_CANDIDATE 0
#define OBS_BETA 0
EOF
fi

if [ ! -f "$DEPS_DIR/qt6/lib/QtWidgets.framework/Headers/qwidget.h" ]; then
	echo "Downloading OBS Qt 6 deps ($QT_DEPS_TAG)..."
	mkdir -p "$DEPS_DIR/qt6/lib"
	curl -sL --max-time 600 -o "$DEPS_DIR/qt6.tar.xz" \
		"https://github.com/obsproject/obs-deps/releases/download/$QT_DEPS_TAG/macos-deps-qt6-$QT_DEPS_TAG-arm64.tar.xz"
	tar xf "$DEPS_DIR/qt6.tar.xz" -C "$DEPS_DIR/qt6" \
		lib/QtCore.framework lib/QtGui.framework lib/QtWidgets.framework
	rm -f "$DEPS_DIR/qt6.tar.xz"
fi

mkdir -p "$DEPS_DIR/qt6/include"
ln -sfn ../lib/QtCore.framework/Headers "$DEPS_DIR/qt6/include/QtCore"
ln -sfn ../lib/QtGui.framework/Headers "$DEPS_DIR/qt6/include/QtGui"
ln -sfn ../lib/QtWidgets.framework/Headers "$DEPS_DIR/qt6/include/QtWidgets"

if [ ! -f "$DEPS_DIR/simde/x86/sse2.h" ]; then
	echo "Fetching simde headers..."
	rm -rf "$DEPS_DIR/simde"
	git clone --depth 1 -q https://github.com/simd-everywhere/simde.git "$DEPS_DIR/simde-repo"
	cp -R "$DEPS_DIR/simde-repo/simde" "$DEPS_DIR/simde"
	rm -rf "$DEPS_DIR/simde-repo"
fi

echo "Dependencies ready in $DEPS_DIR"
