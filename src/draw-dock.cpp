#include "draw-dock.hpp"

#include <QButtonGroup>
#include <QColorDialog>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

namespace obsdraw {

namespace {
constexpr int kPresetSizes[] = {2, 4, 8, 16, 24, 40};

QToolButton *makeToolButton(QWidget *parent, const QString &text, const QString &tooltip)
{
	auto *button = new QToolButton(parent);
	button->setText(text);
	button->setToolTip(tooltip);
	button->setCheckable(true);
	button->setAutoRaise(true);
	button->setToolButtonStyle(Qt::ToolButtonTextOnly);
	return button;
}
} // namespace

bool DrawDock::event(QEvent *event)
{
	if (event->type() == QEvent::Show) {
		if (callbacks_.visibilityChanged)
			callbacks_.visibilityChanged(true);
	} else if (event->type() == QEvent::Hide) {
		if (callbacks_.visibilityChanged)
			callbacks_.visibilityChanged(false);
	}
	return QWidget::event(event);
}

DrawDock::DrawDock(Callbacks callbacks, QWidget *parent) : QWidget(parent), callbacks_(std::move(callbacks))
{
	setObjectName(QStringLiteral("obsDrawDockRoot"));

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 4, 6, 4);
	layout->setSpacing(3);

	/* Row 1: tools + color. Fits comfortably in a narrow side dock. */
	auto *toolRow = new QHBoxLayout();
	toolRow->setSpacing(3);

	toolGroup_ = new QButtonGroup(this);
	toolGroup_->setExclusive(true);

	auto addTool = [&](const QString &text, const QString &tooltip, Tool tool) {
		auto *button = makeToolButton(this, text, tooltip);
		toolRow->addWidget(button);
		toolGroup_->addButton(button, (int)tool);
		QObject::connect(button, &QToolButton::clicked, this, [this, tool]() {
			if (callbacks_.setTool)
				callbacks_.setTool(tool);
		});
		return button;
	};

	penButton_ = addTool(QStringLiteral("Pen"), QStringLiteral("Pen: solid freehand annotation"), Tool::Pen);
	highlighterButton_ = addTool(QStringLiteral("Highlighter"),
				     QStringLiteral("Highlighter: semi-transparent marker (starts at 16 px in yellow)"),
				     Tool::Highlighter);
	arrowButton_ = addTool(QStringLiteral("Arrow"), QStringLiteral("Arrow: drag from start to tip to point at something"),
			       Tool::Arrow);
	eraserButton_ = addTool(QStringLiteral("Eraser"), QStringLiteral("Eraser: remove strokes (starts at 24 px)"),
				Tool::Eraser);

	colorButton_ = new QPushButton(QStringLiteral("Color"), this);
	colorButton_->setToolTip(QStringLiteral("Choose drawing color"));
	colorButton_->setMinimumWidth(44);
	toolRow->addWidget(colorButton_);
	QObject::connect(colorButton_, &QPushButton::clicked, this, [this]() { chooseColor(); });
	toolRow->addStretch(1);
	layout->addLayout(toolRow);

	/* Row 2: quick size presets + exact size. */
	auto *sizeRow = new QHBoxLayout();
	sizeRow->setSpacing(3);

	auto *sizeLabel = new QLabel(QStringLiteral("Size"), this);
	sizeRow->addWidget(sizeLabel);

	presetGroup_ = new QButtonGroup(this);
	presetGroup_->setExclusive(true);
	for (int size : kPresetSizes) {
		auto *button = makeToolButton(this, QString::number(size),
					      QStringLiteral("%1 px pen/stroke size (one click)").arg(size));
		button->setMinimumWidth(24);
		sizeRow->addWidget(button);
		presetButtons_.append(button);
		presetGroup_->addButton(button, size);
		QObject::connect(button, &QToolButton::clicked, this, [this, size]() {
			if (callbacks_.setThickness)
				callbacks_.setThickness(size);
		});
	}

