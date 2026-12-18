#pragma once

#include <QColor>
#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QString>

#include <obs-frontend-api.h>
#include <obs-hotkey.h>
#include <obs.h>

#include <chrono>
#include <memory>
#include <vector>

#include "draw-engine.hpp"
#include "draw-input.hpp"

class QMainWindow;
class QTimer;
class QKeyEvent;

namespace obsdraw {

class DrawDock;
class DrawInputFilter;

class DrawController : public QObject, public DrawInputTarget {
public:
	DrawController();
	~DrawController() override;

	/* Called from obs_module_load. */
	void registerHotkeys();
	void applyDefaultHotkeys();

	/* Called from the OBS frontend event callback. */
	void handleFrontendEvent(enum obs_frontend_event event);

	/* Must be called before the controller is destroyed. Idempotent. */
	void shutdown();

	std::shared_ptr<DrawingEngine> engine() const { return engine_; }

	/* DrawInputTarget */
	bool drawingModeEnabled() const override;
	void inputPress(float x, float y, float pressure, bool penEraser) override;
	void inputMove(float x, float y, float pressure) override;
	void inputRelease() override;
	Tool cursorTool() const override;
	QColor cursorColor() const override;
	int cursorThickness() const override;

	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	enum class HistoryAction { Undo = 0, Redo = 1, Clear = 2 };

	struct HotkeySlot {
		const char *name = nullptr;
		const char *description = nullptr;
		HistoryAction action = HistoryAction::Undo;
		obs_hotkey_id id = OBS_INVALID_HOTKEY_ID;
		std::vector<obs_key_combination_t> bindings;
		QString display;
	};

	void onFrontendReady();
	void onProfileChanged();
	void createSource();
	void cleanupStaleOverlayItems();
	void syncSourceToScenes(bool forceRemove);
	void refreshDock();
	void notifyContentChanged();
	void setDrawingMode(bool enabled);
	void trackSceneSignal(obs_source_t *sceneSource);
	void clearSceneSignalConnections();
	static void sceneItemRemoveCallback(void *data, calldata_t *calldata);
	void onSceneItemRemoved(obs_sceneitem_t *item);
	void loadToolSettings();
	void saveToolSettings();
	int &thicknessForTool(Tool tool);
	int thicknessForTool(Tool tool) const;
	QColor &colorForTool(Tool tool);
	const QColor &colorForTool(Tool tool) const;

	void onHotkeyTriggered(obs_hotkey_id id);
	void performHotkeyAction(HistoryAction action);
	void performAction(HistoryAction action);
	bool matchHotkey(QKeyEvent *event, HistoryAction *actionOut);
	bool refreshHotkeyCache();
	void loadHotkeyConfig(bool fallbackDefaults);
	void applyDefaultForSlot(HotkeySlot &slot);

	bool isTextInputFocusedOutsideDock() const;

	std::shared_ptr<DrawingEngine> engine_;

	QPointer<QMainWindow> mainWindow_;
	QPointer<DrawDock> dock_;
	DrawInputFilter *inputFilter_ = nullptr;
	QTimer *hotkeyTimer_ = nullptr;
	obs_source_t *source_ = nullptr;
	bool dockAdded_ = false;
	bool frontendReady_ = false;
	bool shuttingDown_ = false;

	HotkeySlot hotkeys_[3];

	Tool tool_ = Tool::Pen;
	int thickness_[4] = {4, 16, 4, 24};
	QColor colors_[4] = {QColor(255, 0, 0), QColor(255, 214, 0), QColor(255, 0, 0), QColor(255, 0, 0)};
	bool drawingMode_ = false;

	bool gestureActive_ = false;
	Tool gestureTool_ = Tool::Pen;

	/* Overlay lifecycle guards. */
	bool overlaySuppressed_ = false;
	bool suppressSceneSignals_ = false;
	std::vector<obs_weak_source_t *> trackedScenes_;

	std::chrono::steady_clock::time_point lastHotkeyAction_[3];
	QElapsedTimer cacheAge_;
};

} // namespace obsdraw
