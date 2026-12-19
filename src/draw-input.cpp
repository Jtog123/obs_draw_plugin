#include "draw-input.hpp"

#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPointingDevice>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSize>
#include <QTabletEvent>
#include <QWidget>

#include <algorithm>
#include <cmath>

namespace obsdraw {

namespace {
constexpr int kPreviewEdgeSize = 10; /* PREVIEW_EDGE_SIZE from OBSBasic.hpp */
const double kZoomSensitivity = std::pow(8.0, 1.0 / 32.0); /* OBS ZOOM_SENSITIVITY */

/* Copy of OBS's GetScaleAndCenterPos (frontend/utility/display-helpers.hpp). */
void getScaleAndCenterPos(int baseCX, int baseCY, int windowCX, int windowCY, int &x, int &y, float &scale)
{
	double windowAspect = double(windowCX) / double(windowCY);
	double baseAspect = double(baseCX) / double(baseCY);
	int newCX, newCY;

	if (windowAspect > baseAspect) {
		scale = float(windowCY) / float(baseCY);
		newCX = int(double(windowCY) * baseAspect);
		newCY = windowCY;
	} else {
		scale = float(windowCX) / float(baseCX);
		newCX = windowCX;
		newCY = int(float(windowCX) / baseAspect);
	}

	x = windowCX / 2 - newCX / 2;
	y = windowCY / 2 - newCY / 2;
}
} // namespace

PreviewMapper::PreviewMapper(QMainWindow *mainWindow) : mainWindow_(mainWindow)
{
	refresh();
}

bool PreviewMapper::refresh()
{
	if (!mainWindow_)
		return false;

	if (!preview_)
		preview_ = mainWindow_->findChild<QWidget *>("preview");
	scalingMode_ = mainWindow_->findChild<QComboBox *>("previewScalingMode");
	scrollX_ = mainWindow_->findChild<QScrollBar *>("previewXScrollBar");
	scrollY_ = mainWindow_->findChild<QScrollBar *>("previewYScrollBar");
	return preview_ != nullptr;
}

QWidget *PreviewMapper::previewWidget() const
{
	return preview_;
}

float PreviewMapper::devicePixelRatio() const
{
	if (mainWindow_) {
		float dpr = (float)mainWindow_->devicePixelRatioF();
		if (dpr > 0.0f)
			return dpr;
	}
	return 1.0f;
}

PreviewMapper::Mapping PreviewMapper::computeMapping() const
{
	Mapping mapping;
	if (!preview_ || !mainWindow_)
		return mapping;

	struct obs_video_info ovi;
	if (!obs_get_video_info(&ovi) || ovi.base_width == 0 || ovi.base_height == 0)
		return mapping;

	mapping.valid = true;
	mapping.canvasWidth = ovi.base_width;
	mapping.canvasHeight = ovi.base_height;

	const int baseW = (int)ovi.base_width;
	const int baseH = (int)ovi.base_height;

	QSize targetSize = preview_->size() * preview_->devicePixelRatioF();
	int windowCX = std::max(1, targetSize.width() - kPreviewEdgeSize * 2);
	int windowCY = std::max(1, targetSize.height() - kPreviewEdgeSize * 2);

	int modeIndex = scalingMode_ ? scalingMode_->currentIndex() : 0;

	int x = 0, y = 0;
	float fitScale = 1.0f;
	getScaleAndCenterPos(baseW, baseH, windowCX, windowCY, x, y, fitScale);

	if (!scalingMode_ || modeIndex == 0) {
		mapping.previewScale = fitScale;
		mapping.previewX = (float)(x + kPreviewEdgeSize);
		mapping.previewY = (float)(y + kPreviewEdgeSize);
		return mapping;
	}

	float scale = fitScale;
	if (modeIndex == 1) {
		/* Scale to canvas (1:1). */
		scale = 1.0f;
	} else if (modeIndex == 2) {
		/* Scale to output. OBS uses output_width / base_width. */
		if (ovi.output_width > 0) {
			scale = float(ovi.output_width) / float(ovi.base_width);
		} else {
			scale = 1.0f;
		}
	} else {
		/* Manual zoom: the combo box shows "WxH" (floor(canvas * scale)). */
		QString text = scalingMode_->currentText();
		if (!text.contains('x') && !text.contains(QChar(0x00D7)))
			text = scalingMode_->placeholderText();
		QRegularExpression re(QStringLiteral("(\\d+)\\s*[x\\x{00D7}]\\s*(\\d+)"));
		QRegularExpressionMatch match = re.match(text);
		if (match.hasMatch()) {
			double w = match.captured(1).toDouble();
			double h = match.captured(2).toDouble();
			double sw = w / double(baseW);
			double sh = h / double(baseH);
			float parsed = (float)((sw + sh) * 0.5);
			if (parsed > 0.001f) {
				/* Snap to OBS's discrete zoom levels to remove the
				 * rounding error from the integer label. */
				double level = std::round(std::log((double)parsed) / std::log(kZoomSensitivity));
				level = std::clamp(level, -32.0, 32.0);
				scale = (float)std::pow(kZoomSensitivity, level);
			}
		}
	}

	double fixedX = (double(windowCX) - double(baseW) * double(scale)) / 2.0;
	double fixedY = (double(windowCY) - double(baseH) * double(scale)) / 2.0;
	if (scrollX_)
		fixedX += -double(scrollX_->value());
	if (scrollY_)
		fixedY += -double(scrollY_->value());

	mapping.previewScale = scale;
	mapping.previewX = (float)(fixedX + kPreviewEdgeSize);
	mapping.previewY = (float)(fixedY + kPreviewEdgeSize);
	return mapping;
}

QPointF PreviewMapper::localToCanvas(const Mapping &mapping, const QPointF &local) const
{
	if (!mapping.valid || mapping.previewScale <= 0.0f)
		return QPointF(0.0, 0.0);
	float dpr = devicePixelRatio();
	double px = local.x() * dpr;
	double py = local.y() * dpr;
	return QPointF((px - mapping.previewX) / mapping.previewScale, (py - mapping.previewY) / mapping.previewScale);
}

DrawInputFilter::DrawInputFilter(QMainWindow *mainWindow, DrawInputTarget *target)
	: mapper_(mainWindow), target_(target)
{
}

void DrawInputFilter::setDockWidget(QWidget *dock)
{
	dock_ = dock;
}

bool DrawInputFilter::isDockEvent(QObject *watched, const QPointF &globalPos) const
{
	if (!dock_)
		return false;

	QWidget *preview = mapper_.previewWidget();
	QWidget *dockWindow = dock_->window();
	const bool dockSeparateWindow = preview && dockWindow && dockWindow != preview->window();

	auto belongsToDock = [&](QWidget *widget) -> bool {
		if (!widget)
			return false;
		if (widget == dock_ || dock_->isAncestorOf(widget))
			return true;
		if (dockSeparateWindow && widget->window() == dockWindow)
			return true;
		return false;
	};

	if (auto *widget = qobject_cast<QWidget *>(watched)) {
		if (belongsToDock(widget))
			return true;
	}

	QWidget *underCursor = QApplication::widgetAt(globalPos.toPoint());
	return belongsToDock(underCursor);
}

bool DrawInputFilter::isPreviewEventTarget(QObject *watched, const QPointF &globalPos) const
{
	QWidget *preview = mapper_.previewWidget();
	if (!preview)
		return false;

	auto belongsToPreview = [&](QWidget *widget) -> bool {
		return widget && (widget == preview || preview->isAncestorOf(widget));
	};

	if (auto *widget = qobject_cast<QWidget *>(watched)) {
		if (belongsToPreview(widget))
			return true;
	}

	return belongsToPreview(QApplication::widgetAt(globalPos.toPoint()));
}

bool DrawInputFilter::eventFilter(QObject *watched, QEvent *event)
{
	if (!target_ || !target_->drawingModeEnabled()) {
		resetCursor();
		return false;
	}

	/* Never intercept clicks/tablet events that belong to our own dock UI,
	 * even when the floating dock sits on top of the preview widget. */
	QPointF eventGlobalPos;
	bool hasGlobalPos = false;
	switch (event->type()) {
	case QEvent::MouseButtonPress:
	case QEvent::MouseButtonDblClick:
	case QEvent::MouseMove:
	case QEvent::MouseButtonRelease:
		eventGlobalPos = static_cast<QMouseEvent *>(event)->globalPosition();
		hasGlobalPos = true;
		break;
	case QEvent::TabletPress:
	case QEvent::TabletMove:
	case QEvent::TabletRelease:
		eventGlobalPos = static_cast<QTabletEvent *>(event)->globalPosition();
		hasGlobalPos = true;
		break;
	default:
		break;
	}
	if (hasGlobalPos && isDockEvent(watched, eventGlobalPos))
		return false;

	switch (event->type()) {
	case QEvent::MouseButtonPress:
	case QEvent::MouseButtonDblClick: {
		auto *mouse = static_cast<QMouseEvent *>(event);
		if (mouse->button() != Qt::LeftButton)
			return false;
		if (active_)
			return true; /* ignore extra press during an active stroke */
		if (!isPreviewEventTarget(watched, mouse->globalPosition()))
			return false;
		return handlePress(mouse->globalPosition(), 1.0f, false, false);
	}
	case QEvent::MouseMove: {
		auto *mouse = static_cast<QMouseEvent *>(event);
		if (active_ && !activeIsTablet_)
			return handleMove(mouse->globalPosition(), 1.0f);
		if (!active_ && isPreviewEventTarget(watched, mouse->globalPosition()))
			updateCursorForPosition(mouse->globalPosition());
		return active_;
	}
	case QEvent::MouseButtonRelease: {
		auto *mouse = static_cast<QMouseEvent *>(event);
		if (mouse->button() != Qt::LeftButton)
			return false;
		if (!active_)
			return false;
		if (activeIsTablet_)
			return true; /* synthesized mouse release; tablet release ends it */
		return handleRelease();
	}
	case QEvent::TabletPress: {
		auto *tablet = static_cast<QTabletEvent *>(event);
		if (active_) {
			/* A tablet press arrived while a synthesized mouse
			 * stroke was already in progress; let the tablet drive
			 * the rest of the gesture. */
			activeIsTablet_ = true;
			return true;
		}
		if (!isPreviewEventTarget(watched, tablet->globalPosition()))
			return false;
		bool penEraser = tablet->pointerType() == QPointingDevice::PointerType::Eraser;
		return handlePress(tablet->globalPosition(), (float)tablet->pressure(), penEraser, true);
	}
	case QEvent::TabletMove: {
		auto *tablet = static_cast<QTabletEvent *>(event);
		if (active_) {
			activeIsTablet_ = true;
			return handleMove(tablet->globalPosition(), (float)tablet->pressure());
		}
		if (isPreviewEventTarget(watched, tablet->globalPosition()))
			updateCursorForPosition(tablet->globalPosition());
		return false;
	}
	case QEvent::TabletRelease: {
		if (!active_)
			return false;
		if (!activeIsTablet_)
			return false;
		return handleRelease();
	}
	default:
		return false;
	}
}

void DrawInputFilter::resetCursor()
{
	/* Clear state before calling setCursor: setCursor delivers a
	 * QEvent::CursorChange through the application event filters, which
	 * re-enters this filter. Without the early clear it would recurse. */
	QWidget *widget = cursorSaved_ ? cursorWidget_.data() : nullptr;
	QCursor saved = savedCursor_;
	cursorSaved_ = false;
	cursorWidget_ = nullptr;
	lastCursorKey_ = -1;
	if (widget)
		widget->setCursor(saved);
}

void DrawInputFilter::refreshCursor()
{
	if (!target_ || !target_->drawingModeEnabled()) {
		resetCursor();
		return;
	}
	updateCursorForPosition(QCursor::pos());
}

void DrawInputFilter::updateCursorForPosition(const QPointF &globalPos)
{
	if (!target_ || !target_->drawingModeEnabled()) {
		resetCursor();
		return;
	}

	mapper_.refresh();
	QWidget *preview = mapper_.previewWidget();
	if (!preview) {
		resetCursor();
		return;
	}

	QPointF local = preview->mapFromGlobal(globalPos);
	QRectF previewRect(0.0, 0.0, (double)preview->width(), (double)preview->height());
	if (!previewRect.contains(local)) {
		resetCursor();
		return;
	}

	PreviewMapper::Mapping mapping = mapper_.computeMapping();
	if (!mapping.valid || mapping.previewScale <= 0.0f) {
		resetCursor();
		return;
	}

	const Tool tool = target_->cursorTool();
	const QColor color = target_->cursorColor();
	const int thickness = std::max(1, target_->cursorThickness());
	const float dpr = std::max(mapper_.devicePixelRatio(), 0.5f);
	float screenDiameter = (float)thickness * mapping.previewScale / dpr;
	screenDiameter = std::clamp(screenDiameter, 4.0f, 96.0f);

	qint64 key = ((qint64)(int)tool << 40) ^ ((qint64)color.rgba() << 8) ^ (qint64)thickness;
	key ^= (qint64)std::lround(screenDiameter * 2.0f);
	if (cursorSaved_ && cursorWidget_ == preview && key == lastCursorKey_)
		return;

	if (cursorSaved_ && cursorWidget_ && cursorWidget_ != preview)
		resetCursor();
	if (!cursorSaved_) {
		savedCursor_ = preview->cursor();
		cursorSaved_ = true;
	}

	const int logicalSize = std::clamp((int)std::ceil(screenDiameter) + 8, 12, 112);
	QPixmap pixmap(logicalSize, logicalSize);
	pixmap.fill(Qt::transparent);

	QPainter painter(&pixmap);
	painter.setRenderHint(QPainter::Antialiasing, true);

	const bool eraser = tool == Tool::Eraser;
	const bool highlighter = tool == Tool::Highlighter;
	const QRectF ringRect((logicalSize - screenDiameter) * 0.5, (logicalSize - screenDiameter) * 0.5,
			      screenDiameter, screenDiameter);

	QColor fillColor = eraser ? QColor(255, 255, 255) : color;
	fillColor.setAlpha(eraser ? 45 : (highlighter ? 65 : 95));
	QColor ringColor = eraser ? QColor(255, 255, 255, 230) : color;
	if (!eraser)
		ringColor.setAlpha(230);

	painter.setBrush(fillColor);
	painter.setPen(QPen(QColor(0, 0, 0, 170), 2.0));
	painter.drawEllipse(ringRect);
	painter.setBrush(Qt::NoBrush);
	painter.setPen(QPen(ringColor, 1.0));
	painter.drawEllipse(ringRect);
	if (!eraser) {
		painter.setPen(Qt::NoPen);
		painter.setBrush(color);
		const double dot = std::clamp(screenDiameter * 0.08, 0.75, 2.0);
		painter.drawEllipse(QPointF(logicalSize * 0.5, logicalSize * 0.5), dot, dot);
	}
	painter.end();

	const int hot = logicalSize / 2;
	cursorWidget_ = preview;
	preview->setCursor(QCursor(pixmap, hot, hot));
	lastCursorKey_ = key;
}

bool DrawInputFilter::handlePress(const QPointF &globalPos, float pressure, bool penEraser, bool isTablet)
{
	mapper_.refresh();
	QWidget *preview = mapper_.previewWidget();
	PreviewMapper::Mapping mapping = mapper_.computeMapping();
	if (!preview || !mapping.valid)
		return false;

	QPointF local = preview->mapFromGlobal(globalPos);
	QRectF previewRect(0.0, 0.0, (double)preview->width(), (double)preview->height());
	if (!previewRect.contains(local))
		return false;

	QPointF canvasPos = mapper_.localToCanvas(mapping, local);
	const bool insideCanvas = canvasPos.x() >= -1.0 && canvasPos.y() >= -1.0 &&
				  canvasPos.x() <= (double)mapping.canvasWidth + 1.0 &&
				  canvasPos.y() <= (double)mapping.canvasHeight + 1.0;
	blog(LOG_DEBUG,
	     "[obs-draw] input global=(%.1f,%.1f) local=(%.1f,%.1f) previewPos=(%d,%d) previewSize=%dx%d dpr=%.2f "
	     "map=(scale %.4f origin %.1f,%.1f canvas %ux%u) -> canvas=(%.2f,%.2f) inCanvas=%d",
	     globalPos.x(), globalPos.y(), local.x(), local.y(), preview->mapToGlobal(QPoint(0, 0)).x(),
	     preview->mapToGlobal(QPoint(0, 0)).y(), preview->width(), preview->height(), mapper_.devicePixelRatio(),
	     mapping.previewScale, mapping.previewX, mapping.previewY, mapping.canvasWidth, mapping.canvasHeight,
	     canvasPos.x(), canvasPos.y(), insideCanvas ? 1 : 0);

	/* The press is over the OBS preview while drawing mode is enabled, so
	 * swallow it even if it landed in the letterbox area. */
	if (!insideCanvas)
		return true;

	float x = (float)std::clamp(canvasPos.x(), 0.0, (double)mapping.canvasWidth);
	float y = (float)std::clamp(canvasPos.y(), 0.0, (double)mapping.canvasHeight);

	active_ = true;
	activeIsTablet_ = isTablet;
	target_->inputPress(x, y, std::clamp(pressure, 0.0f, 1.0f), penEraser);
	return true;
}

bool DrawInputFilter::handleMove(const QPointF &globalPos, float pressure)
{
	if (!active_)
		return false;

	mapper_.refresh();
	QWidget *preview = mapper_.previewWidget();
	PreviewMapper::Mapping mapping = mapper_.computeMapping();
	if (!preview || !mapping.valid)
		return true;

	/* Keep tracking even when the pointer leaves the preview while the
	 * button/pen is down; clamp to the canvas edges. */
	QPointF local = preview->mapFromGlobal(globalPos);
	QPointF canvasPos = mapper_.localToCanvas(mapping, local);

	float x = (float)std::clamp(canvasPos.x(), 0.0, (double)mapping.canvasWidth);
	float y = (float)std::clamp(canvasPos.y(), 0.0, (double)mapping.canvasHeight);
	target_->inputMove(x, y, std::clamp(pressure, 0.0f, 1.0f));
	return true;
}

bool DrawInputFilter::handleRelease()
{
	if (!active_)
		return false;
	active_ = false;
	activeIsTablet_ = false;
	target_->inputRelease();
	return true;
}

} // namespace obsdraw
