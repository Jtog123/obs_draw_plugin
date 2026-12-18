#include "draw-engine.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace obsdraw {

namespace {

constexpr float kEps = 1e-6f;

struct Vec2 {
	float x = 0.0f;
	float y = 0.0f;
};

inline Vec2 operator+(Vec2 a, Vec2 b)
{
	return {a.x + b.x, a.y + b.y};
}
inline Vec2 operator-(Vec2 a, Vec2 b)
{
	return {a.x - b.x, a.y - b.y};
}
inline Vec2 operator*(Vec2 a, float s)
{
	return {a.x * s, a.y * s};
}
inline float dot(Vec2 a, Vec2 b)
{
	return a.x * b.x + a.y * b.y;
}
inline float lengthSq(Vec2 a)
{
	return dot(a, a);
}

inline Vec2 toVec(const Point &p)
{
	return {p.x, p.y};
}

inline Point lerpPoint(const Point &a, const Point &b, float t)
{
	Point p;
	p.x = a.x + (b.x - a.x) * t;
	p.y = a.y + (b.y - a.y) * t;
	p.pressure = a.pressure + (b.pressure - a.pressure) * t;
	return p;
}

inline float pointSegmentDistanceSq(Vec2 p, Vec2 a, Vec2 b)
{
	Vec2 ab = b - a;
	float len2 = lengthSq(ab);
	if (len2 <= kEps) {
		Vec2 d = p - a;
		return lengthSq(d);
	}
	float t = dot(p - a, ab) / len2;
	t = std::clamp(t, 0.0f, 1.0f);
	Vec2 closest = a + ab * t;
	Vec2 d = p - closest;
	return lengthSq(d);
}

inline float cross2(Vec2 a, Vec2 b)
{
	return a.x * b.y - a.y * b.x;
}

inline bool segmentsIntersect(Vec2 p1, Vec2 p2, Vec2 q1, Vec2 q2)
{
	Vec2 r = p2 - p1;
	Vec2 s = q2 - q1;
	float denom = cross2(r, s);
	float qp = cross2(q1 - p1, r);
	if (std::fabs(denom) <= kEps) {
		if (std::fabs(qp) > kEps)
			return false;
		/* Collinear: check overlap on x or y. */
		float minPx = std::min(p1.x, p2.x), maxPx = std::max(p1.x, p2.x);
		float minQx = std::min(q1.x, q2.x), maxQx = std::max(q1.x, q2.x);
		float minPy = std::min(p1.y, p2.y), maxPy = std::max(p1.y, p2.y);
		float minQy = std::min(q1.y, q2.y), maxQy = std::max(q1.y, q2.y);
		return maxPx >= minQx - kEps && maxQx >= minPx - kEps && maxPy >= minQy - kEps && maxQy >= minPy - kEps;
	}
	float t = cross2(q1 - p1, s) / denom;
	float u = cross2(q1 - p1, r) / denom;
	return t >= -kEps && t <= 1.0f + kEps && u >= -kEps && u <= 1.0f + kEps;
}

inline float segmentSegmentDistanceSq(Vec2 p1, Vec2 p2, Vec2 q1, Vec2 q2)
{
	if (segmentsIntersect(p1, p2, q1, q2))
		return 0.0f;
	float d1 = pointSegmentDistanceSq(p1, q1, q2);
	float d2 = pointSegmentDistanceSq(p2, q1, q2);
	float d3 = pointSegmentDistanceSq(q1, p1, p2);
	float d4 = pointSegmentDistanceSq(q2, p1, p2);
	return std::min(std::min(d1, d2), std::min(d3, d4));
}

struct Interval {
	float lo = 0.0f;
	float hi = 0.0f;
};

void addQuadraticInterval(std::vector<Interval> &out, float A, float B, float C, float tMin, float tMax)
{
	if (A <= kEps) {
		if (C <= 0.0f)
			out.push_back({tMin, tMax});
		return;
	}
	float disc = B * B - 4.0f * A * C;
	if (disc < 0.0f)
		return;
	float sqrtDisc = std::sqrt(disc);
	float t1 = (-B - sqrtDisc) / (2.0f * A);
	float t2 = (-B + sqrtDisc) / (2.0f * A);
	if (t1 > t2)
		std::swap(t1, t2);
	float lo = std::max(tMin, t1);
	float hi = std::min(tMax, t2);
	if (hi - lo > kEps)
		out.push_back({lo, hi});
}

void circleInterval(Vec2 p0, Vec2 d, Vec2 center, float radiusSq, std::vector<Interval> &out)
{
	Vec2 w = p0 - center;
	float A = dot(d, d);
	float B = 2.0f * dot(d, w);
	float C = dot(w, w) - radiusSq;
	addQuadraticInterval(out, A, B, C, 0.0f, 1.0f);
}

void capsuleIntervalsForSegment(Vec2 p0, Vec2 p1, Vec2 a, Vec2 b, float radiusSq, std::vector<Interval> &out)
{
	Vec2 d = p1 - p0;
	circleInterval(p0, d, a, radiusSq, out);
	circleInterval(p0, d, b, radiusSq, out);

	Vec2 ab = b - a;
	float len2 = lengthSq(ab);
	if (len2 <= kEps)
		return;

	float len = std::sqrt(len2);
	Vec2 u = ab * (1.0f / len);
	Vec2 w = p0 - a;

	/* Projection onto the capsule's center segment must be between a and b. */
	float s0 = dot(w, u);
	float ds = dot(d, u);
	float tMin = 0.0f;
	float tMax = 1.0f;
	if (std::fabs(ds) <= kEps) {
		if (s0 < 0.0f || s0 > len)
			return;
	} else {
		float t1 = (0.0f - s0) / ds;
		float t2 = (len - s0) / ds;
		if (t1 > t2)
			std::swap(t1, t2);
		tMin = std::max(tMin, t1);
		tMax = std::min(tMax, t2);
		if (tMax - tMin <= kEps)
			return;
	}

	/* Distance to the infinite line through a-b. */
	Vec2 dPerp = d - u * dot(d, u);
	Vec2 wPerp = w - u * dot(w, u);
	float A = dot(dPerp, dPerp);
	float B = 2.0f * dot(dPerp, wPerp);
	float C = dot(wPerp, wPerp) - radiusSq;
	addQuadraticInterval(out, A, B, C, tMin, tMax);
}

std::vector<Interval> mergeIntervals(std::vector<Interval> intervals)
{
	if (intervals.empty())
		return {};
	std::sort(intervals.begin(), intervals.end(), [](const Interval &l, const Interval &r) { return l.lo < r.lo; });
	std::vector<Interval> merged;
	merged.push_back(intervals[0]);
	for (size_t i = 1; i < intervals.size(); ++i) {
		if (intervals[i].lo <= merged.back().hi + 1e-5f) {
			merged.back().hi = std::max(merged.back().hi, intervals[i].hi);
		} else {
			merged.push_back(intervals[i]);
		}
	}
	return merged;
}

std::vector<Interval> complementIntervals(const std::vector<Interval> &inside)
{
	std::vector<Interval> kept;
	float pos = 0.0f;
	for (const Interval &in : inside) {
		if (in.lo > pos + 1e-5f)
			kept.push_back({pos, in.lo});
		pos = std::max(pos, in.hi);
	}
	if (pos < 1.0f - 1e-5f)
		kept.push_back({pos, 1.0f});
	return kept;
}

/* Erase capsule from a polyline stroke. Returns true if anything changed and
 * writes the resulting strokes (0, 1 or more pieces) into `out`. */
bool erasePolyline(const Stroke &stroke, const Point &aPoint, const Point &bPoint, float radius, std::vector<Stroke> &out)
{
	const std::vector<Point> &pts = stroke.points;
	if (pts.empty())
		return false;

	if (pts.size() == 1) {
		float distSq = pointSegmentDistanceSq(toVec(pts[0]), toVec(aPoint), toVec(bPoint));
		if (distSq <= radius * radius) {
			return true; /* erased entirely */
		}
		out.push_back(stroke);
		return false;
	}

	const float radiusSq = radius * radius;
	bool changed = false;

	/* First pass: detect whether any point of the polyline is inside. */
	for (size_t i = 0; i + 1 < pts.size(); ++i) {
		Vec2 p0 = toVec(pts[i]);
		Vec2 p1 = toVec(pts[i + 1]);
		if (lengthSq(p1 - p0) <= kEps)
			continue;
		std::vector<Interval> inside;
		capsuleIntervalsForSegment(p0, p1, toVec(aPoint), toVec(bPoint), radiusSq, inside);
		inside = mergeIntervals(std::move(inside));
		if (!inside.empty()) {
			changed = true;
			break;
		}
	}
	if (!changed) {
		out.push_back(stroke);
		return false;
	}

	std::vector<std::vector<Point>> pieces;
	std::vector<Point> current;
	bool currentOpen = false;

	auto finishPiece = [&]() {
		if (current.size() >= 2)
			pieces.push_back(current);
		current.clear();
		currentOpen = false;
	};

	for (size_t i = 0; i + 1 < pts.size(); ++i) {
		Vec2 p0 = toVec(pts[i]);
		Vec2 p1 = toVec(pts[i + 1]);
		if (lengthSq(p1 - p0) <= kEps) {
			if (!currentOpen) {
				current.clear();
				current.push_back(pts[i]);
			}
			continue;
		}

		std::vector<Interval> inside;
		capsuleIntervalsForSegment(p0, p1, toVec(aPoint), toVec(bPoint), radiusSq, inside);
		inside = mergeIntervals(std::move(inside));

		if (inside.empty()) {
			/* Entire segment survives. */
			if (!currentOpen) {
				current.clear();
				current.push_back(pts[i]);
			}
			current.push_back(pts[i + 1]);
			currentOpen = true;
			continue;
		}

		std::vector<Interval> kept = complementIntervals(inside);
		if (kept.empty()) {
			finishPiece();
			continue;
		}

		for (const Interval &k : kept) {
			bool startsAtZero = k.lo <= 1e-5f;
			bool endsAtOne = k.hi >= 1.0f - 1e-5f;
			Point pa = lerpPoint(pts[i], pts[i + 1], k.lo);
			Point pb = lerpPoint(pts[i], pts[i + 1], k.hi);

			if (currentOpen && startsAtZero) {
				/* Continue the current piece. */
			} else {
				if (currentOpen || !current.empty())
					finishPiece();
				current.clear();
				current.push_back(startsAtZero ? pts[i] : pa);
				currentOpen = false;
			}

			if (current.empty() || std::fabs(current.back().x - pa.x) > 1e-4f ||
			    std::fabs(current.back().y - pa.y) > 1e-4f)
				current.push_back(pa);

			if (std::fabs(current.back().x - pb.x) > 1e-4f || std::fabs(current.back().y - pb.y) > 1e-4f)
				current.push_back(pb);

			if (endsAtOne) {
				currentOpen = true;
			} else {
				finishPiece();
			}
		}
	}

	if (currentOpen || !current.empty())
		finishPiece();

	for (std::vector<Point> &piece : pieces) {
		if (piece.size() < 2)
			continue;
		Stroke pieceStroke;
		pieceStroke.tool = stroke.tool;
		pieceStroke.color = stroke.color;
		pieceStroke.thickness = stroke.thickness;
		pieceStroke.opacity = stroke.opacity;
		pieceStroke.points = std::move(piece);
		out.push_back(std::move(pieceStroke));
	}

	return true;
}

} // namespace

