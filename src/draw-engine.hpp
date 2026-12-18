#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace obsdraw {

struct Point {
	float x = 0.0f;
	float y = 0.0f;
	float pressure = 1.0f;
};

enum class Tool { Pen, Highlighter, Arrow, Eraser };

/* Colors are packed 0xAABBGGRR, matching OBS's vec4_from_rgba and the
 * vertex color layout used by libobs graphics. */
struct Stroke {
	Tool tool = Tool::Pen;
	uint32_t color = 0xFFFFFFFFu;
	float thickness = 4.0f;
	float opacity = 1.0f;
	std::vector<Point> points;
};

struct Operation {
	std::string name;
	std::vector<Stroke> before;
	std::vector<Stroke> after;
};

/* Boolean history entry points used by the UI and by tests. */
inline uint32_t packColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255)
{
	return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

/* Erases the capsule around segment [a, b] from all strokes. Strokes are
 * split where only a portion of them is erased. `changed` is set to true if
 * anything was erased. */
std::vector<Stroke> eraseStrokesAlongCapsule(const std::vector<Stroke> &strokes, const Point &a, const Point &b, float radius,
					     bool *changed = nullptr);

class DrawingEngine {
public:
	DrawingEngine() = default;

	/* --- GUI-side input ------------------------------------------------ */
	void beginStroke(Tool tool, uint32_t color, float thickness, float opacity, float x, float y, float pressure = 1.0f);
	void addPoint(float x, float y, float pressure = 1.0f);
	/* Updates the end of a two-point stroke (used while dragging an arrow). */
	void moveActiveEndpoint(float x, float y, float pressure = 1.0f);
	bool endStroke();
	void cancelStroke();
	bool strokeActive() const;

	void beginErase(float x, float y, float radius);
	void extendErase(float x, float y);
	bool endErase();
	bool erasingActive() const;

	bool inputActive() const;
	void cancelInput();

	/* --- History ------------------------------------------------------- */
	bool canUndo() const;
	bool canRedo() const;
	bool undo();
	bool redo();
	bool clear();
	bool hasContent() const;

	size_t strokeCount() const;
	size_t undoDepth() const;
	size_t redoDepth() const;

	/* --- Renderer-side snapshots --------------------------------------- */
	uint64_t committedVersion() const;
	uint64_t activeVersion() const;
	std::vector<Stroke> copyStrokes() const;
	std::optional<Stroke> copyActiveStroke() const;
	/* Copies the in-progress stroke into *out, reusing out->points capacity. */
	bool readActiveStroke(Stroke *out) const;

private:
	void pushOperation(const char *name, std::vector<Stroke> before, std::vector<Stroke> after);

	mutable std::mutex mutex_;
	std::vector<Stroke> strokes_;
	std::vector<Operation> history_;
	size_t historyIndex_ = 0;

	bool active_ = false;
	Stroke activeStroke_;

	bool erasing_ = false;
	std::vector<Stroke> eraseBefore_;
	bool eraseChanged_ = false;
	Point eraseLast_;
	float eraseRadius_ = 1.0f;

	uint64_t committedVersion_ = 0;
	uint64_t activeVersion_ = 0;
};

} // namespace obsdraw
