#include "draw-controller.hpp"

#include "draw-dock.hpp"
#include "draw-input.hpp"
#include "draw-render.hpp"

#include <obs-module.h>
#include <callback/calldata.h>
#include <util/config-file.h>
#include <util/dstr.h>
#include <graphics/vec2.h>

#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDockWidget>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMainWindow>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QStringList>
#include <QTextEdit>
#include <QTimer>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace obsdraw {

namespace {

constexpr const char *kDockId = "obs-draw-dock";
constexpr const char *kDockTitle = "OBS Draw";
constexpr const char *kSourceId = "obs-draw-source";
constexpr const char *kSourceName = "OBS Draw Overlay";

DrawController *g_activeController = nullptr;

const char *kHotkeyConfigSection = "Hotkeys";

QString comboToDisplay(obs_key_combination_t combo)
{
	struct dstr str = {};
	obs_key_combination_to_str(combo, &str);
	QString result = QString::fromUtf8(str.array ? str.array : "");
	dstr_free(&str);
	return result;
}

QString bindingsToDisplay(const std::vector<obs_key_combination_t> &bindings)
{
	QStringList parts;
	for (const obs_key_combination_t &combo : bindings) {
		QString text = comboToDisplay(combo).trimmed();
		if (!text.isEmpty())
			parts << text;
	}
	return parts.join(QStringLiteral(", "));
}

uint32_t translateQtModifiers(Qt::KeyboardModifiers mods)
{
	uint32_t obsModifiers = INTERACT_NONE;
	if (mods.testFlag(Qt::ShiftModifier))
		obsModifiers |= INTERACT_SHIFT_KEY;
	if (mods.testFlag(Qt::AltModifier))
		obsModifiers |= INTERACT_ALT_KEY;
#ifdef __APPLE__
	/* Qt on macOS: ControlModifier is the Command key, MetaModifier is the
	 * Control key. Same mapping OBS uses in qt-wrappers.cpp. */
	if (mods.testFlag(Qt::ControlModifier))
		obsModifiers |= INTERACT_COMMAND_KEY;
	if (mods.testFlag(Qt::MetaModifier))
		obsModifiers |= INTERACT_CONTROL_KEY;
#else
	if (mods.testFlag(Qt::ControlModifier))
		obsModifiers |= INTERACT_CONTROL_KEY;
	if (mods.testFlag(Qt::MetaModifier))
		obsModifiers |= INTERACT_COMMAND_KEY;
#endif
	return obsModifiers;
}

obs_key_t obsKeyFromQtKey(int key)
{
	switch (key) {
	case Qt::Key_Space:
		return OBS_KEY_SPACE;
	case Qt::Key_Return:
	case Qt::Key_Enter:
		return OBS_KEY_RETURN;
	case Qt::Key_Escape:
		return OBS_KEY_ESCAPE;
	case Qt::Key_Tab:
		return OBS_KEY_TAB;
	case Qt::Key_Backspace:
		return OBS_KEY_BACKSPACE;
	case Qt::Key_Delete:
		return OBS_KEY_DELETE;
	case Qt::Key_Insert:
		return OBS_KEY_INSERT;
	case Qt::Key_Home:
		return OBS_KEY_HOME;
	case Qt::Key_End:
		return OBS_KEY_END;
	case Qt::Key_PageUp:
		return OBS_KEY_PAGEUP;
	case Qt::Key_PageDown:
		return OBS_KEY_PAGEDOWN;
	case Qt::Key_Left:
		return OBS_KEY_LEFT;
	case Qt::Key_Right:
		return OBS_KEY_RIGHT;
	case Qt::Key_Up:
		return OBS_KEY_UP;
	case Qt::Key_Down:
		return OBS_KEY_DOWN;
	case Qt::Key_Minus:
		return OBS_KEY_MINUS;
	case Qt::Key_Equal:
		return OBS_KEY_EQUAL;
	case Qt::Key_Comma:
		return OBS_KEY_COMMA;
	case Qt::Key_Period:
		return OBS_KEY_PERIOD;
	case Qt::Key_Slash:
		return OBS_KEY_SLASH;
	case Qt::Key_Backslash:
		return OBS_KEY_BACKSLASH;
	case Qt::Key_Semicolon:
		return OBS_KEY_SEMICOLON;
	case Qt::Key_Apostrophe:
		return OBS_KEY_APOSTROPHE;
	case Qt::Key_BracketLeft:
		return OBS_KEY_BRACKETLEFT;
	case Qt::Key_BracketRight:
		return OBS_KEY_BRACKETRIGHT;
	case Qt::Key_QuoteLeft:
		return OBS_KEY_QUOTELEFT;
	default:
		break;
	}

	if (key >= Qt::Key_A && key <= Qt::Key_Z) {
		static const obs_key_t letters[26] = {
			OBS_KEY_A, OBS_KEY_B, OBS_KEY_C, OBS_KEY_D, OBS_KEY_E, OBS_KEY_F, OBS_KEY_G,
			OBS_KEY_H, OBS_KEY_I, OBS_KEY_J, OBS_KEY_K, OBS_KEY_L, OBS_KEY_M, OBS_KEY_N,
			OBS_KEY_O, OBS_KEY_P, OBS_KEY_Q, OBS_KEY_R, OBS_KEY_S, OBS_KEY_T, OBS_KEY_U,
			OBS_KEY_V, OBS_KEY_W, OBS_KEY_X, OBS_KEY_Y, OBS_KEY_Z,
		};
		return letters[key - Qt::Key_A];
	}
	if (key >= Qt::Key_0 && key <= Qt::Key_9) {
		static const obs_key_t digits[10] = {OBS_KEY_0, OBS_KEY_1, OBS_KEY_2, OBS_KEY_3, OBS_KEY_4,
						     OBS_KEY_5, OBS_KEY_6, OBS_KEY_7, OBS_KEY_8, OBS_KEY_9};
		return digits[key - Qt::Key_0];
	}
	if (key >= Qt::Key_F1 && key <= Qt::Key_F24) {
		static const obs_key_t functionKeys[24] = {
			OBS_KEY_F1,  OBS_KEY_F2,  OBS_KEY_F3,  OBS_KEY_F4,  OBS_KEY_F5,  OBS_KEY_F6,
			OBS_KEY_F7,  OBS_KEY_F8,  OBS_KEY_F9,  OBS_KEY_F10, OBS_KEY_F11, OBS_KEY_F12,
			OBS_KEY_F13, OBS_KEY_F14, OBS_KEY_F15, OBS_KEY_F16, OBS_KEY_F17, OBS_KEY_F18,
			OBS_KEY_F19, OBS_KEY_F20, OBS_KEY_F21, OBS_KEY_F22, OBS_KEY_F23, OBS_KEY_F24,
		};
		return functionKeys[key - Qt::Key_F1];
	}
	return OBS_KEY_NONE;
}

obs_key_t obsKeyFromKeyEvent(QKeyEvent *event)
{
#ifdef __APPLE__
	int nativeKey = event->nativeVirtualKey();
	if (nativeKey > 0) {
		obs_key_t key = obs_key_from_virtual_key(nativeKey);
		if (key != OBS_KEY_NONE)
			return key;
	}
#endif
	return obsKeyFromQtKey(event->key());
}

struct SceneItemSearch {
	obs_source_t *source = nullptr;
	bool found = false;
	std::vector<obs_sceneitem_t *> items;
};

bool searchOverlayItemCallback(obs_scene_t *, obs_sceneitem_t *item, void *param)
{
	auto *search = static_cast<SceneItemSearch *>(param);
	obs_source_t *itemSource = obs_sceneitem_get_source(item);
	const char *id = itemSource ? obs_source_get_id(itemSource) : nullptr;
	if (!id || std::strcmp(id, kSourceId) != 0)
		return true;

	obs_sceneitem_addref(item);
	search->items.push_back(item);
	if (itemSource == search->source)
		search->found = true;
	return true;
}

struct SourceSearch {
	obs_source_t *preferredName = nullptr;
	obs_source_t *first = nullptr;
};

bool collectOverlaySourceCallback(obs_scene_t *, obs_sceneitem_t *item, void *param)
{
	auto *search = static_cast<SourceSearch *>(param);
	obs_source_t *itemSource = obs_sceneitem_get_source(item);
	const char *id = itemSource ? obs_source_get_id(itemSource) : nullptr;
	if (!id || std::strcmp(id, kSourceId) != 0)
		return true;

	if (!search->first)
		search->first = obs_source_get_ref(itemSource);
	const char *name = obs_source_get_name(itemSource);
	if (name && std::strcmp(name, kSourceName) == 0 && !search->preferredName)
		search->preferredName = obs_source_get_ref(itemSource);
	return true;
}

void configureOverlayItem(obs_sceneitem_t *item)
{
	struct vec2 pos;
	vec2_set(&pos, 0.0f, 0.0f);
	obs_sceneitem_set_pos(item, &pos);

	struct vec2 scale;
	vec2_set(&scale, 1.0f, 1.0f);
	obs_sceneitem_set_scale(item, &scale);

	obs_sceneitem_set_rot(item, 0.0f);
	obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_NONE);
	obs_sceneitem_set_locked(item, true);
	obs_sceneitem_set_visible(item, true);
	obs_sceneitem_set_order(item, OBS_ORDER_MOVE_TOP);
}

} // namespace