std::vector<Stroke> eraseStrokesAlongCapsule(const std::vector<Stroke> &strokes, const Point &a, const Point &b, float radius,
					     bool *changed)
{
	bool anyChanged = false;
	std::vector<Stroke> result;
	result.reserve(strokes.size());

	float effectiveRadius = std::max(radius, 0.5f);
	for (const Stroke &stroke : strokes) {
		if (stroke.tool == Tool::Arrow && stroke.points.size() >= 2) {
			/* Arrows are atomic annotations: touching one removes it
			 * completely instead of splitting it into arrow fragments. */
			const Point &p0 = stroke.points.front();
			const Point &p1 = stroke.points.back();
			float distSq = segmentSegmentDistanceSq(toVec(p0), toVec(p1), toVec(a), toVec(b));
			float hitRadius = effectiveRadius + std::max(stroke.thickness * 0.5f, 1.0f) * 1.5f;
			if (distSq <= hitRadius * hitRadius) {
				anyChanged = true;
				continue;
			}
			result.push_back(stroke);
			continue;
		}

		std::vector<Stroke> pieces;
		bool wasChanged = erasePolyline(stroke, a, b, effectiveRadius, pieces);
		if (wasChanged) {
			anyChanged = true;
			for (Stroke &piece : pieces)
				result.push_back(std::move(piece));
		} else {
			result.push_back(stroke);
		}
	}

	if (changed)
		*changed = anyChanged;
	return result;
}

