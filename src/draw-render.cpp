#include "draw-render.hpp"

#include "draw-engine.hpp"

#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/vec3.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>

namespace obsdraw {

namespace {

std::mutex g_engineMutex;
std::shared_ptr<DrawingEngine> g_engine;

constexpr const char *kSourceId = "obs-draw-source";
constexpr const char *kSourceName = "OBS Draw Overlay";

inline uint32_t applyOpacity(uint32_t color, float opacity)
{
	uint32_t alpha = (color >> 24) & 0xFFu;
	alpha = (uint32_t)std::lround((float)alpha * std::clamp(opacity, 0.0f, 1.0f));
	return (color & 0x00FFFFFFu) | (alpha << 24);
}

inline void appendVertex(std::vector<vec3> &positions, std::vector<uint32_t> &colors, float x, float y, uint32_t color)
{
	vec3 v;
	vec3_set(&v, x, y, 0.0f);
	positions.push_back(v);
	colors.push_back(color);
}

void appendDisc(std::vector<vec3> &positions, std::vector<uint32_t> &colors, float cx, float cy, float radius, uint32_t color)
{
	constexpr int kSegments = 16;
	for (int i = 0; i < kSegments; ++i) {
		float a0 = (float)i * (2.0f * 3.14159265358979323846f / kSegments);
		float a1 = (float)(i + 1) * (2.0f * 3.14159265358979323846f / kSegments);
		appendVertex(positions, colors, cx, cy, color);
		appendVertex(positions, colors, cx + std::cos(a0) * radius, cy + std::sin(a0) * radius, color);
		appendVertex(positions, colors, cx + std::cos(a1) * radius, cy + std::sin(a1) * radius, color);
	}
}

void appendArrowGeometry(const Stroke &stroke, std::vector<vec3> &positions, std::vector<uint32_t> &colors)
{
	if (stroke.points.size() < 2)
		return;
	const Point &a = stroke.points.front();
	const Point &b = stroke.points.back();
	float dx = b.x - a.x;
	float dy = b.y - a.y;
	float len = std::sqrt(dx * dx + dy * dy);
	if (len < 1.5f)
		return;

	const uint32_t color = applyOpacity(stroke.color, stroke.opacity);
	const float ux = dx / len;
	const float uy = dy / len;
	const float nx = -uy;
	const float ny = ux;
	const float halfWidth = std::max(stroke.thickness * 0.5f, 0.75f);

	float headLen = std::min(len * 0.55f, std::max(stroke.thickness * 4.0f, 14.0f));
	headLen = std::max(headLen, 2.0f);
	float headHalfWidth = std::max(headLen * 0.55f, halfWidth * 2.0f);

	float baseX = b.x - ux * headLen;
	float baseY = b.y - uy * headLen;

	/* Shaft quad. */
	float aLx = a.x + nx * halfWidth, aLy = a.y + ny * halfWidth;
	float aRx = a.x - nx * halfWidth, aRy = a.y - ny * halfWidth;
	float bLx = baseX + nx * halfWidth, bLy = baseY + ny * halfWidth;
	float bRx = baseX - nx * halfWidth, bRy = baseY - ny * halfWidth;

	appendVertex(positions, colors, aLx, aLy, color);
	appendVertex(positions, colors, aRx, aRy, color);
	appendVertex(positions, colors, bLx, bLy, color);

	appendVertex(positions, colors, aRx, aRy, color);
	appendVertex(positions, colors, bRx, bRy, color);
	appendVertex(positions, colors, bLx, bLy, color);

	/* Arrow head triangle. */
	float hLx = baseX + nx * headHalfWidth, hLy = baseY + ny * headHalfWidth;
	float hRx = baseX - nx * headHalfWidth, hRy = baseY - ny * headHalfWidth;
	appendVertex(positions, colors, b.x, b.y, color);
	appendVertex(positions, colors, hLx, hLy, color);
	appendVertex(positions, colors, hRx, hRy, color);
}

struct Offset {
	float lx = 0.0f, ly = 0.0f;
	float rx = 0.0f, ry = 0.0f;
};

/* Builds a continuous triangle ribbon along the stroke centerline. Using one
 * ribbon (instead of overlapping quads/discs) keeps semi-transparent
 * highlighter strokes from darkening at joints. Scratch buffers are reused
 * across frames so mouse movement does not allocate. */
void buildStrokeGeometry(const Stroke &stroke, std::vector<vec3> &positions, std::vector<uint32_t> &colors,
			 std::vector<Point> &pts, std::vector<Offset> &offsets)
{
	if (stroke.points.empty() || stroke.tool == Tool::Eraser)
		return;

	if (stroke.tool == Tool::Arrow) {
		appendArrowGeometry(stroke, positions, colors);
		return;
	}

	const uint32_t color = applyOpacity(stroke.color, stroke.opacity);
	const float halfWidth = std::max(stroke.thickness * 0.5f, 0.25f);

	pts.clear();
	for (const Point &p : stroke.points) {
		if (!pts.empty()) {
			const Point &last = pts.back();
			if (std::fabs(last.x - p.x) < 0.25f && std::fabs(last.y - p.y) < 0.25f)
				continue;
		}
		pts.push_back(p);
	}

	if (pts.empty())
		return;

	if (pts.size() == 1) {
		appendDisc(positions, colors, pts[0].x, pts[0].y, halfWidth, color);
		return;
	}

	offsets.resize(pts.size());

	auto segmentNormal = [&](size_t i) {
		/* Direction from pts[i] to pts[i+1]. */
		float dx = pts[i + 1].x - pts[i].x;
		float dy = pts[i + 1].y - pts[i].y;
		float len = std::sqrt(dx * dx + dy * dy);
		if (len < 1e-6f)
			return std::pair<float, float>{0.0f, 1.0f};
		return std::pair<float, float>{-dy / len, dx / len};
	};

	for (size_t i = 0; i < pts.size(); ++i) {
		float nx = 0.0f, ny = 0.0f;
		if (i == 0) {
			auto n = segmentNormal(0);
			nx = n.first;
			ny = n.second;
		} else if (i + 1 == pts.size()) {
			auto n = segmentNormal(pts.size() - 2);
			nx = n.first;
			ny = n.second;
		} else {
			auto n1 = segmentNormal(i - 1);
			auto n2 = segmentNormal(i);
			float mx = n1.first + n2.first;
			float my = n1.second + n2.second;
			float mlen = std::sqrt(mx * mx + my * my);
			if (mlen < 1e-5f) {
				nx = n1.first;
				ny = n1.second;
			} else {
				mx /= mlen;
				my /= mlen;
				float cosHalf = std::max(mx * n1.first + my * n1.second, 0.25f);
				float scale = halfWidth / cosHalf;
				offsets[i].lx = pts[i].x + mx * scale;
				offsets[i].ly = pts[i].y + my * scale;
				offsets[i].rx = pts[i].x - mx * scale;
				offsets[i].ry = pts[i].y - my * scale;
				continue;
			}
		}
		offsets[i].lx = pts[i].x + nx * halfWidth;
		offsets[i].ly = pts[i].y + ny * halfWidth;
		offsets[i].rx = pts[i].x - nx * halfWidth;
		offsets[i].ry = pts[i].y - ny * halfWidth;
	}

	for (size_t i = 0; i + 1 < pts.size(); ++i) {
		const Offset &a = offsets[i];
		const Offset &b = offsets[i + 1];
		appendVertex(positions, colors, a.lx, a.ly, color);
		appendVertex(positions, colors, a.rx, a.ry, color);
		appendVertex(positions, colors, b.lx, b.ly, color);

		appendVertex(positions, colors, a.rx, a.ry, color);
		appendVertex(positions, colors, b.rx, b.ry, color);
		appendVertex(positions, colors, b.lx, b.ly, color);
	}
}

struct GpuBuffer {
	gs_vertbuffer_t *vb = nullptr;
	uint32_t capacity = 0;
};

void destroyGpuBuffer(GpuBuffer &buffer)
{
	if (buffer.vb) {
		gs_vertexbuffer_destroy(buffer.vb);
		buffer.vb = nullptr;
	}
	buffer.capacity = 0;
}

void ensureCapacity(GpuBuffer &buffer, uint32_t needed)
{
	if (buffer.vb && buffer.capacity >= needed)
		return;

	uint32_t oldCapacity = buffer.capacity;
	destroyGpuBuffer(buffer);
	uint32_t capacity = std::max<uint32_t>(needed, std::max<uint32_t>(oldCapacity * 2, 1024));

	struct gs_vb_data *vbd = gs_vbdata_create();
	vbd->num = capacity;
	vbd->points = (struct vec3 *)bmalloc(sizeof(struct vec3) * capacity);
	vbd->colors = (uint32_t *)bmalloc(sizeof(uint32_t) * capacity);
	memset(vbd->points, 0, sizeof(struct vec3) * capacity);
	memset(vbd->colors, 0, sizeof(uint32_t) * capacity);
	buffer.vb = gs_vertexbuffer_create(vbd, GS_DYNAMIC);
	buffer.capacity = buffer.vb ? capacity : 0;
}

void uploadGpuBuffer(GpuBuffer &buffer, const std::vector<vec3> &positions, const std::vector<uint32_t> &colors,
		     uint32_t &count)
{
	count = (uint32_t)positions.size();
	if (count == 0 || count != colors.size())
		return;

	ensureCapacity(buffer, count);
	if (!buffer.vb) {
		count = 0;
		return;
	}

	struct gs_vb_data *vbd = gs_vertexbuffer_get_data(buffer.vb);
	if (!vbd || !vbd->points || !vbd->colors) {
		count = 0;
		return;
	}
	memcpy(vbd->points, positions.data(), sizeof(vec3) * count);
	memcpy(vbd->colors, colors.data(), sizeof(uint32_t) * count);
	gs_vertexbuffer_flush(buffer.vb);
}

struct DrawSourceData {
	std::shared_ptr<DrawingEngine> engine;

