#include "draw-engine.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace obsdraw;

namespace {

int g_failures = 0;

#define CHECK(cond)                                                                                    \
	do {                                                                                           \
		if (!(cond)) {                                                                         \
			std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
			++g_failures;                                                                  \
		}                                                                                      \
	} while (0)

#define CHECK_NEAR(a, b, eps)                                                                          \
	do {                                                                                           \
		if (std::fabs((double)(a) - (double)(b)) > (eps)) {                                    \
			std::fprintf(stderr, "FAIL %s:%d: %s (%.4f) != %s (%.4f)\n", __FILE__,         \
				     __LINE__, #a, (double)(a), #b, (double)(b));                      \
			++g_failures;                                                                  \
		}                                                                                      \
	} while (0)

void addStroke(DrawingEngine &engine, float x0, float y0, float x1, float y1, Tool tool = Tool::Pen,
	       uint32_t color = 0xFFFF0000u, float thickness = 4.0f, float opacity = 1.0f)
{
	engine.beginStroke(tool, color, thickness, opacity, x0, y0);
	engine.addPoint((x0 + x1) * 0.5f, (y0 + y1) * 0.5f);
	engine.addPoint(x1, y1);
	CHECK(engine.endStroke());
}

void testDrawAndUndoRedo()
{
	DrawingEngine engine;
	for (int i = 0; i < 5; ++i)
		addStroke(engine, 10.0f * i, 10.0f, 10.0f * i + 5.0f, 50.0f);

	CHECK(engine.strokeCount() == 5);
	CHECK(engine.undoDepth() == 5);
	CHECK(engine.redoDepth() == 0);

	for (int i = 0; i < 5; ++i)
		CHECK(engine.undo());
	CHECK(engine.strokeCount() == 0);
	CHECK(!engine.canUndo());
	CHECK(engine.redoDepth() == 5);

	for (int i = 0; i < 5; ++i)
		CHECK(engine.redo());
	CHECK(engine.strokeCount() == 5);
	CHECK(!engine.canRedo());
	CHECK(engine.undoDepth() == 5);

	/* Undo twice, draw a new stroke: redo history must be discarded. */
	CHECK(engine.undo());
	CHECK(engine.undo());
	CHECK(engine.strokeCount() == 3);
	CHECK(engine.redoDepth() == 2);
	addStroke(engine, 200.0f, 200.0f, 260.0f, 260.0f);
	CHECK(engine.strokeCount() == 4);
	CHECK(engine.redoDepth() == 0);
	CHECK(!engine.redo());
	CHECK(engine.undoDepth() == 4);
}

void testActiveStrokeAndCancel()
{
	DrawingEngine engine;
	engine.beginStroke(Tool::Pen, 0xFFFFFFFFu, 3.0f, 1.0f, 0.0f, 0.0f);
	engine.addPoint(10.0f, 10.0f);
	CHECK(engine.strokeCount() == 0);
	CHECK(engine.hasContent());
	CHECK(engine.inputActive());
	CHECK(!engine.undo());
	CHECK(!engine.clear());
	engine.cancelStroke();
	CHECK(!engine.inputActive());
	CHECK(!engine.hasContent());
	CHECK(engine.strokeCount() == 0);
	CHECK(engine.undoDepth() == 0);

	/* Single click becomes a dot stroke. */
	engine.beginStroke(Tool::Highlighter, 0xFF00FFFFu, 8.0f, 0.35f, 40.0f, 50.0f);
	CHECK(engine.endStroke());
	CHECK(engine.strokeCount() == 1);
	auto strokes = engine.copyStrokes();
	CHECK(strokes.size() == 1);
	CHECK(strokes[0].points.size() == 1);
	CHECK(strokes[0].tool == Tool::Highlighter);
	CHECK_NEAR(strokes[0].opacity, 0.35f, 1e-4);
}

void testClearUndo()
{
	DrawingEngine engine;
	addStroke(engine, 0.0f, 0.0f, 100.0f, 0.0f);
	addStroke(engine, 0.0f, 10.0f, 100.0f, 10.0f);
	CHECK(engine.strokeCount() == 2);

	CHECK(engine.clear());
	CHECK(engine.strokeCount() == 0);
	CHECK(engine.canUndo());
	CHECK(engine.canRedo() == false);
	CHECK(!engine.clear()); /* nothing left to clear */

	CHECK(engine.undo());
	CHECK(engine.strokeCount() == 2);
	CHECK(engine.redo());
	CHECK(engine.strokeCount() == 0);
	CHECK(engine.undo());
	CHECK(engine.strokeCount() == 2);
}

void testEraseGeometrySplit()
{
	Stroke stroke;
	stroke.tool = Tool::Pen;
	stroke.color = 0xFFFFFFFFu;
	stroke.thickness = 4.0f;
	stroke.opacity = 1.0f;
	for (int x = 0; x <= 100; x += 25)
		stroke.points.push_back(Point{(float)x, 50.0f, 1.0f});

	bool changed = false;
	std::vector<Stroke> result = eraseStrokesAlongCapsule({stroke}, Point{50.0f, 50.0f, 1.0f}, Point{50.0f, 50.0f, 1.0f}, 10.0f,
							     &changed);
	CHECK(changed);
	CHECK(result.size() == 2);
	if (result.size() == 2) {
		float leftMax = -1e9f, rightMin = 1e9f;
		for (const Point &p : result[0].points)
			leftMax = std::max(leftMax, p.x);
		for (const Point &p : result[1].points)
			rightMin = std::min(rightMin, p.x);
		CHECK(leftMax <= 40.01f);
		CHECK(rightMin >= 59.99f);
		CHECK(std::fabs(result[0].points.front().x - 0.0f) < 0.01f);
		CHECK(std::fabs(result[1].points.back().x - 100.0f) < 0.01f);
	}

	/* A large radius removes the stroke entirely. */
	changed = false;
	result = eraseStrokesAlongCapsule({stroke}, Point{50.0f, 50.0f, 1.0f}, Point{50.0f, 50.0f, 1.0f}, 500.0f, &changed);
	CHECK(changed);
	CHECK(result.empty());

	/* Eraser away from the stroke leaves it untouched. */
	changed = false;
	result = eraseStrokesAlongCapsule({stroke}, Point{50.0f, 500.0f, 1.0f}, Point{50.0f, 600.0f, 1.0f}, 5.0f, &changed);
	CHECK(!changed);
	CHECK(result.size() == 1);
}

void testEraseSegmentAndUndo()
{
	DrawingEngine engine;
	Stroke stroke;
	stroke.tool = Tool::Pen;
	stroke.color = 0xFFFFFFFFu;
	stroke.thickness = 4.0f;
	for (int x = 0; x <= 100; x += 10)
		stroke.points.push_back(Point{(float)x, 50.0f, 1.0f});

	engine.beginStroke(stroke.tool, stroke.color, stroke.thickness, 1.0f, 0.0f, 50.0f);
	for (size_t i = 1; i < stroke.points.size(); ++i)
		engine.addPoint(stroke.points[i].x, stroke.points[i].y);
	CHECK(engine.endStroke());
	CHECK(engine.strokeCount() == 1);
	size_t baseUndo = engine.undoDepth();

	/* Eraser stroke perpendicular across the middle of the drawn stroke. */
	engine.beginErase(50.0f, 20.0f, 8.0f);
	engine.extendErase(50.0f, 80.0f);
	CHECK(engine.endErase());
	CHECK(engine.strokeCount() == 2);
	CHECK(engine.undoDepth() == baseUndo + 1);

	auto split = engine.copyStrokes();
	CHECK(split.size() == 2);
	if (split.size() == 2) {
		float leftMax = -1e9f, rightMin = 1e9f;
		for (const Point &p : split[0].points)
			leftMax = std::max(leftMax, p.x);
		for (const Point &p : split[1].points)
			rightMin = std::min(rightMin, p.x);
		CHECK(leftMax <= 42.01f);
		CHECK(rightMin >= 57.99f);
	}

	/* Undo erasure: original single stroke restored. */
	CHECK(engine.undo());
	CHECK(engine.strokeCount() == 1);
	auto restored = engine.copyStrokes();
	CHECK(restored.size() == 1);
	if (!restored.empty())
		CHECK(restored[0].points.size() == stroke.points.size());

	/* Redo erasure. */
	CHECK(engine.redo());
	CHECK(engine.strokeCount() == 2);

	/* Erase without touching anything is not recorded. */
	DrawingEngine other;
	addStroke(other, 0.0f, 0.0f, 10.0f, 10.0f);
	size_t depthBefore = other.undoDepth();
	other.beginErase(300.0f, 300.0f, 5.0f);
	other.extendErase(320.0f, 300.0f);
	CHECK(!other.endErase());
	CHECK(other.undoDepth() == depthBefore);
	CHECK(other.strokeCount() == 1);
}

void testEraseDotAndUndo()
{
	DrawingEngine engine;
	engine.beginStroke(Tool::Pen, 0xFFFFFFFFu, 6.0f, 1.0f, 25.0f, 25.0f);
	CHECK(engine.endStroke());
	CHECK(engine.strokeCount() == 1);

	engine.beginErase(25.0f, 25.0f, 5.0f);
	CHECK(engine.endErase());
	CHECK(engine.strokeCount() == 0);
	CHECK(engine.undo());
	CHECK(engine.strokeCount() == 1);
}

void testHighlighterAndColorProperties()
{
	DrawingEngine engine;
	addStroke(engine, 0.0f, 0.0f, 30.0f, 30.0f, Tool::Highlighter, packColor(10, 20, 30, 255), 12.0f, 0.35f);
	auto strokes = engine.copyStrokes();
	CHECK(strokes.size() == 1);
	if (!strokes.empty()) {
		CHECK(strokes[0].tool == Tool::Highlighter);
		CHECK(strokes[0].color == packColor(10, 20, 30, 255));
		CHECK_NEAR(strokes[0].thickness, 12.0f, 1e-4);
		CHECK_NEAR(strokes[0].opacity, 0.35f, 1e-4);
	}
}

void testArrowTool()
{
	DrawingEngine engine;
	engine.beginStroke(Tool::Arrow, 0xFFFF0000u, 4.0f, 1.0f, 10.0f, 10.0f);
	engine.moveActiveEndpoint(50.0f, 30.0f);
	engine.moveActiveEndpoint(100.0f, 50.0f);
	CHECK(engine.endStroke());
	CHECK(engine.strokeCount() == 1);
	auto strokes = engine.copyStrokes();
	CHECK(strokes.size() == 1);
	if (!strokes.empty()) {
		CHECK(strokes[0].tool == Tool::Arrow);
		CHECK(strokes[0].points.size() == 2);
		CHECK_NEAR(strokes[0].points[0].x, 10.0f, 1e-4);
		CHECK_NEAR(strokes[0].points[1].x, 100.0f, 1e-4);
		CHECK_NEAR(strokes[0].points[1].y, 50.0f, 1e-4);
	}

	/* A click without drag must not create an invisible arrow. */
	engine.beginStroke(Tool::Arrow, 0xFFFF0000u, 4.0f, 1.0f, 20.0f, 20.0f);
	CHECK(!engine.endStroke());
	CHECK(engine.strokeCount() == 1);

	/* Erasing any part of an arrow removes the whole arrow. */
	Stroke arrow;
	arrow.tool = Tool::Arrow;
	arrow.thickness = 4.0f;
	arrow.points = {Point{0.0f, 0.0f, 1.0f}, Point{100.0f, 0.0f, 1.0f}};
	bool changed = false;
	auto result = eraseStrokesAlongCapsule({arrow}, Point{50.0f, 0.0f, 1.0f}, Point{50.0f, 0.0f, 1.0f}, 5.0f, &changed);
	CHECK(changed);
	CHECK(result.empty());
	changed = false;
	result = eraseStrokesAlongCapsule({arrow}, Point{50.0f, 200.0f, 1.0f}, Point{50.0f, 220.0f, 1.0f}, 5.0f, &changed);
	CHECK(!changed);
	CHECK(result.size() == 1);
}

} // namespace

int main()
{
	testDrawAndUndoRedo();
	testActiveStrokeAndCancel();
	testClearUndo();
	testEraseGeometrySplit();
	testEraseSegmentAndUndo();
	testEraseDotAndUndo();
	testHighlighterAndColorProperties();
	testArrowTool();

	if (g_failures == 0) {
		std::printf("All drawing engine tests passed.\n");
		return 0;
	}
	std::fprintf(stderr, "%d test assertion(s) failed.\n", g_failures);
	return 1;
}
