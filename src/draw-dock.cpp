#include "draw-dock.hpp"

#include <QButtonGroup>
#include <QColorDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

namespace obsdraw {

DrawDock::DrawDock(Callbacks callbacks, QWidget *parent) : QWidget(parent), callbacks_(std::move(callbacks))
{
	setObjectName(QStringLiteral("obsDrawDockRoot"));

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 4, 6, 4);
	layout->setSpacing(4);

	auto *toolRow = new QHBoxLayout();
	toolRow->setSpacing(4);

	toolGroup_ = new QButtonGroup(this);
	toolGroup_->setExclusive(true);

	auto makeToolButton = [&](const QString &text, const QString &tooltip, Tool tool) {
		auto *button = new QToolButton(this);
		button->setText(text);
		button->setToolTip(tooltip);
		button->setCheckable(true);
		button->setAutoRaise(true);
		button->setToolButtonStyle(Qt::ToolButtonTextOnly);
		toolRow->addWidget(button);
		toolGroup_->addButton(button, (int)tool);
		QObject::connect(button, &QToolButton::clicked, this, [this, tool]() {
			if (callbacks_.setTool)
				callbacks_.setTool(tool);
		});
		return button;
	};

	penButton_ = makeToolButton(QStringLiteral("Pen"), QStringLiteral("Pen: solid freehand stroke"), Tool::Pen);
	highlighterButton_ =
		makeToolButton(QStringLiteral("Highlighter"), QStringLiteral("Highlighter: semi-transparent stroke"),
			       Tool::Highlighter);
	eraserButton_ =
		makeToolButton(QStringLiteral("Eraser"), QStringLiteral("Eraser: remove parts of existing strokes"),
			       Tool::Eraser);

	colorButton_ = new QPushButton(QStringLiteral("Color"), this);
	colorButton_->setToolTip(QStringLiteral("Choose drawing color"));
	colorButton_->setMinimumWidth(44);
	toolRow->addWidget(colorButton_);
	QObject::connect(colorButton_, &QPushButton::clicked, this, [this]() { chooseColor(); });

	auto *sizeLabel = new QLabel(QStringLiteral("Size"), this);
	toolRow->addWidget(sizeLabel);

	thicknessSpin_ = new QSpinBox(this);
	thicknessSpin_->setRange(1, 100);
	thicknessSpin_->setValue(4);
	thicknessSpin_->setSuffix(QStringLiteral(" px"));
	thicknessSpin_->setToolTip(QStringLiteral("Stroke thickness in canvas pixels"));
	thicknessSpin_->setMinimumWidth(64);
	toolRow->addWidget(thicknessSpin_);
	QObject::connect(thicknessSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value) {
		if (callbacks_.setThickness)
			callbacks_.setThickness(value);
	});

	toolRow->addStretch(1);
	layout->addLayout(toolRow);

	auto *actionRow = new QHBoxLayout();
	actionRow->setSpacing(4);

	undoButton_ = new QPushButton(QStringLiteral("Undo"), this);
	redoButton_ = new QPushButton(QStringLiteral("Redo"), this);
	clearButton_ = new QPushButton(QStringLiteral("Clear"), this);
	undoButton_->setToolTip(QStringLiteral("Undo"));
	redoButton_->setToolTip(QStringLiteral("Redo"));
	clearButton_->setToolTip(QStringLiteral("Clear canvas"));
	actionRow->addWidget(undoButton_);
	actionRow->addWidget(redoButton_);
	actionRow->addWidget(clearButton_);

	QObject::connect(undoButton_, &QPushButton::clicked, this, [this]() {
		if (callbacks_.undo)
			callbacks_.undo();
	});
	QObject::connect(redoButton_, &QPushButton::clicked, this, [this]() {
		if (callbacks_.redo)
			callbacks_.redo();
	});
	QObject::connect(clearButton_, &QPushButton::clicked, this, [this]() {
		if (callbacks_.clear)
			callbacks_.clear();
	});

	actionRow->addStretch(1);

	drawModeButton_ = new QToolButton(this);
	drawModeButton_->setText(QStringLiteral("Drawing: On"));
	drawModeButton_->setToolTip(
		QStringLiteral("Drawing mode: when on, mouse/pen input over the OBS preview draws on the canvas"));
	drawModeButton_->setCheckable(true);
	drawModeButton_->setChecked(true);
	drawModeButton_->setMinimumWidth(96);
	actionRow->addWidget(drawModeButton_);
	QObject::connect(drawModeButton_, &QToolButton::clicked, this, [this](bool checked) {
		if (callbacks_.setDrawingMode)
			callbacks_.setDrawingMode(checked);
	});

	layout->addLayout(actionRow);
	layout->addStretch(0);

	applyState(state_);
}

void DrawDock::applyState(const DockState &state)
{
	state_ = state;

	QSignalBlocker blockPen(penButton_);
	QSignalBlocker blockHighlighter(highlighterButton_);
	QSignalBlocker blockEraser(eraserButton_);
	QSignalBlocker blockSpin(thicknessSpin_);
	QSignalBlocker blockMode(drawModeButton_);

	penButton_->setChecked(state.tool == Tool::Pen);
	highlighterButton_->setChecked(state.tool == Tool::Highlighter);
	eraserButton_->setChecked(state.tool == Tool::Eraser);

	const QString colorName = state.color.name(QColor::HexRgb);
	colorButton_->setStyleSheet(QStringLiteral("QPushButton { background-color: %1; color: %2; border: 1px solid #555; "
						   "border-radius: 3px; padding: 2px 6px; }")
					    .arg(colorName, state.color.lightness() < 128 ? QStringLiteral("white")
											  : QStringLiteral("black")));
	colorButton_->setToolTip(QStringLiteral("Choose drawing color (current: %1)").arg(colorName));

	thicknessSpin_->setValue(state.thickness);
	drawModeButton_->setChecked(state.drawingMode);
	drawModeButton_->setText(state.drawingMode ? QStringLiteral("Drawing: On") : QStringLiteral("Drawing: Off"));

	undoButton_->setEnabled(state.canUndo);
	redoButton_->setEnabled(state.canRedo);
	clearButton_->setEnabled(state.canClear);

	const QString undo = state.undoShortcut.isEmpty() ? QStringLiteral("Unassigned") : state.undoShortcut;
	const QString redo = state.redoShortcut.isEmpty() ? QStringLiteral("Unassigned") : state.redoShortcut;
	const QString clear = state.clearShortcut.isEmpty() ? QStringLiteral("Unassigned") : state.clearShortcut;
	undoButton_->setToolTip(QStringLiteral("Undo (%1)").arg(undo));
	redoButton_->setToolTip(QStringLiteral("Redo (%1)").arg(redo));
	clearButton_->setToolTip(QStringLiteral("Clear canvas (%1)").arg(clear));
}

void DrawDock::chooseColor()
{
	QColor color = QColorDialog::getColor(state_.color, this, QStringLiteral("Select Drawing Color"));
	if (!color.isValid())
		return;
	if (callbacks_.setColor)
		callbacks_.setColor(color);
}

} // namespace obsdraw