DrawController::DrawController()
{
	engine_ = std::make_shared<DrawingEngine>();
	setRenderEngine(engine_);
	g_activeController = this;

	hotkeys_[0].name = "OBSDraw.Undo";
	hotkeys_[0].description = "OBS Draw: Undo";
	hotkeys_[0].action = HistoryAction::Undo;
	hotkeys_[1].name = "OBSDraw.Redo";
	hotkeys_[1].description = "OBS Draw: Redo";
	hotkeys_[1].action = HistoryAction::Redo;
	hotkeys_[2].name = "OBSDraw.Clear";
	hotkeys_[2].description = "OBS Draw: Clear";
	hotkeys_[2].action = HistoryAction::Clear;

	for (auto &time : lastHotkeyAction_)
		time = std::chrono::steady_clock::time_point{};

	hotkeyTimer_ = new QTimer(this);
	hotkeyTimer_->setInterval(500);
	QObject::connect(hotkeyTimer_, &QTimer::timeout, this, [this]() {
		if (refreshHotkeyCache())
			refreshDock();
	});
}

DrawController::~DrawController()
{
	if (g_activeController == this)
		g_activeController = nullptr;
}

void DrawController::registerHotkeys()
{
	for (HotkeySlot &slot : hotkeys_) {
		if (slot.id != OBS_INVALID_HOTKEY_ID)
			continue;
		slot.id = obs_hotkey_register_frontend(
			slot.name, slot.description,
			[](void *data, obs_hotkey_id id, obs_hotkey_t *, bool pressed) {
				if (!pressed)
					return;
				static_cast<DrawController *>(data)->onHotkeyTriggered(id);
			},
			this);
	}
}

