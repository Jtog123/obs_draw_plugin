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

## Feature update — highlighter/eraser usability, presets, arrow, per-tool settings

Follow-up changes after first-round feedback from testing in OBS:

- Highlighter now uses a 16 px yellow default at 50% opacity (was 4 px red at 35%).
- Eraser now uses a 24 px default diameter (radius 12 canvas px; was radius 2) and has no color control.
- Quick size preset row (2 / 4 / 8 / 16 / 24 / 40 px) plus exact spin box; each tool remembers its own size/color.
- Arrow tool added for pointing at claims/prices/text in ads and websites.
- Size-accurate cursor ring over the preview for pen/highlighter/arrow/eraser.
- Tool sizes/colors persist per OBS profile in `[OBSDraw]` of the profile config; drawing history still does not persist.

| Check | Result | Evidence |
|---|---|---|
| Highlighter tool usable out of the box | ✅ | Selected Highlighter: dock showed size 16, preset `16` checked, Color `#ffd600`. Recorded frame had yellow highlighter pixels with sample `rgb(125,105,1)` (≈50% of 255,214,0) and bbox matching logged canvas coords with 16 px thickness. |
| Eraser tool usable out of the box | ✅ | Selected Eraser: dock showed size 24, Color disabled (`Eraser does not use a color`). Single click on a pen stroke log: `press ... tool=eraser`, `release -> committed (strokes=3 ...)`; recorded frame gap `x=287..312` (~25 px); `Cmd+Z` restored the original stroke (`strokes=2`). |
| Quick pen size presets | ✅ | With Highlighter active clicked preset `8` → spin `8`, preset `8` checked. Switched to Pen → spin showed Pen's own `4`; clicked preset `8` → Pen spin `8`. |
| Tool-specific defaults and colors | ✅ | Pen red 4, Highlighter yellow 16, Arrow red 4, Eraser 24; switching tools updates dock size/color and cursor state. |
| Arrow tool rendering | ✅ | Dragged arrow from logged canvas `(74.1,332.3)` to `(523.2,399.7)`: log `tool=arrow`, committed. Recorded frame bbox `(74,330)–(521,404)`, shaft span 4 px at x=150/300, arrow-head span up to 16 px at base x=508. `Cmd+Z` removed the arrow. |
| Arrow single click ignored | ✅ | Unit test `testArrowTool`: `beginStroke(Arrow)` + `endStroke()` returns false and adds no stroke. |
| Erasing an arrow removes whole arrow | ✅ | Unit test `testArrowTool`: erasing midpoint of arrow removes it; distant eraser leaves it intact. |
| Tool settings persist across OBS restart | ✅ | Changed Pen size to 8; profile config saved `[OBSDraw] PenSize=8 HighlighterSize=8 ArrowSize=4 EraserSize=24` with colors. Restarted OBS and reopened dock: Pen size showed `8` with preset `8` checked. Clean restart/exit logged `Number of memory leaks: 0`. Test settings/scene artifacts were removed afterward. |
| Size-accurate cursor ring | ⚠️ | Implemented in `DrawInputFilter::updateCursorForPosition` with per-tool diameter/color/eraser ring; synthetic mouse moves over the preview exercised the code with no crashes. Ring pixels were not captured because this environment lacks macOS screen-recording permission for `screencapture`. |
| Dock controls visible at compact width | ✅ | Final dock is 333×135 (3 rows). Accessibility dump confirmed all controls visible: Pen, Highlighter, Arrow, Eraser, Color, Size label, presets 2/4/8/16/24/40, spin box, Undo/Redo/Clear, Draw: On. |
| Toolbar clicks work when the floating dock overlaps the OBS preview | ✅ | Reproduced the feedback: moved the floating dock to `(600,300)` over the preview widget (focused window `OBS Draw`). Clicked Highlighter (AX values changed `0,1,0,0`, spin 16, no canvas `press` log or stroke), Arrow, Eraser (spin 24), preset `8` (spin and checked state changed to 8), and Color (system Colors dialog opened; Escape closed). Clicked Pen and dragged at `(500,200)→(700,250)` outside the dock: stroke logged and committed, then `Cmd+Z` undid it. Root cause: the app-wide input filter was swallowing clicks whose global position fell inside the preview widget even when the click targeted the floating dock; `DrawInputFilter::isDockEvent` now lets dock-window events through. |
| Old Exeldro Draw plugin removed | ✅ | `draw-dock.plugin` / `draw-dock.disabled`, its dSYM, and `plugin_config/draw-dock` deleted from the OBS user directory; `Docks` menu now lists only `OBS Draw`; startup log has no `draw-dock` module. |
| Drawing mode starts off; OBS preview editing not intercepted | ✅ | Fresh launch: dock shows `Draw: Off`; drag over preview produced 0 `press` logs and no overlay source. Clicking `Draw: Off` switched to `Draw: On`; subsequent drag created one stroke/overlay. |
| Hiding/closing dock turns drawing mode off | ✅ | With `Draw: On`, hid dock via Docks menu; window hidden, OBS stayed alive; reopened dock and it showed `Draw: Off`; drag over preview produced 0 strokes. Verified via `DrawDock::event` Show/Hide callback. |
| Deleting `OBS Draw Overlay` does not pop back | ✅ | With a stroke present, selected `OBS Draw Overlay` in Sources and confirmed OBS removal prompt (`Yes`). Log: `User Removed source 'OBS Draw Overlay' from scene 'Scene'`, then `source 'OBS Draw Overlay' destroyed`; no re-add after waiting. Next explicit preview drag re-added the overlay and committed a new stroke, as intended. |
| Crash fix: cursor reset recursion | ✅ | Previous build crashed (SIGSEGV, stack overflow) when hiding dock/drawing mode off: `resetCursor() → QWidget::setCursor() → QEvent::CursorChange → eventFilter → resetCursor()`. Fixed by clearing cursor state before calling `setCursor`; hide/reopen/quit smoke test now survives with no new crash report. (OBS reported 1 outstanding allocation on exit in sessions containing the macOS Screen Capture source; previously our plugin-only sessions reported 0.) |
| Clear keeps the overlay layer | ✅ | Drew one stroke, clicked Clear (`clear -> done (strokes=0 undo=2 redo=0)`); Sources list still showed `OBS Draw Overlay`; no `User Removed source` log; recording/source stayed in scene. |
| Undo/redo keeps the overlay layer | ✅ | `Cmd+Z` restored the stroke (`undo -> done (strokes=1 undo=1 redo=1)`), layer remained in Sources; Clear again kept the empty layer in scene. |
| Empty overlay layer persists across OBS restart | ✅ | Quit OBS with cleared canvas: scene JSON saved `OBS Draw Overlay` source + locked top scene item. Relaunched: log shows single restored `OBS Draw Overlay` (no duplicate), Sources list shows `OBS Draw Overlay` at top with macOS Screen Capture and Video Capture Device preserved; clean exit `Number of memory leaks: 0`. |
| draw-input review: only preview-targeted events draw | ✅ | Added `DrawInputFilter::isPreviewEventTarget` so presses are only treated as drawing when the event target belongs to the preview widget (previously any OBS window overlapping preview coordinates could be intercepted, e.g. a floating dialog). Verified with `Draw: On`: opened OBS Settings over the preview, clicked at `(600,300)` inside both Settings and the preview widget rect — no `press` log/stroke; preview drag still drew normally; clean exit `Number of memory leaks: 0`. |
| draw-input review: tablet takeover + cleanup | ✅ | Tablet press/move now takes over an in-progress synthesized-mouse stroke; removed obsolete `mapGlobalToCanvas` wrapper, unused `QKeyEvent` include, unused `wasTablet`, duplicate `computeMapping` call in debug logging; build passes with `-Wall -Wextra`. |
