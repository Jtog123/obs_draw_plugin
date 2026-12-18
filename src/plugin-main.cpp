#include <obs-module.h>

#include "draw-controller.hpp"
#include "draw-render.hpp"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-draw", "en-US")

namespace {

obsdraw::DrawController *g_controller = nullptr;

void frontendEventCallback(enum obs_frontend_event event, void *privateData)
{
	auto *controller = static_cast<obsdraw::DrawController *>(privateData);
	if (controller)
		controller->handleFrontendEvent(event);
}

} // namespace

bool obs_module_load(void)
{
	obsdraw::registerDrawSource();

	g_controller = new obsdraw::DrawController();
	g_controller->registerHotkeys();
	g_controller->applyDefaultHotkeys();
	obs_frontend_add_event_callback(frontendEventCallback, g_controller);

	blog(LOG_INFO, "[obs-draw] plugin loaded");
	return true;
}

void obs_module_unload(void)
{
	if (g_controller) {
		obs_frontend_remove_event_callback(frontendEventCallback, g_controller);
		g_controller->shutdown();
		delete g_controller;
		g_controller = nullptr;
	}
	obsdraw::setRenderEngine(nullptr);
	blog(LOG_INFO, "[obs-draw] plugin unloaded");
}