void DrawController::applyDefaultForSlot(HotkeySlot &slot)
{
	if (slot.id == OBS_INVALID_HOTKEY_ID)
		return;

#ifdef __APPLE__
	uint32_t command = INTERACT_COMMAND_KEY;
#else
	uint32_t command = INTERACT_CONTROL_KEY;
#endif

	if (slot.action == HistoryAction::Undo) {
		obs_key_combination_t combo{command, OBS_KEY_Z};
		obs_hotkey_load_bindings(slot.id, &combo, 1);
	} else if (slot.action == HistoryAction::Redo) {
		obs_key_combination_t combo{command | INTERACT_SHIFT_KEY, OBS_KEY_Z};
		obs_hotkey_load_bindings(slot.id, &combo, 1);
	} else {
		/* Clear has no default binding; it is configured in OBS Settings. */
		obs_hotkey_load_bindings(slot.id, nullptr, 0);
	}
}

void DrawController::applyDefaultHotkeys()
{
	for (HotkeySlot &slot : hotkeys_)
		applyDefaultForSlot(slot);
}

void DrawController::loadHotkeyConfig(bool fallbackDefaults)
{
	config_t *config = obs_frontend_get_profile_config();

	for (HotkeySlot &slot : hotkeys_) {
		if (slot.id == OBS_INVALID_HOTKEY_ID)
			continue;

		bool loaded = false;
		if (config) {
			const char *json = config_get_string(config, kHotkeyConfigSection, slot.name);
			if (json) {
				obs_data_t *data = obs_data_create_from_json(json);
				if (data) {
					obs_data_array_t *bindings = obs_data_get_array(data, "bindings");
					if (bindings) {
						obs_hotkey_load(slot.id, bindings);
						obs_data_array_release(bindings);
						loaded = true;
					}
					obs_data_release(data);
				}
			}
		}

		if (!loaded && fallbackDefaults)
			applyDefaultForSlot(slot);
	}
}