void DrawingEngine::pushOperation(const char *name, std::vector<Stroke> before, std::vector<Stroke> after)
{
	history_.resize(historyIndex_);
	Operation op;
	op.name = name;
	op.before = std::move(before);
	op.after = std::move(after);
	history_.push_back(std::move(op));
	historyIndex_ = history_.size();
}

void DrawingEngine::beginStroke(Tool tool, uint32_t color, float thickness, float opacity, float x, float y, float pressure)
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (active_ || erasing_)
		return;

	active_ = true;
	activeStroke_ = Stroke{};
	activeStroke_.tool = tool;
	activeStroke_.color = color;
	activeStroke_.thickness = std::max(thickness, 0.5f);
	activeStroke_.opacity = std::clamp(opacity, 0.0f, 1.0f);
	activeStroke_.points.push_back(Point{x, y, pressure});
	++activeVersion_;
}

void DrawingEngine::addPoint(float x, float y, float pressure)
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (!active_)
		return;
	Point p{x, y, pressure};
	if (!activeStroke_.points.empty()) {
		const Point &last = activeStroke_.points.back();
		if (std::fabs(last.x - x) < 0.01f && std::fabs(last.y - y) < 0.01f)
			return;
	}
	activeStroke_.points.push_back(p);
	++activeVersion_;
}

