#pragma once

#include "ui/Color.h"
#include "ui/Geometry.h"

#include <string>

namespace rog::ui {

class Painter;

// Paints the SVG compiled in under `name` (resources/, e.g. "icons/rog.svg")
// into `rect`, in `color`: its shapes' coverage, tinted. Rasterized once a
// size, with nanosvg, into the font atlas. Inside a frame only.
void paintSvgIcon(Painter& painter, const RectF& rect, const std::string& name, const Color& color);

} // namespace rog::ui