	GpuBuffer committedBuffer;
	GpuBuffer activeBuffer;
	uint32_t committedCount = 0;
	uint32_t activeCount = 0;
	uint64_t lastCommittedVersion = ~0ull;
	uint64_t lastActiveVersion = ~0ull;

	std::vector<vec3> positions;
	std::vector<uint32_t> colors;
	std::vector<Point> geometryPoints;
	std::vector<Offset> geometryOffsets;
	Stroke activeStroke;
};

const char *draw_source_get_name(void *)
{
	return kSourceName;
}

void *draw_source_create(obs_data_t *, obs_source_t *)
{
	auto *data = new DrawSourceData();
	{
		std::lock_guard<std::mutex> lock(g_engineMutex);
		data->engine = g_engine;
	}
	return data;
}

void draw_source_destroy(void *ptr)
{
	auto *data = static_cast<DrawSourceData *>(ptr);
	if (!data)
		return;
	obs_enter_graphics();
	destroyGpuBuffer(data->committedBuffer);
	destroyGpuBuffer(data->activeBuffer);
	obs_leave_graphics();
	delete data;
}

uint32_t draw_source_get_width(void *)
{
	struct obs_video_info ovi;
	if (obs_get_video_info(&ovi) && ovi.base_width > 0)
		return ovi.base_width;
	return 1920;
}

uint32_t draw_source_get_height(void *)
{
	struct obs_video_info ovi;
	if (obs_get_video_info(&ovi) && ovi.base_height > 0)
		return ovi.base_height;
	return 1080;
}

void draw_source_render(void *ptr, gs_effect_t *)
{
	auto *data = static_cast<DrawSourceData *>(ptr);
	if (!data || !data->engine)
		return;

	const uint64_t committedVersion = data->engine->committedVersion();
	if (committedVersion != data->lastCommittedVersion) {
		data->lastCommittedVersion = committedVersion;
		data->positions.clear();
		data->colors.clear();
		std::vector<Stroke> strokes = data->engine->copyStrokes();
		for (const Stroke &stroke : strokes)
			buildStrokeGeometry(stroke, data->positions, data->colors, data->geometryPoints,
					    data->geometryOffsets);
		uploadGpuBuffer(data->committedBuffer, data->positions, data->colors, data->committedCount);
	}

	const uint64_t activeVersion = data->engine->activeVersion();
	if (activeVersion != data->lastActiveVersion) {
		data->lastActiveVersion = activeVersion;
		if (data->engine->readActiveStroke(&data->activeStroke)) {
			data->positions.clear();
			data->colors.clear();
			buildStrokeGeometry(data->activeStroke, data->positions, data->colors, data->geometryPoints,
					    data->geometryOffsets);
			uploadGpuBuffer(data->activeBuffer, data->positions, data->colors, data->activeCount);
		} else {
			data->activeCount = 0;
		}
	}

	if (data->committedCount == 0 && data->activeCount == 0)
		return;

	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	gs_technique_t *tech = gs_effect_get_technique(solid, "SolidColored");

	gs_blend_state_push();
	gs_enable_blending(true);
	gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA);

