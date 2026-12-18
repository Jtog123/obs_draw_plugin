# Keyboard shortcuts

## Defaults

| Action | Default shortcut |
|---|---|
| Undo | `Cmd + Z` |
| Redo | `Cmd + Shift + Z` |
| Clear | Unassigned (configure in OBS Settings) |

The dock tooltips display the currently assigned shortcut for Undo, Redo, and Clear, e.g. `Undo (⌘Z)`, `Redo (⇧⌘Z)`, `Clear (Unassigned)`.

## How shortcuts are registered

1. **OBS frontend hotkeys.** At module load (`obs_module_load`), `DrawController::registerHotkeys()` registers three frontend hotkeys through `obs_hotkey_register_frontend`:
   - `OBSDraw.Undo` — "OBS Draw: Undo"
   - `OBSDraw.Redo` — "OBS Draw: Redo"
   - `OBSDraw.Clear` — "OBS Draw: Clear"

   Because they are `OBS_HOTKEY_REGISTERER_FRONTEND` hotkeys, OBS automatically lists them on **Settings → Hotkeys** under the "OBS Draw" entries, where the user can assign, change, or clear bindings. OBS saves changed frontend hotkeys into the active profile config under `[Hotkeys]` keyed by hotkey name.

2. **Default bindings and persistence.** Immediately after registration, `applyDefaultHotkeys()` calls `obs_hotkey_load_bindings` to install the Cmd+Z / Cmd+Shift+Z defaults (`INTERACT_COMMAND_KEY` on macOS, `INTERACT_CONTROL_KEY` elsewhere). On `OBS_FRONTEND_EVENT_FINISHED_LOADING` and `OBS_FRONTEND_EVENT_PROFILE_CHANGED`, `loadHotkeyConfig(true)` reads the profile config (`obs_frontend_get_profile_config()`, section `Hotkeys`, key `OBSDraw.*`). If a saved JSON entry exists, its `bindings` array is applied with `obs_hotkey_load` (an explicitly empty array clears the binding); if no entry exists, defaults are re-applied. Clear has no default binding.

3. **App-wide keyboard filter.** `DrawController` is installed as an event filter on `QApplication` (`qApp->installEventFilter(this)`). It intercepts `QEvent::KeyPress` / `QEvent::KeyRelease` for every widget in OBS, independent of dock or widget focus:
   - It reads the current bindings from libobs via `obs_hotkey_save` (cached and refreshed on a 500 ms timer and when stale) and matches Qt key events against them.
   - The Qt key is converted to an OBS key with `obs_key_from_virtual_key(event->nativeVirtualKey())` on macOS (the same call OBS uses in `OBSApp.cpp`), with a fallback Qt-key table. Modifiers are translated exactly like OBS's `TranslateQtKeyboardEventModifiers` (on macOS `Qt::ControlModifier` is Command and `Qt::MetaModifier` is Control).
   - When a key press matches a binding, the event is consumed (returning `true`) and the action is performed directly; matching key releases are also consumed. Auto-repeat is ignored.

4. **No double-triggering.** Because the application filter consumes the key event before it reaches OBS's main-window shortcut filter, OBS's registered hotkey callback does not also fire for the same press. If a key event reaches OBS's own hotkey path instead (for example a binding the cache has not yet seen), the registered OBS callback dispatches to the same controller on the GUI thread. A per-action 30 ms debounce in `performHotkeyAction` makes a double delivery harmless.

5. **Focus edge cases.** The app-wide filter is intentionally skipped when focus is inside a text-entry widget outside the dock (QLineEdit, QTextEdit, QPlainTextEdit, QAbstractSpinBox, editable QComboBox) or when a modal OBS dialog is active, so Cmd+Z keeps its standard text-editing meaning there. Widgets inside the drawing dock always route shortcuts to the drawing history. Closing/hiding the dock does not remove the filter or destroy the engine, so shortcuts continue to work while OBS is the active application.

6. **Toolbar display.** `refreshHotkeyCache()` builds display strings with `obs_key_combination_to_str` and `DrawController::refreshDock()` pushes them into the dock tooltips. Binding changes made in OBS Settings are picked up by the periodic refresh without restarting OBS.

## Verification summary

- `Cmd+Z` and `Cmd+Shift+Z` tested with the OBS Draw dock focused (title bar clicked) — single undo/redo per press.
- Same shortcuts tested with an OBS main-window widget focused and with the OBS Draw dock hidden via the Docks menu — undo/redo still work.
- OBS **Settings → Hotkeys** lists "OBS Draw: Undo", "OBS Draw: Redo", and "OBS Draw: Clear".
- A custom `OBSDraw.Clear` binding saved in the profile config (`Cmd+Shift+K`) was loaded on restart, shown in the Clear tooltip as `Clear canvas (⇧⌘K)`, cleared the canvas on press, and Undo restored it.
