# OBS Draw

Native OBS Studio plugin for macOS that adds a compact drawing dock. Drawings are rendered through libobs as an overlay source in the current scene, so they appear in preview, recordings, and streams.

Built from scratch as a minimal, reliable alternative to OBS Draw Dock, with operation-based undo/redo and macOS-reliable keyboard shortcuts.

## Features

- **Draw directly over the OBS preview.** Input is captured app-wide over the preview widget and mapped to OBS canvas coordinates (1920×1080 or whatever canvas is configured). Strokes stay aligned when the OBS window/preview is resized.
- **Rendered in OBS output.** Strokes are drawn by a native libobs custom-draw source (`obs-draw-source`) added to the scene, not painted on the preview UI.
- **Tools:** Pen, Highlighter (50% alpha, starts as a 16 px yellow marker), Arrow (drag start → tip for reaction-style pointing), Eraser (removes/splits strokes; starts at 24 px), Clear.
- **Quick size presets:** one-click 2 / 4 / 8 / 16 / 24 / 40 px buttons plus the exact 1–100 px spin box. Pen, Highlighter, Arrow, and Eraser each remember their own size, and Pen/Highlighter/Arrow remember their own color. Defaults: Pen 4 px red, Highlighter 16 px yellow, Arrow 4 px red, Eraser 24 px.
- **Size-accurate cursor ring:** while drawing mode is on, the cursor over the preview shows the current brush/eraser diameter and color.
- **Undo/redo:** operation history for draw, arrow, erase, and clear; consecutive undo/redo; new edits discard redo history; clear and erase are undoable.
- **Reliable macOS shortcuts:** Cmd+Z, Cmd+Shift+Z, plus configurable OBS hotkeys (Clear has no default binding). Works regardless of which OBS widget has focus, and survives closing the dock.
- **Tablet/pen input:** handles Qt tablet events (`QTabletEvent`) from Wacom/Intuos-style devices in addition to mouse input; the eraser end of a pen selects the Eraser tool for that stroke.
- **Settings persistence:** tool sizes and colors are saved per OBS profile under `[OBSDraw]` in the profile config and restored on restart. Drawing history is still never persisted.
- **No interference by default:** drawing mode starts **Off** so preview clicks select/edit sources normally. Click **Draw: On** (or reopen the dock and turn it on) when you want to annotate. Hiding/closing the dock automatically turns drawing mode off.
- **Persistent overlay layer:** once created on your first drawing gesture, the `OBS Draw Overlay` layer stays in the scene (locked at the top) across Clear, Undo/Redo, and OBS restarts. Clear/Undo remove strokes, not the layer.
- **Overlay respects manual deletion:** if you explicitly remove the `OBS Draw Overlay` source from Sources, the plugin stops re-adding it; it comes back only when you start a new drawing gesture.

## Requirements

- macOS 12+ (tested on macOS 15.4 arm64, OBS Studio 33.0.3, Qt 6.11.1).
- OBS Studio installed at `/Applications/OBS.app`.
- Xcode Command Line Tools (clang), CMake 3.20+, `curl`, `git`, `codesign` (Xcode CLT).
- The plugin links against the frameworks bundled inside the installed `/Applications/OBS.app/Contents/Frameworks` (libobs, obs-frontend-api, Qt).

## Build and install

The repository includes a dependency fetch script that downloads the OBS 33.0.3 headers, OBS's Qt 6.11.1 deps headers, and simde into `.deps/`:

```bash
./scripts/fetch-deps.sh
./scripts/install.sh
```

`scripts/install.sh` configures CMake, builds the plugin, installs the bundle to:

```
~/Library/Application Support/obs-studio/plugins/obs-draw.plugin
```

and ad-hoc signs it (`codesign --force --deep --sign -`).

Manual build:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
cmake --install build --prefix "$HOME/Library/Application Support/obs-studio/plugins"
codesign --force --deep --sign - "$HOME/Library/Application Support/obs-studio/plugins/obs-draw.plugin"
```

Bundle layout produced:

```
obs-draw.plugin/
  Contents/
    Info.plist
    MacOS/obs-draw
    Resources/locale/en-US.ini