	thicknessSpin_ = new QSpinBox(this);
	thicknessSpin_->setRange(1, 100);
	thicknessSpin_->setValue(4);
	thicknessSpin_->setSuffix(QStringLiteral(" px"));
	thicknessSpin_->setToolTip(QStringLiteral("Exact stroke thickness in canvas pixels"));
	thicknessSpin_->setMinimumWidth(64);
	sizeRow->addWidget(thicknessSpin_);
	sizeRow->addStretch(1);
	layout->addLayout(sizeRow);
	QObject::connect(thicknessSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value) {
		if (callbacks_.setThickness)
			callbacks_.setThickness(value);
	});

	/* Row 3: history + drawing mode. */
	auto *actionRow = new QHBoxLayout();
	actionRow->setSpacing(3);

	undoButton_ = makeToolButton(this, QStringLiteral("Undo"), QStringLiteral("Undo"));
	redoButton_ = makeToolButton(this, QStringLiteral("Redo"), QStringLiteral("Redo"));
	clearButton_ = makeToolButton(this, QStringLiteral("Clear"), QStringLiteral("Clear canvas"));
	actionRow->addWidget(undoButton_);
	actionRow->addWidget(redoButton_);
	actionRow->addWidget(clearButton_);

	QObject::connect(undoButton_, &QToolButton::clicked, this, [this]() {
		if (callbacks_.undo)
			callbacks_.undo();
	});
	QObject::connect(redoButton_, &QToolButton::clicked, this, [this]() {
		if (callbacks_.redo)
			callbacks_.redo();
	});
	QObject::connect(clearButton_, &QToolButton::clicked, this, [this]() {
		if (callbacks_.clear)
			callbacks_.clear();
	});

	actionRow->addStretch(1);

	drawModeButton_ = new QToolButton(this);
	drawModeButton_->setText(QStringLiteral("Draw: Off"));
	drawModeButton_->setToolTip(
		QStringLiteral("Drawing mode: when on, mouse/pen input over the OBS preview draws on the canvas; turns off when the dock closes"));
	drawModeButton_->setCheckable(true);
	drawModeButton_->setChecked(false);
	drawModeButton_->setAutoRaise(true);
	drawModeButton_->setToolButtonStyle(Qt::ToolButtonTextOnly);
	drawModeButton_->setMinimumWidth(70);
	actionRow->addWidget(drawModeButton_);
	QObject::connect(drawModeButton_, &QToolButton::clicked, this, [this](bool checked) {
		if (callbacks_.setDrawingMode)
			callbacks_.setDrawingMode(checked);
	});

	layout->addLayout(actionRow);
	layout->addStretch(0);

	applyState(state_);
}

void DrawDock::syncPresetSelection(int thickness)
{
	QSignalBlocker groupBlock(presetGroup_);
	bool matched = false;
	for (QToolButton *button : presetButtons_) {
		QSignalBlocker block(button);
		const bool isMatch = button->text().toInt() == thickness;
		button->setChecked(isMatch);
		matched = matched || isMatch;
	}
	if (!matched) {
		/* QButtonGroup requires exclusive off to clear the current check. */
		presetGroup_->setExclusive(false);
		for (QToolButton *button : presetButtons_) {
			QSignalBlocker block(button);
			button->setChecked(false);
		}
		presetGroup_->setExclusive(true);
	}
	(void)groupBlock;
}

void DrawDock::applyState(const DockState &state)
{
	state_ = state;

	QSignalBlocker blockPen(penButton_);
	QSignalBlocker blockHighlighter(highlighterButton_);
	QSignalBlocker blockArrow(arrowButton_);
	QSignalBlocker blockEraser(eraserButton_);
	QSignalBlocker blockSpin(thicknessSpin_);
	QSignalBlocker blockMode(drawModeButton_);

	penButton_->setChecked(state.tool == Tool::Pen);
	highlighterButton_->setChecked(state.tool == Tool::Highlighter);
	arrowButton_->setChecked(state.tool == Tool::Arrow);
	eraserButton_->setChecked(state.tool == Tool::Eraser);

	const bool colorUsed = state.tool != Tool::Eraser;
	colorButton_->setEnabled(colorUsed);
	const QString colorName = state.color.name(QColor::HexRgb);
	colorButton_->setStyleSheet(QStringLiteral("QPushButton { background-color: %1; color: %2; border: 1px solid #555; "
						   "border-radius: 3px; padding: 2px 6px; }")
					    .arg(colorName, state.color.lightness() < 128 ? QStringLiteral("white")
											  : QStringLiteral("black")));
	colorButton_->setToolTip(colorUsed ? QStringLiteral("Choose drawing color (current: %1)").arg(colorName)
					   : QStringLiteral("Eraser does not use a color"));

	thicknessSpin_->setValue(state.thickness);
	syncPresetSelection(state.thickness);

	drawModeButton_->setChecked(state.drawingMode);
	drawModeButton_->setText(state.drawingMode ? QStringLiteral("Draw: On") : QStringLiteral("Draw: Off"));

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
