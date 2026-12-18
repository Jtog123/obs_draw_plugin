#pragma once

#include <memory>

namespace obsdraw {

class DrawingEngine;

/* Sets the engine instance used by the OBS overlay source. Called before
 * obs_source_create("obs-draw-source", ...). */
void setRenderEngine(std::shared_ptr<DrawingEngine> engine);

/* Registers the libobs source type. Must be called from obs_module_load. */
void registerDrawSource();

} // namespace obsdraw
