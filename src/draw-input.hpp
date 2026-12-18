#pragma once

#include <QColor>
#include <QCursor>
#include <QObject>
#include <QPointF>
#include <QPointer>

#include <obs.h>

#include <cstdint>

#include "draw-engine.hpp"

class QComboBox;
class QMainWindow;
class QScrollBar;
class QWidget;

namespace obsdraw {

class DrawInputTarget {
public:
	virtual ~DrawInputTarget() = default;
	virtual bool drawingModeEnabled() const = 0;
	virtual void inputPress(float x, float y, float pressure, bool penEraser) = 0;
	virtual void inputMove(float x, float y, float pressure) = 0;
	virtual void inputRelease() = 0;

	/* Used to draw a size-accurate cursor ring over the preview. */
	virtual Tool cursorTool() const = 0;
	virtual QColor cursorColor() const = 0;
	virtual int cursorThickness() const = 0;
};

/* Converts between the OBS preview widget and the OBS canvas. Mirrors the
 * preview geometry implemented by OBS Studio 33's OBSBasicPreview. */
class PreviewMapper {
public:
	struct Mapping {
		bool valid = false;
		uint32_t canvasWidth = 0;
		uint32_t canvasHeight = 0;
		float previewScale = 1.0f;
		float previewX = 0.0f; /* physical pixels */
		float previewY = 0.0f; /* physical pixels */
	};

	explicit PreviewMapper(QMainWindow *mainWindow);

	bool refresh();
	QWidget *previewWidget() const;
	Mapping computeMapping() const;
	bool mapGlobalToCanvas(const QPointF &globalPos, QPointF *canvas, bool *insidePreview, bool *insideCanvas) const;
	float devicePixelRatio() const;

	QPointF localToCanvas(const Mapping &mapping, const QPointF &local) const;

private:
	QPointer<QMainWindow> mainWindow_;
	QPointer<QWidget> preview_;
	QPointer<QComboBox> scalingMode_;
	QPointer<QScrollBar> scrollX_;
	QPointer<QScrollBar> scrollY_;
};

/* Application-wide event filter. Installed on QApplication so it sees input
 * regardless of which OBS widget has keyboard/mouse focus. */
class DrawInputFilter : public QObject {
public:
	DrawInputFilter(QMainWindow *mainWindow, DrawInputTarget *target);

	void setTarget(DrawInputTarget *target) { target_ = target; }
	/* Events inside the plugin's own dock must reach the Qt widgets normally,
	 * even when the floating dock visually overlaps the OBS preview. */
	void setDockWidget(QWidget *dock);
	void cancelActive()
	{
		active_ = false;
		activeIsTablet_ = false;
	}
	void refreshCursor();
	void resetCursor();

	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	bool handlePress(const QPointF &globalPos, float pressure, bool penEraser, bool isTablet);
	bool handleMove(const QPointF &globalPos, float pressure);
	bool handleRelease();
	void updateCursorForPosition(const QPointF &globalPos);
	bool isDockEvent(QObject *watched, const QPointF &globalPos) const;

	PreviewMapper mapper_;
	QPointer<QWidget> dock_;
	DrawInputTarget *target_ = nullptr;
	bool active_ = false;
	bool activeIsTablet_ = false;

	QPointer<QWidget> cursorWidget_;
	QCursor savedCursor_;
	bool cursorSaved_ = false;
	qint64 lastCursorKey_ = -1;
};

} // namespace obsdraw
