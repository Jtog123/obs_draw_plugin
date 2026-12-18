# Project Specification: OBS Draw

## 1. Project objective

Build a native OBS Studio plugin from scratch that adds a drawing dock to OBS.

The plugin should allow a user to draw directly over the OBS canvas while recording or streaming. Drawings must appear in the resulting recording or live output, not merely as UI overlays visible to the operator.

The primary motivation is to create a reliable alternative to OBS Draw Dock, particularly addressing its unreliable keyboard undo functionality on macOS.

**Primary goal:** Deliver a working, installable macOS plugin tonight.

Prioritize a reliable, minimal implementation over feature completeness.

Should also allow input from a intuous pro tablet and pen.

## 2. Target platform and technology

- Primary platform: macOS.
- OBS Studio: current stable version installed on the development machine.
- Language: C++.
- UI: Qt, following OBS plugin conventions.
- Integration: native OBS frontend plugin API.
- Rendering: OBS graphics/rendering APIs.
- Build system: CMake.
- Source control: Git.

The plugin should be structured so Windows and Linux support can be added later without rewriting the core drawing functionality.

Do not build a separate desktop application. This must be an actual OBS plugin that integrates into OBS.

## 3. Core functionality

### A. Drawing canvas

Provide a dock inside OBS that allows the user to draw directly over the OBS preview canvas.

Requirements:

- Freehand drawing using mouse input.
- Drawing must follow the OBS canvas coordinates, not the dock's own dimensions.
- Drawings must remain correctly positioned when the OBS window or canvas is resized.
- Drawings must appear in the recorded and streamed output.
- Drawing should not interfere with normal OBS operation when drawing mode is disabled.
- Support multiple independent strokes.

### B. Drawing tools

Implement the following tools:

1. **Pen**
   - Solid freehand stroke.
   - Adjustable line thickness.
   - Color selection.

2. **Highlighter**
   - Semi-transparent stroke.
   - Adjustable thickness.
   - Color selection.

3. **Eraser**
   - Remove portions of existing strokes.
   - Should behave like a conventional drawing application.

4. **Clear**
   - Remove all drawings from the canvas.
   - Require no confirmation dialog.

Keep the toolbar compact and visually consistent with OBS.

### C. Undo and redo

This is the most important feature.

Implement a proper undo/redo history for drawing operations.

Requirements:

- Undo the most recent completed drawing operation.
- Redo the most recently undone operation.
- Support multiple consecutive undo and redo operations.
- Maintain correct history when new strokes are added after undo.
- Clearing the canvas should be undoable.
- Erasing should be undoable.
- Avoid losing history unexpectedly.

**Keyboard shortcuts must work reliably on macOS.**

Default shortcuts:

| Action | Shortcut |
|---|---|
| Undo | Cmd + Z |
| Redo | Cmd + Shift + Z |
| Clear | Configurable |

Additional requirements:

- Register shortcuts through OBS's hotkey system where appropriate.
- Provide a reliable keyboard event handling mechanism for the drawing dock.
- Ensure shortcuts work when the drawing dock is not focused, provided OBS is the active application.
- Avoid relying exclusively on Qt widget focus to detect keyboard shortcuts.
- Prevent shortcuts from being swallowed by OBS, macOS, or another dock.
- Allow users to configure shortcuts through OBS settings.
- Display the currently assigned shortcuts in the toolbar or tooltips.

Test both Cmd+Z and the OBS-configured hotkey behavior on macOS.

Do not consider undo complete until it has been tested with the dock both focused and unfocused.

## 4. User interface

Create a compact OBS dock with:

- Pen tool.
- Highlighter tool.
- Eraser tool.
- Color picker.
- Stroke thickness control.
- Undo.
- Redo.
- Clear.
- Drawing mode toggle.

The interface should be simple and functional.

Avoid unnecessary animations, elaborate styling, or complex configuration screens.

The user should be able to begin drawing immediately after opening the dock.

## 5. Drawing architecture

Separate the implementation into three logical components:

### Drawing engine

Responsible for:

- Capturing mouse input.
- Converting screen/dock coordinates into OBS canvas coordinates.
- Maintaining stroke data.
- Managing stroke colors, thickness, and opacity.
- Supporting erasing.
- Managing undo/redo history.

### Rendering engine

Responsible for:

- Rendering strokes over the OBS canvas.
- Ensuring drawings appear in recordings and streams.
- Maintaining correct scaling and positioning.
- Handling canvas resizing.
- Avoiding unnecessary rendering overhead.