void DrawingEngine::moveActiveEndpoint(float x, float y, float pressure)
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (!active_)
		return;
	Point p{x, y, pressure};
	if (activeStroke_.points.empty()) {
		activeStroke_.points.push_back(p);
	} else if (activeStroke_.points.size() == 1) {
		const Point &first = activeStroke_.points.front();
		if (std::fabs(first.x - x) < 0.01f && std::fabs(first.y - y) < 0.01f)
			return;
		activeStroke_.points.push_back(p);
	} else {
		activeStroke_.points.back() = p;
	}
	++activeVersion_;
}

bool DrawingEngine::endStroke()
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (!active_)
		return false;

	active_ = false;
	++activeVersion_;

	Stroke finished = std::move(activeStroke_);
	activeStroke_ = Stroke{};
	if (finished.points.empty())
		return false;
	/* An arrow needs a start and an end point; a plain click is discarded. */
	if (finished.tool == Tool::Arrow && finished.points.size() < 2)
		return false;

	std::vector<Stroke> before = strokes_;
	strokes_.push_back(std::move(finished));
	std::vector<Stroke> after = strokes_;
	pushOperation("Draw", std::move(before), std::move(after));
	++committedVersion_;
	return true;
}

void DrawingEngine::cancelStroke()
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (!active_)
		return;
	active_ = false;
	activeStroke_ = Stroke{};
	++activeVersion_;
}

bool DrawingEngine::strokeActive() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return active_;
}

bool DrawingEngine::erasingActive() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return erasing_;
}

bool DrawingEngine::inputActive() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return active_ || erasing_;
}

