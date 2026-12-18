# Test Checklist — OBS Draw

Environment: macOS 15.4 (arm64), OBS Studio 33.0.3 (Qt 6.11.1), plugin built from this repository and installed at `~/Library/Application Support/obs-studio/plugins/obs-draw.plugin`.

Legend: ✅ verified in this session · ⚠️ implemented, not hardware/end-to-end verified · ❌ not run

## Automated unit tests

Command: `ctest --test-dir build --output-on-failure` / `./build/test_engine`

| Check | Result |
|---|---|
| Draw 5 strokes; undo 5; redo 5 | ✅ `testDrawAndUndoRedo` |
| Undo twice, draw new stroke → redo history discarded | ✅ `testDrawAndUndoRedo` |
| Active stroke not in history until release; cancel discards | ✅ `testActiveStrokeAndCancel` |
| Single click creates a dot; highlighter properties preserved | ✅ `testActiveStrokeAndCancel`, `testHighlighterAndColorProperties` |
| Clear removes all and is undoable/redoable; no-op when empty | ✅ `testClearUndo` |
| Erase capsule splits a stroke into two pieces with a gap | ✅ `testEraseGeometrySplit` |
| Large eraser removes stroke entirely; distant eraser is a no-op | ✅ `testEraseGeometrySplit` |
| Erase perpendicular across stroke splits it; undo restores original point count; redo re-splits | ✅ `testEraseSegmentAndUndo` |
| Erase gesture that touches nothing does not create history | ✅ `testEraseSegmentAndUndo` |
| Erase a dot and undo | ✅ `testEraseDotAndUndo` |

## Drawing (live OBS)

Automation: synthetic mouse/pen events posted to the OBS window (Accessibility-trusted CGEvent) while observing the plugin's `--verbose` log and extracting frames from OBS recordings.

| Check | Result | Evidence |
|---|---|---|
| Draw a pen stroke over the OBS preview | ✅ | Log: `press canvas=(163.41, 277.03) tool=pen`, `release -> committed (strokes=1 undo=1 redo=0)`. |
| Stroke appears in recording output at correct canvas position | ✅ | Recorded 1920×1080 frame: red pixels bbox `(162,276)–(595,601)` vs logged canvas `(163.4,277.0)–(596.3,601.6)`. |
| Change thickness | ✅ | Set Size to 20 via dock accessibility increment; highlighter bbox height ≈ expected 20 px + anti-aliasing (`y 376–503` for a diagonal). |
| Change color | ✅ | Opened Color dialog, switched to RGB sliders, set `#0000FF`, clicked OK; Color tooltip updated to `#0000ff`; recorded blue pixels bbox `(218,222)–(733,367)` matching logged canvas `(216.9,224.0)–(733.9,367.7)`. |
| Highlighter is semi-transparent | ✅ | Highlighter at default red/35% opacity recorded with max red ≈108 and center sample `rgb(85,0,2)` instead of `(255,0,0)`, and no darkening at joints. |
| Drawing follows OBS canvas coordinates, not dock coordinates | ✅ | Preview mapping log matched OBS 33 preview geometry (`GetScaleAndCenterPos`, `PREVIEW_EDGE_SIZE=10`, DPR 2); recorded pixel positions matched logged canvas coordinates within 1–2 px. |
| Resize OBS window → strokes remain correctly positioned | ✅ | Resized main window 1459×883 → 1100×760; preview mapping changed (`scale 0.9241 → 0.6963`, origin `353,10 → 213,10`); prior highlighter stayed at the same canvas position in a new recording, and the new stroke recorded at its newly mapped canvas coordinates `(417.9,425.1)–(992.4,741.1)` (recorded bbox `(414,418)–(996,749)` with thickness 20). |
| Multiple independent strokes | ✅ | Five drags produced `strokes=1..6`; all visible in recording. |
| Drawing mode off does not draw or interfere | ✅ | Toggled `Drawing: Off`; drag over preview produced no new `press`/`release` log and no stroke; toggling back on restored drawing. |
| Dock open / close / reopen | ✅ | Opened via **Docks → OBS Draw**; hidden via the same menu (window disappeared); reopened; closed dock still allowed undo via shortcut. |
| Eraser tool removes portions of strokes live | ✅ | Selected Eraser; vertical drag logged `tool=eraser`; four crossed strokes split into eight (`strokes 8 → 12`). |
| Eraser undo | ✅ | `Cmd+Z` after erase restored `strokes=12 → 7` (undo depth restored). |
| Clear button | ✅ | Clicked Clear: `clear -> done (strokes=0 undo=8 redo=0)`; Undo button restored 7 strokes; Redo cleared again. |
| Clear undo via keyboard | ✅ | After configurable Clear hotkey, `Cmd+Shift+K` logged `clear -> done (strokes=0 ...)`; `Cmd+Z` logged `undo -> done (strokes=1 undo=1 redo=1)`. |