	const size_t passes = gs_technique_begin(tech);
	for (size_t i = 0; i < passes; ++i) {
		if (gs_technique_begin_pass(tech, i)) {
			if (data->committedBuffer.vb && data->committedCount > 0) {
				gs_load_vertexbuffer(data->committedBuffer.vb);
				gs_load_indexbuffer(nullptr);
				gs_draw(GS_TRIS, 0, data->committedCount);
			}
			if (data->activeBuffer.vb && data->activeCount > 0) {
				gs_load_vertexbuffer(data->activeBuffer.vb);
				gs_load_indexbuffer(nullptr);
				gs_draw(GS_TRIS, 0, data->activeCount);
			}
			gs_load_vertexbuffer(nullptr);
			gs_technique_end_pass(tech);
		}
	}
	gs_technique_end(tech);
	gs_blend_state_pop();
}

struct obs_source_info makeSourceInfo()
{
	struct obs_source_info info = {};
	info.id = kSourceId;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags =
		OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_DO_NOT_DUPLICATE | OBS_SOURCE_DEPRECATED;
	info.get_name = draw_source_get_name;
	info.create = draw_source_create;
	info.destroy = draw_source_destroy;
	info.get_width = draw_source_get_width;
	info.get_height = draw_source_get_height;
	info.video_render = draw_source_render;
	return info;
}

} // namespace

void setRenderEngine(std::shared_ptr<DrawingEngine> engine)
{
	std::lock_guard<std::mutex> lock(g_engineMutex);
	g_engine = std::move(engine);
}

void registerDrawSource()
{
	static struct obs_source_info info = makeSourceInfo();
	obs_register_source(&info);
}

} // namespace obsdraw