void DrawingEngine::cancelInput()
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (active_) {
		active_ = false;
		activeStroke_ = Stroke{};
		++activeVersion_;
	}
	if (erasing_) {
		erasing_ = false;
		if (eraseChanged_ && !eraseBefore_.empty()) {
			strokes_ = std::move(eraseBefore_);
			++committedVersion_;
		}
		eraseBefore_.clear();
		eraseChanged_ = false;
	}
}

void DrawingEngine::beginErase(float x, float y, float radius)
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (active_ || erasing_)
		return;

	erasing_ = true;
	eraseBefore_ = strokes_;
	eraseChanged_ = false;
	eraseLast_ = Point{x, y, 1.0f};
	eraseRadius_ = std::max(radius, 0.5f);

	bool changed = false;
	strokes_ = eraseStrokesAlongCapsule(strokes_, eraseLast_, eraseLast_, eraseRadius_, &changed);
	if (changed) {
		eraseChanged_ = true;
		++committedVersion_;
	}
}

void DrawingEngine::extendErase(float x, float y)
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (!erasing_)
		return;

	Point next{x, y, 1.0f};
	if (std::fabs(next.x - eraseLast_.x) < 0.01f && std::fabs(next.y - eraseLast_.y) < 0.01f)
		return;

	bool changed = false;
	strokes_ = eraseStrokesAlongCapsule(strokes_, eraseLast_, next, eraseRadius_, &changed);
	eraseLast_ = next;
	if (changed) {
		eraseChanged_ = true;
		++committedVersion_;
	}
}

bool DrawingEngine::endErase()
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (!erasing_)
		return false;

	erasing_ = false;
	if (!eraseChanged_) {
		eraseBefore_.clear();
		return false;
	}

	std::vector<Stroke> before = std::move(eraseBefore_);
	eraseBefore_.clear();
	std::vector<Stroke> after = strokes_;
	pushOperation("Erase", std::move(before), std::move(after));
	eraseChanged_ = false;
	return true;
}

bool DrawingEngine::canUndo() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return !active_ && !erasing_ && historyIndex_ > 0;
}

bool DrawingEngine::canRedo() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return !active_ && !erasing_ && historyIndex_ < history_.size();
}

bool DrawingEngine::undo()
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (active_ || erasing_ || historyIndex_ == 0)
		return false;
	--historyIndex_;
	strokes_ = history_[historyIndex_].before;
	++committedVersion_;
	return true;
}

bool DrawingEngine::redo()
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (active_ || erasing_ || historyIndex_ >= history_.size())
		return false;
	strokes_ = history_[historyIndex_].after;
	++historyIndex_;
	++committedVersion_;
	return true;
}

bool DrawingEngine::clear()
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (active_ || erasing_ || strokes_.empty())
		return false;
	std::vector<Stroke> before = strokes_;
	strokes_.clear();
	std::vector<Stroke> after;
	pushOperation("Clear", std::move(before), std::move(after));
	++committedVersion_;
	return true;
}

bool DrawingEngine::hasContent() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return !strokes_.empty() || (active_ && !activeStroke_.points.empty());
}

size_t DrawingEngine::strokeCount() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return strokes_.size();
}

size_t DrawingEngine::undoDepth() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return historyIndex_;
}

size_t DrawingEngine::redoDepth() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return history_.size() - historyIndex_;
}

uint64_t DrawingEngine::committedVersion() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return committedVersion_;
}

uint64_t DrawingEngine::activeVersion() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return activeVersion_;
}

std::vector<Stroke> DrawingEngine::copyStrokes() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return strokes_;
}

std::optional<Stroke> DrawingEngine::copyActiveStroke() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (!active_)
		return std::nullopt;
	return activeStroke_;
}

bool DrawingEngine::readActiveStroke(Stroke *out) const
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (!active_ || !out) {
		if (out)
			out->points.clear();
		return false;
	}
	out->tool = activeStroke_.tool;
	out->color = activeStroke_.color;
	out->thickness = activeStroke_.thickness;
	out->opacity = activeStroke_.opacity;
	out->points.assign(activeStroke_.points.begin(), activeStroke_.points.end());
	return true;
}

} // namespace obsdraw