bool DrawController::refreshHotkeyCache()
{
	bool changed = false;
	for (HotkeySlot &slot : hotkeys_) {
		std::vector<obs_key_combination_t> bindings;
		if (slot.id != OBS_INVALID_HOTKEY_ID) {
			obs_data_array_t *array = obs_hotkey_save(slot.id);
			if (array) {
				size_t count = obs_data_array_count(array);
				for (size_t i = 0; i < count; ++i) {
					obs_data_t *item = obs_data_array_item(array, i);
					if (!item)
						continue;
					obs_key_combination_t combo = {};
					combo.key = obs_key_from_name(obs_data_get_string(item, "key"));
					if (obs_data_get_bool(item, "shift"))
						combo.modifiers |= INTERACT_SHIFT_KEY;
					if (obs_data_get_bool(item, "control"))
						combo.modifiers |= INTERACT_CONTROL_KEY;
					if (obs_data_get_bool(item, "alt"))
						combo.modifiers |= INTERACT_ALT_KEY;
					if (obs_data_get_bool(item, "command"))
						combo.modifiers |= INTERACT_COMMAND_KEY;
					if (combo.key != OBS_KEY_NONE || combo.modifiers != 0)
						bindings.push_back(combo);
					obs_data_release(item);
				}
				obs_data_array_release(array);
			}
		}

		QString display = bindingsToDisplay(bindings);
		bool sameBindings = bindings.size() == slot.bindings.size();
		if (sameBindings) {
			for (size_t i = 0; i < bindings.size(); ++i) {
				if (bindings[i].key != slot.bindings[i].key ||
				    bindings[i].modifiers != slot.bindings[i].modifiers) {
					sameBindings = false;
					break;
				}
			}
		}

		if (!sameBindings || display != slot.display) {
			slot.bindings = std::move(bindings);
			slot.display = display;
			changed = true;
		}
	}
	return changed;
}

void DrawController::onFrontendReady()
{
	if (frontendReady_)
		return;
	frontendReady_ = true;

	auto *mainWindow = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	mainWindow_ = mainWindow;

	loadToolSettings();
	adoptRestoredOverlay();

	if (mainWindow_) {
		inputFilter_ = new DrawInputFilter(mainWindow_, this);
		if (qApp)
			qApp->installEventFilter(inputFilter_);
	}

	DrawDock::Callbacks callbacks;
	callbacks.setTool = [this](Tool tool) {
		tool_ = tool;
		refreshDock();
		if (inputFilter_)
			inputFilter_->refreshCursor();
	};
	callbacks.setColor = [this](const QColor &color) {
		if (color.isValid()) {
			colorForTool(tool_) = color;
			saveToolSettings();
		}
		refreshDock();
		if (inputFilter_)
			inputFilter_->refreshCursor();
	};
	callbacks.setThickness = [this](int value) {
		thicknessForTool(tool_) = std::max(1, std::min(value, 100));
		saveToolSettings();
		refreshDock();
		if (inputFilter_)
			inputFilter_->refreshCursor();
	};
	callbacks.setDrawingMode = [this](bool enabled) { setDrawingMode(enabled); };
	callbacks.undo = [this]() { performAction(HistoryAction::Undo); };
	callbacks.redo = [this]() { performAction(HistoryAction::Redo); };
	callbacks.clear = [this]() { performAction(HistoryAction::Clear); };
	callbacks.visibilityChanged = [this](bool visible) {
		if (!visible && drawingMode_ && !shuttingDown_)
			setDrawingMode(false);
	};

	dock_ = new DrawDock(callbacks);
	if (obs_frontend_add_dock_by_id(kDockId, kDockTitle, static_cast<void *>(dock_.data()))) {
		dockAdded_ = true;
		if (inputFilter_)
			inputFilter_->setDockWidget(dock_.data());
	} else {
		blog(LOG_WARNING, "[obs-draw] failed to register dock");
		delete dock_.data();
		dock_ = nullptr;
	}

	if (qApp)
		qApp->installEventFilter(this);

	loadHotkeyConfig(true);
	refreshHotkeyCache();
	if (hotkeyTimer_)
		hotkeyTimer_->start();

	refreshDock();
}

void DrawController::adoptRestoredOverlay()
{
	/* The overlay layer is a persistent scene layer. If OBS restored it
	 * from the saved scene collection, adopt that source and keep the layer
	 * in place (drawing content itself is still not persisted). */
	const bool previousSuppress = suppressSceneSignals_;
	suppressSceneSignals_ = true;

	obs_frontend_source_list scenes = {};
	obs_frontend_get_scenes(&scenes);
	SourceSearch search;
	for (size_t i = 0; i < scenes.sources.num; ++i) {
		obs_source_t *sceneSource = scenes.sources.array[i];
		trackSceneSignal(sceneSource);
		obs_scene_t *scene = obs_scene_from_source(sceneSource);
		if (scene)
			obs_scene_enum_items(scene, collectOverlaySourceCallback, &search);
	}
	obs_frontend_source_list_free(&scenes);
	suppressSceneSignals_ = previousSuppress;

	if (search.preferredName || search.first) {
		source_ = search.preferredName ? search.preferredName : search.first;
		obs_source_t *other = search.preferredName ? search.first : search.preferredName;
		if (other)
			obs_source_release(other);
	}

	if (source_)
		syncSourceToScenes(false);
}

