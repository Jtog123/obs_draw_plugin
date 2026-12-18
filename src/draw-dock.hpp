#pragma once

#include <QColor>
#include <QString>
#include <QWidget>

#include <functional>

#include "draw-engine.hpp"

class QButtonGroup;
class QPushButton;
class QSpinBox;
class QToolButton;

namespace obsdraw {

struct DockState {
	bool canUndo = false;
	bool canRedo = false;
	bool canClear = false;
	bool drawingMode = true;
	Tool tool = Tool::Pen;
	QColor color = QColor(255, 0, 0);
	int thickness = 4;
	QString undoShortcut;
	QString redoShortcut;
	QString clearShortcut;
};

class DrawDock : public QWidget {
public:
	struct Callbacks {
		std::function<void(Tool)> setTool;
		std::function<void(const QColor &)> setColor;
		std::function<void(int)> setThickness;
		std::function<void(bool)> setDrawingMode;
		std::function<void()> undo;
		std::function<void()> redo;
		std::function<void()> clear;
	};

	explicit DrawDock(Callbacks callbacks, QWidget *parent = nullptr);

	void applyState(const DockState &state);

private:
	void chooseColor();

	Callbacks callbacks_;
	DockState state_;

	QButtonGroup *toolGroup_ = nullptr;
	QToolButton *penButton_ = nullptr;
	QToolButton *highlighterButton_ = nullptr;
	QToolButton *eraserButton_ = nullptr;
	QPushButton *colorButton_ = nullptr;
	QSpinBox *thicknessSpin_ = nullptr;
	QPushButton *undoButton_ = nullptr;
	QPushButton *redoButton_ = nullptr;
	QPushButton *clearButton_ = nullptr;
	QToolButton *drawModeButton_ = nullptr;
};

} // namespace obsdraw