## Undo/redo (keyboard, live OBS)

| Check | Result | Evidence |
|---|---|---|
| `Cmd+Z` works with dock focused | ✅ | Clicked dock title bar; Cmd+Z: `undo -> done (strokes=0 undo=0 redo=1)`; Cmd+Shift+Z: `redo -> done (strokes=1 undo=1 redo=0)`. |
| `Cmd+Shift+Z` works with dock focused | ✅ | Same run above. |
| `Cmd+Z` / `Cmd+Shift+Z` work with dock unfocused (main OBS window focused) | ✅ | Focused OBS main window title bar; Cmd+Z / Cmd+Shift+Z each produced exactly one undo/redo (no double-trigger from OBS hotkey callback). |
| Shortcuts work when the dock is hidden/closed | ✅ | Hid dock via Docks menu; Cmd+Z still logged `undo -> done (strokes=0 undo=8 redo=2)`. |
| 5 strokes → undo ×5 → redo ×5 | ✅ | Log sequence: strokes `2→6` then undo `6→1` (5 steps), redo `1→6` (5 steps). |
| Undo twice → draw new stroke → redo discarded | ✅ | After two undos (`strokes 6→4`), new stroke committed `strokes=5 undo=5 redo=0`; Cmd+Shift+Z logged `redo -> no-op`. |
| Default bindings shown in toolbar tooltips | ✅ | Undo `Undo (⌘Z)`, Redo `Redo (⇧⌘Z)`, Clear `Clear canvas (Unassigned)`. |
| Configurable OBS hotkey | ✅ | Saved `OBSDraw.Clear` binding (`Cmd+Shift+K`) in profile config; after restart tooltip showed `Clear canvas (⇧⌘K)` and the shortcut cleared the canvas. |
| Hotkeys listed in OBS Settings | ✅ | **Settings → Hotkeys** accessibility tree contains `OBS Draw: Undo`, `OBS Draw: Redo`, `OBS Draw: Clear`. |

## OBS integration

| Check | Result | Evidence |
|---|---|---|
| Plugin loads at startup | ✅ | OBS log: `Loading module: obs-draw`, `[obs-draw] plugin loaded`, listed under `Loaded Modules`. |
| Plugin survives restart | ✅ | Clean shutdown (log `Number of memory leaks: 0`, no new crash report), relaunched, plugin loaded again; defaults/config reapplied. |
| Open and close the dock | ✅ | **Docks → OBS Draw** opens; toggling hides; reopening restores controls and state. |
| Toggle drawing mode | ✅ | `Drawing: On` ↔ `Drawing: Off` text/tooltip state updated; input capture enabled/disabled accordingly. |
| Switch scenes | ✅ | Added `Scene 2`, double-clicked row → log `User switched to scene 'Scene 2'` and `User added source 'OBS Draw Overlay' (obs-draw-source) to scene 'Scene 2'`; recording on Scene 2 contained the existing strokes. |
| Start and stop recording | ✅ | Multiple recordings started/stopped from OBS UI; output finalized correctly; frames inspected. |
| Start and stop streaming | ❌ | Not run — no streaming service configured in the test profile; recording path exercises the same output pipeline. |
| Close OBS without crashes or leaks | ✅ | Clean exit log ends `Number of memory leaks: 0`; no crash report created for the final build. Earlier crash (scene item refcount bug) was found and fixed: `obs_scene_add` returns an item owned by the scene and must not be released by the caller. |
| Stale overlay cleanup across restarts | ✅ | Log shows restored `OBS Draw Overlay`/`OBS Draw Overlay 2` items removed at startup; plugin reuses an existing restored source instance instead of creating duplicates. |

## macOS-specific

| Check | Result | Evidence |
|---|---|---|
| `Cmd+Z` works | ✅ | Focused and unfocused tests above. |
| `Cmd+Shift+Z` works | ✅ | Focused and unfocused tests above. |
| Configurable OBS hotkeys work | ✅ | `OBSDraw.Clear → Cmd+Shift+K` test above. |
| Plugin loads after restarting OBS | ✅ | Multiple restarts; loaded each time. |
| Tablet / Intuos Pro pen input | ⚠️ | Code path implemented: `QTabletEvent` press/move/release handled in `DrawInputFilter`, pressure stored, pen eraser end maps to Eraser tool; synthetic mouse events verified end-to-end. No physical Intuos Pro hardware available in this environment. |
| Clean build from source | ✅ | `./scripts/fetch-deps.sh` dependencies present; `./scripts/install.sh` builds, packages, and signs; `cmake --build build` reproducible. |