void DrawController::createSource()
{
	if (source_)
		return;

	/* OBS may have restored our overlay source from a saved scene collection.
	 * Reuse that instance instead of creating a second source with the same
	 * name. */
	obs_frontend_source_list scenes = {};
	obs_frontend_get_scenes(&scenes);
	SourceSearch search;
	for (size_t i = 0; i < scenes.sources.num; ++i) {
		obs_scene_t *scene = obs_scene_from_source(scenes.sources.array[i]);
		if (scene)
			obs_scene_enum_items(scene, collectOverlaySourceCallback, &search);
	}
	obs_frontend_source_list_free(&scenes);

	if (search.preferredName || search.first) {
		source_ = search.preferredName ? search.preferredName : search.first;
		obs_source_t *other = search.preferredName ? search.first : search.preferredName;
		if (other)
			obs_source_release(other);
	} else {
		source_ = obs_source_create(kSourceId, kSourceName, nullptr, nullptr);
	}

	if (!source_)
		blog(LOG_ERROR, "[obs-draw] failed to create overlay source");
}

void DrawController::syncSourceToScenes(bool forceRemove)
{
	/* Once created/adopted, the overlay layer stays in the scene across
	 * clear and undo. It is only removed if the user deletes the source
	 * (overlaySuppressed_) or during shutdown (forceRemove). */
	const bool need = !forceRemove && !overlaySuppressed_ &&
			  (source_ != nullptr || engine_->hasContent() || gestureActive_);

	if (need && !source_)
		createSource();
	if (!source_)
		return;

	const bool previousSuppress = suppressSceneSignals_;
	suppressSceneSignals_ = true;

	obs_frontend_source_list scenes = {};
	obs_frontend_get_scenes(&scenes);

	for (size_t i = 0; i < scenes.sources.num; ++i) {
		obs_source_t *sceneSource = scenes.sources.array[i];
		trackSceneSignal(sceneSource);
		obs_scene_t *scene = obs_scene_from_source(sceneSource);
		if (!scene)
			continue;

		SceneItemSearch search;
		search.source = source_;
		obs_scene_enum_items(scene, searchOverlayItemCallback, &search);

		bool haveOurItem = false;
		for (obs_sceneitem_t *item : search.items) {
			obs_source_t *itemSource = obs_sceneitem_get_source(item);
			const bool isOurs = itemSource == source_;
			bool remove = false;
			if (!need)
				remove = true;
			else if (!isOurs)
				remove = true; /* stale instance from another run */
			else if (haveOurItem)
				remove = true; /* duplicate item */

			if (remove) {
				obs_sceneitem_remove(item);
			} else {
				haveOurItem = true;
				configureOverlayItem(item);
			}
			obs_sceneitem_release(item);
		}

		if (need && !haveOurItem) {
			/* obs_scene_add returns an item owned by the scene; it
			 * must not be released here. */
			obs_sceneitem_t *item = obs_scene_add(scene, source_);
			if (item)
				configureOverlayItem(item);
		}
	}

	obs_frontend_source_list_free(&scenes);
	suppressSceneSignals_ = previousSuppress;

	/* Release the overlay source while there is nothing to render. This
	 * keeps scene collections free of our transient source when idle. */
	if (!need && source_) {
		obs_source_release(source_);
		source_ = nullptr;
	}
}

void DrawController::refreshDock()
{
	if (!dock_)
		return;

	DockState state;
	state.canUndo = engine_->canUndo();
	state.canRedo = engine_->canRedo();
	state.canClear = engine_->strokeCount() > 0;
	state.drawingMode = drawingMode_;
	state.tool = tool_;
	state.color = colorForTool(tool_);
	state.thickness = thicknessForTool(tool_);
	state.undoShortcut = hotkeys_[0].display;
	state.redoShortcut = hotkeys_[1].display;
	state.clearShortcut = hotkeys_[2].display;
	dock_->applyState(state);
}

void DrawController::notifyContentChanged()
{
	refreshDock();
	syncSourceToScenes(false);
}

void DrawController::setDrawingMode(bool enabled)
{
	if (drawingMode_ == enabled)
		return;

	drawingMode_ = enabled;
	if (!enabled) {
		if (engine_->inputActive()) {
			engine_->cancelInput();
			if (inputFilter_)
				inputFilter_->cancelActive();
		}
		gestureActive_ = false;
		if (inputFilter_)
			inputFilter_->resetCursor();
	} else if (inputFilter_) {
		inputFilter_->refreshCursor();
	}
	syncSourceToScenes(false);
	refreshDock();
}