Use OBS-supported rendering mechanisms. Do not assume that drawing directly onto the preview widget will automatically make the drawing part of the recorded output.

### OBS integration

Responsible for:

- Registering the dock.
- Integrating with OBS's frontend.
- Registering configurable hotkeys.
- Managing plugin settings.
- Enabling and disabling drawing mode.
- Cleaning up resources when OBS closes.

Keep these components separated so that problems can be isolated quickly.

## 6. Data model and history

Represent each completed stroke as a collection of points and drawing properties.

A stroke should contain:

- Point coordinates.
- Color.
- Thickness.
- Opacity.
- Tool type.
- Any additional rendering properties required.

Use an operation-based undo/redo history.

The history must support:

- Adding strokes.
- Erasing strokes or stroke segments.
- Clearing the canvas.

Prefer a simple, reliable implementation over a sophisticated history system.

Do not persist drawing history across OBS restarts for the initial release.

## 7. Performance requirements

- Drawing should feel responsive.
- No noticeable lag while drawing.
- No significant impact on OBS recording or streaming performance.
- Avoid unnecessary allocations during mouse movement.
- Do not block the OBS rendering thread with expensive operations.
- Handle high-resolution OBS canvases.

## 8. Testing requirements

The project is not complete simply because it compiles.

The following tests must pass:

### Drawing
- Draw several strokes.
- Change colors and thickness.
- Resize the OBS window.
- Confirm strokes remain correctly positioned.
- Confirm drawings appear in an actual recording.

### Undo/redo
- Draw five strokes.
- Undo five times.
- Redo five times.
- Undo twice, draw a new stroke, and confirm redo history is discarded.
- Erase part of a drawing and undo the erasure.
- Clear the canvas and undo the clear.
- Repeat keyboard tests with the dock focused and unfocused.

### OBS integration
- Open and close the dock.
- Toggle drawing mode.
- Switch scenes.
- Start and stop recording.
- Start and stop streaming if practical.
- Close OBS without crashes or resource leaks.

### macOS
- Confirm Cmd+Z works.
- Confirm Cmd+Shift+Z works.
- Confirm configurable OBS hotkeys work.
- Confirm the plugin loads after restarting OBS.

## 9. Deliverables

The agents must produce:

1. Complete C++ source code.
2. CMake build configuration.
3. A working macOS plugin binary.
4. An installable macOS package or clearly documented installation instructions.
5. README with build and installation instructions.
6. Documentation explaining how keyboard shortcuts are registered.
7. A test checklist showing which requirements have been verified.

The source code must remain in a clean, understandable project structure.

## 10. Development strategy

Work in the following order.

**Phase 1 — OBS integration**
- Create the plugin skeleton.
- Register a native OBS dock.
- Confirm the plugin loads in OBS.
- Confirm the dock can be opened and closed.

**Phase 2 — Drawing**
- Implement mouse input.
- Implement coordinate conversion.
- Render strokes onto the actual OBS output.
- Verify with a short recording.

**Phase 3 — Undo/redo**
- Implement operation history.
- Implement toolbar undo/redo.
- Implement Cmd+Z and Cmd+Shift+Z.
- Test keyboard behavior with different focus states.

**Phase 4 — Remaining tools**
- Add highlighter.
- Add eraser.
- Add color selection.
- Add thickness adjustment.
- Add clear.

**Phase 5 — Packaging**
- Build the macOS plugin.
- Install it into OBS.
- Test a clean OBS restart.
- Produce installation documentation.

## 11. Scope restrictions

Do not implement these features tonight:

- Cloud synchronization.
- Drawing persistence across sessions.
- Multiple users or collaboration.
- Image import.
- Text annotations.
- Complex shape tools.
- Animation.
- Advanced brush engines.
- Windows/Linux installers.
- A standalone drawing application.

These features can be considered later.

## 12. Definition of done

The project is complete when:

1. OBS loads the plugin successfully on macOS.
2. The user can draw over the OBS canvas.
3. Drawings appear in recordings and streams.
4. Undo and redo work reliably using keyboard shortcuts.
5. Eraser and clear work correctly.
6. The plugin survives OBS restarts.
7. The project can be rebuilt from source using the documented instructions.

**Priority:** A working drawing tool with dependable undo/redo is more valuable than a feature-rich plugin with unreliable keyboard handling.

Build the smallest reliable version first. Do not spend the evening polishing features that are not necessary to demonstrate the core workflow.