```

## Usage

1. Restart OBS after installing.
2. Open **Docks → OBS Draw** from the menu bar. The dock is a floating window; dock it or move it away from the preview.
3. Click **Draw: Off → Draw: On** in the dock when you are ready to annotate. Drawing mode starts off so normal OBS preview editing (selecting/moving sources) works untouched. Hiding or closing the dock turns it back off automatically.
4. Use the dock controls:
   - **Pen** / **Highlighter** / **Arrow** / **Eraser** tool buttons. Each tool keeps its own size (and Pen/Highlighter/Arrow their own color).
   - **Color** opens the system color picker for the active drawing tool (disabled for Eraser).
   - **Size** quick presets **2 / 4 / 8 / 16 / 24 / 40** set the active tool's thickness in one click; the spin box sets any exact value 1–100 px.
   - **Undo**, **Redo**, **Clear** (also available as keyboard shortcuts).
   - **Draw: On/Off** toggles input capture. When off, OBS behaves normally.
5. The `OBS Draw Overlay` layer is created on your first drawing and then remains in the scene across Clear, Undo/Redo, and OBS restarts, so your layer stack stays stable. Clearing/undoing removes strokes, never the layer. If you explicitly delete the layer from Sources, it stays deleted (it will not pop back on scene events); it is only re-added when you start a new drawing gesture with drawing mode on.
6. Close the dock from its close button or **Docks → OBS Draw**; shortcuts continue to work while OBS is active and the dock can be reopened from the Docks menu. Re-enable **Draw: On** after reopening.

The overlay source (`OBS Draw Overlay`) is created lazily on the first drawing gesture and then kept in the scene(s) as a locked top layer, even when empty. On startup the plugin adopts the restored layer instead of duplicating or removing it. Deleting the layer manually suppresses it until the next drawing gesture. Drawing strokes themselves are not persisted across restarts.

**Conflict note:** if the older Exeldro "Draw" / OBS Draw Dock plugin is also installed, its floating dock window can overlap this toolbar and intercept clicks intended for Highlighter/Arrow/Eraser, and it adds its own global draw source. Remove/disable that plugin when using OBS Draw (its bundle and `plugin_config` folder were deleted from this workspace's OBS user directory).

## Architecture

Three separated components:

| Component | Files | Responsibility |
|---|---|---|
| Drawing engine | `src/draw-engine.{hpp,cpp}`, `src/draw-input.{hpp,cpp}` | Stroke data, colors/thickness/opacity, capsule erase geometry, operation-based undo/redo history, preview→canvas coordinate mapping, mouse/tablet input capture |
| Rendering engine | `src/draw-render.{hpp,cpp}` | `obs_source_info` custom-draw source; builds stroke ribbons into GPU vertex buffers using the libobs `SolidColored` technique; scales with canvas; caches committed geometry and reuses buffers |
| OBS integration | `src/draw-controller.{hpp,cpp}`, `src/draw-dock.{hpp,cpp}`, `src/plugin-main.cpp` | Module load/unload, dock registration and toolbar UI, frontend lifecycle events, scene source management, OBS hotkey registration/config, app-wide key filter |

### Data model and history

- `Stroke`: tool, packed color (`0xAABBGGRR`), thickness, opacity, points (`x`, `y`, `pressure`).
- `Operation`: name plus `before`/`after` stroke snapshots for draw, erase, and clear. `DrawingEngine` keeps an applied-operation index; undo restores `before`, redo restores `after`, and a new operation truncates the redo tail.
- Eraser: each eraser segment is a capsule; `eraseStrokesAlongCapsule` removes intervals inside the capsule from every freehand stroke polyline and splits strokes into separate pieces where only part was erased. Arrows are atomic annotations: touching an arrow with the eraser removes the whole arrow. Erase gestures apply live per segment and commit a single undoable operation on release (no-op if nothing was touched).
- Arrow: a two-point `Stroke`; while dragging, the endpoint is updated in place, and on release the renderer draws a shaft ribbon plus a proportional arrow head. A click without drag is discarded instead of creating an invisible stroke.

### Rendering notes

- The source (`obs-draw-source`) uses `OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW` and renders with libobs' built-in `OBS_EFFECT_SOLID` / `SolidColored` technique, with per-vertex colors and alpha blending.
- Strokes are stored in canvas pixel coordinates; the source reports the current base canvas width/height from `obs_get_video_info`, so the overlay fills the canvas at any output size.
- Pen/highlighter strokes are built as a single triangle ribbon (miter joins) so semi-transparent highlighter strokes do not darken at overlaps.
- Renderer caches committed stroke geometry on `committedVersion` changes and the in-progress stroke on `activeVersion` changes; dynamic vertex buffers grow geometrically and reuse their CPU/GPU storage. Active stroke scratch vectors are reused across mouse moves.

## Keyboard shortcuts

See [docs/KEYBOARD_SHORTCUTS.md](docs/KEYBOARD_SHORTCUTS.md) for defaults, registration details, persistence, and the macOS de-duplication strategy.

## Known limitations / scope

- Initial release targets macOS only. Core drawing engine and history are platform-independent; the input layer uses Qt and the OBS integration uses the OBS frontend API.
- Drawings are not persisted across OBS restarts. Per-tool sizes and colors are persisted per profile (`[OBSDraw]` in the profile config); if the profile config has no `[OBSDraw]` entries, the built-in defaults above are used.
- Pen pressure is stored on points but does not modulate thickness (thickness is set from the Size control).
- Changing the base canvas resolution in OBS Settings does not rescale existing strokes; window/preview resizing and output scaling are handled.
- The arrow head scales with stroke thickness (fixed proportions); very short arrows shrink their head to fit.
- Physical Intuos Pro hardware and live streaming were not exercised in this environment (see test checklist); tablet input uses Qt's `QTabletEvent` path and is also covered by mouse event handling for devices that emit mouse events.
- Clear has no default shortcut; bind it in OBS **Settings → Hotkeys**.

## Testing

```bash
ctest --test-dir build --output-on-failure
```

`tests/test_engine.cpp` covers draw/undo/redo history, redo truncation, erase splitting geometry, erase undo, clear undo, dots, and property preservation. See [TEST_CHECKLIST.md](TEST_CHECKLIST.md) for the manual/automated OBS verification checklist and results from the development session.