void DrawController::trackSceneSignal(obs_source_t *sceneSource)
{
	if (!sceneSource)
		return;
	for (obs_weak_source_t *weak : trackedScenes_) {
		obs_source_t *existing = obs_weak_source_get_source(weak);
		bool same = existing == sceneSource;
		if (existing)
			obs_source_release(existing);
		if (same)
			return;
	}

	obs_weak_source_t *weak = obs_source_get_weak_source(sceneSource);
	if (!weak)
		return;
	signal_handler_t *handler = obs_source_get_signal_handler(sceneSource);
	if (handler)
		signal_handler_connect(handler, "item_remove", sceneItemRemoveCallback, this);
	trackedScenes_.push_back(weak);
}

void DrawController::clearSceneSignalConnections()
{
	for (obs_weak_source_t *weak : trackedScenes_) {
		obs_source_t *sceneSource = obs_weak_source_get_source(weak);
		if (sceneSource) {
			signal_handler_t *handler = obs_source_get_signal_handler(sceneSource);
			if (handler)
				signal_handler_disconnect(handler, "item_remove", sceneItemRemoveCallback, this);
			obs_source_release(sceneSource);
		}
		obs_weak_source_release(weak);
	}
	trackedScenes_.clear();
}

void DrawController::sceneItemRemoveCallback(void *data, calldata_t *calldata)
{
	auto *self = static_cast<DrawController *>(data);
	auto *item = static_cast<obs_sceneitem_t *>(calldata_ptr(calldata, "item"));
	self->onSceneItemRemoved(item);
}

void DrawController::onSceneItemRemoved(obs_sceneitem_t *item)
{
	if (suppressSceneSignals_ || !item || !source_)
		return;
	if (obs_sceneitem_get_source(item) != source_)
		return;

	/* The user deleted the overlay source from the scene. Do not fight the
	 * user by re-adding it on scene events; wait until they explicitly draw
	 * again (inputPress) to bring the overlay back. */
	overlaySuppressed_ = true;
	QMetaObject::invokeMethod(
		this,
		[this]() {
			if (shuttingDown_)
				return;
			syncSourceToScenes(false);
			refreshDock();
		},
		Qt::QueuedConnection);
}

int &DrawController::thicknessForTool(Tool tool)
{
	size_t index = std::min<size_t>((size_t)tool, 3);
	return thickness_[index];
}

int DrawController::thicknessForTool(Tool tool) const
{
	size_t index = std::min<size_t>((size_t)tool, 3);
	return thickness_[index];
}

QColor &DrawController::colorForTool(Tool tool)
{
	size_t index = std::min<size_t>((size_t)tool, 3);
	return colors_[index];
}

const QColor &DrawController::colorForTool(Tool tool) const
{
	size_t index = std::min<size_t>((size_t)tool, 3);
	return colors_[index];
}

void DrawController::loadToolSettings()
{
	config_t *config = obs_frontend_get_profile_config();
	if (!config)
		return;

	auto loadSize = [&](const char *key, int &target) {
		if (config_has_user_value(config, "OBSDraw", key)) {
			int64_t value = config_get_int(config, "OBSDraw", key);
			if (value >= 1 && value <= 100)
				target = (int)value;
		}
	};
	auto loadColor = [&](const char *key, QColor &target) {
		if (config_has_user_value(config, "OBSDraw", key)) {
			uint32_t value = (uint32_t)config_get_int(config, "OBSDraw", key);
			QColor color = QColor::fromRgba(value);
			if (color.isValid())
				target = color;
		}
	};

	loadSize("PenSize", thickness_[0]);
	loadSize("HighlighterSize", thickness_[1]);
	loadSize("ArrowSize", thickness_[2]);
	loadSize("EraserSize", thickness_[3]);

	loadColor("PenColor", colors_[0]);
	loadColor("HighlighterColor", colors_[1]);
	loadColor("ArrowColor", colors_[2]);
}

void DrawController::saveToolSettings()
{
	config_t *config = obs_frontend_get_profile_config();
	if (!config)
		return;

	config_set_int(config, "OBSDraw", "PenSize", thickness_[0]);
	config_set_int(config, "OBSDraw", "HighlighterSize", thickness_[1]);
	config_set_int(config, "OBSDraw", "ArrowSize", thickness_[2]);
	config_set_int(config, "OBSDraw", "EraserSize", thickness_[3]);
	config_set_int(config, "OBSDraw", "PenColor", (int64_t)(uint32_t)colors_[0].rgba());
	config_set_int(config, "OBSDraw", "HighlighterColor", (int64_t)(uint32_t)colors_[1].rgba());
	config_set_int(config, "OBSDraw", "ArrowColor", (int64_t)(uint32_t)colors_[2].rgba());
	config_save_safe(config, "tmp", nullptr);
}

void DrawController::onProfileChanged()
{
	if (!frontendReady_)
		return;
	loadHotkeyConfig(true);
	refreshHotkeyCache();
	loadToolSettings();
	refreshDock();
	if (inputFilter_)
		inputFilter_->refreshCursor();
}

void DrawController::onHotkeyTriggered(obs_hotkey_id id)
{
	HistoryAction action = HistoryAction::Undo;
	bool found = false;
	for (const HotkeySlot &slot : hotkeys_) {
		if (slot.id == id) {
			action = slot.action;
			found = true;
			break;
		}
	}
	if (!found)
		return;

	if (!qApp) {
		performHotkeyAction(action);
		return;
	}
	QMetaObject::invokeMethod(
		qApp,
		[this, action]() {
			if (g_activeController == this)
				performHotkeyAction(action);
		},
		Qt::QueuedConnection);
}

void DrawController::performHotkeyAction(HistoryAction action)
{
	auto now = std::chrono::steady_clock::now();
	size_t index = (size_t)action;
	if (index < 3) {
		auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastHotkeyAction_[index]).count();
		if (elapsed < 30)
			return;
		lastHotkeyAction_[index] = now;
	}
	performAction(action);
}

void DrawController::performAction(HistoryAction action)
{
	bool changed = false;
	switch (action) {
	case HistoryAction::Undo:
		changed = engine_->undo();
		break;
	case HistoryAction::Redo:
		changed = engine_->redo();
		break;
	case HistoryAction::Clear:
		changed = engine_->clear();
		break;
	}
	const char *name = action == HistoryAction::Undo ? "undo" : action == HistoryAction::Redo ? "redo" : "clear";
	blog(LOG_DEBUG, "[obs-draw] %s -> %s (strokes=%zu undo=%zu redo=%zu)", name, changed ? "done" : "no-op",
	     engine_->strokeCount(), engine_->undoDepth(), engine_->redoDepth());
	if (changed)
		notifyContentChanged();
	else
		refreshDock();
}

bool DrawController::isTextInputFocusedOutsideDock() const
{
	if (QWidget *modal = QApplication::activeModalWidget()) {
		if (!dock_ || (modal != dock_.data() && !dock_->isAncestorOf(modal)))
			return true;
	}

	QWidget *focus = QApplication::focusWidget();
	if (!focus)
		return false;
	if (dock_ && (focus == dock_.data() || dock_->isAncestorOf(focus)))
		return false;

	if (qobject_cast<QLineEdit *>(focus) || qobject_cast<QTextEdit *>(focus) ||
	    qobject_cast<QPlainTextEdit *>(focus) || qobject_cast<QAbstractSpinBox *>(focus) ||
	    qobject_cast<QComboBox *>(focus))
		return true;
	return false;
}

bool DrawController::matchHotkey(QKeyEvent *event, HistoryAction *actionOut)
{
	if (!cacheAge_.isValid() || cacheAge_.elapsed() > 300) {
		refreshHotkeyCache();
		cacheAge_.restart();
	}

	obs_key_combination_t combo = {};
	combo.key = obsKeyFromKeyEvent(event);
	if (combo.key == OBS_KEY_NONE)
		return false;
	combo.modifiers = translateQtModifiers(event->modifiers());

	for (const HotkeySlot &slot : hotkeys_) {
		for (const obs_key_combination_t &binding : slot.bindings) {
			if (binding.key == combo.key && binding.modifiers == combo.modifiers) {
				if (actionOut)
					*actionOut = slot.action;
				return true;
			}
		}
	}
	return false;
}

bool DrawController::eventFilter(QObject *watched, QEvent *event)
{
	if (!frontendReady_ || shuttingDown_)
		return QObject::eventFilter(watched, event);

	const QEvent::Type type = event->type();
	if (type != QEvent::KeyPress && type != QEvent::KeyRelease)
		return QObject::eventFilter(watched, event);

	auto *keyEvent = static_cast<QKeyEvent *>(event);
	if (type == QEvent::KeyPress && keyEvent->isAutoRepeat())
		return false;

	if (isTextInputFocusedOutsideDock())
		return false;

	if (type == QEvent::KeyPress) {
		HistoryAction action;
		if (!matchHotkey(keyEvent, &action))
			return false;
		performHotkeyAction(action);
		return true;
	}

	HistoryAction ignored;
	if (matchHotkey(keyEvent, &ignored))
		return true;
	return false;
}

bool DrawController::drawingModeEnabled() const
{
	return drawingMode_;
}

Tool DrawController::cursorTool() const
{
	return tool_;
}

QColor DrawController::cursorColor() const
{
	return colorForTool(tool_);
}

int DrawController::cursorThickness() const
{
	return thicknessForTool(tool_);
}

void DrawController::inputPress(float x, float y, float pressure, bool penEraser)
{
	if (!drawingMode_)
		return;

	/* An explicit new drawing gesture re-enables the overlay if the user
	 * had previously deleted its scene item. */
	overlaySuppressed_ = false;

	Tool tool = penEraser ? Tool::Eraser : tool_;
	gestureTool_ = tool;
	gestureActive_ = true;
	blog(LOG_DEBUG, "[obs-draw] press canvas=(%.2f, %.2f) pressure=%.2f tool=%s", x, y, pressure,
	     tool == Tool::Eraser     ? "eraser"
	     : tool == Tool::Highlighter ? "highlighter"
	     : tool == Tool::Arrow    ? "arrow"
				      : "pen");

	const int thickness = thicknessForTool(tool);
	if (tool == Tool::Eraser) {
		engine_->beginErase(x, y, std::max(thickness * 0.5f, 2.0f));
	} else {
		const float opacity = tool == Tool::Highlighter ? 0.5f : 1.0f;
		const QColor toolColor = colorForTool(tool);
		const uint32_t color =
			packColor((uint8_t)toolColor.red(), (uint8_t)toolColor.green(), (uint8_t)toolColor.blue(), 255);
		engine_->beginStroke(tool, color, (float)thickness, opacity, x, y, pressure);
	}
	/* Make sure the overlay source is in the scenes before the first points
	 * render so live output shows the stroke immediately. */
	syncSourceToScenes(false);
}

void DrawController::inputMove(float x, float y, float pressure)
{
	if (!gestureActive_)
		return;
	if (gestureTool_ == Tool::Eraser)
		engine_->extendErase(x, y);
	else if (gestureTool_ == Tool::Arrow)
		engine_->moveActiveEndpoint(x, y, pressure);
	else
		engine_->addPoint(x, y, pressure);
}

void DrawController::inputRelease()
{
	if (!gestureActive_)
		return;
	gestureActive_ = false;
	bool changed = false;
	if (gestureTool_ == Tool::Eraser)
		changed = engine_->endErase();
	else
		changed = engine_->endStroke();
	blog(LOG_DEBUG, "[obs-draw] release -> %s (strokes=%zu undo=%zu redo=%zu)", changed ? "committed" : "no-op",
	     engine_->strokeCount(), engine_->undoDepth(), engine_->redoDepth());
	if (changed)
		notifyContentChanged();
	else
		refreshDock();
}

void DrawController::handleFrontendEvent(enum obs_frontend_event event)
{
	if (shuttingDown_ && event != OBS_FRONTEND_EVENT_EXIT)
		return;

	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		onFrontendReady();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		shutdown();
		break;
	case OBS_FRONTEND_EVENT_PROFILE_CHANGED:
		onProfileChanged();
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
	case OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED:
		if (frontendReady_)
			syncSourceToScenes(false);
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		clearSceneSignalConnections();
		overlaySuppressed_ = false;
		if (frontendReady_)
			syncSourceToScenes(false);
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
		clearSceneSignalConnections();
		break;
	default:
		break;
	}
}

void DrawController::shutdown()
{
	if (shuttingDown_)
		return;
	shuttingDown_ = true;

	if (g_activeController == this)
		g_activeController = nullptr;

	if (hotkeyTimer_)
		hotkeyTimer_->stop();

	saveToolSettings();

	if (engine_ && engine_->inputActive())
		engine_->cancelInput();
	if (inputFilter_) {
		inputFilter_->cancelActive();
		inputFilter_->resetCursor();
	}
	gestureActive_ = false;

	if (qApp) {
		if (inputFilter_)
			qApp->removeEventFilter(inputFilter_);
		qApp->removeEventFilter(this);
	}
	delete inputFilter_;
	inputFilter_ = nullptr;

	if (frontendReady_ && dockAdded_) {
		syncSourceToScenes(true);
		obs_frontend_remove_dock(kDockId);
		dockAdded_ = false;
	} else if (source_) {
		syncSourceToScenes(true);
	}
	clearSceneSignalConnections();
	dock_ = nullptr;

	if (source_) {
		obs_source_release(source_);
		source_ = nullptr;
	}

	for (HotkeySlot &slot : hotkeys_) {
		if (slot.id != OBS_INVALID_HOTKEY_ID) {
			obs_hotkey_unregister(slot.id);
			slot.id = OBS_INVALID_HOTKEY_ID;
		}
	}

	frontendReady_ = false;
}

} // namespace obsdraw
