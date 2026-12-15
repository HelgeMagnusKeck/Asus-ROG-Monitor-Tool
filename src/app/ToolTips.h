#pragma once

#include "ui/Geometry.h"

namespace rog::ui {
class Painter;
class Widget;
}

// The popup's tooltips: what a widget's setToolTip() says, shown after the
// pointer rests on it, in the Strix look, under the pointer -- drawn over
// the popup itself, kept inside it.
namespace rog::ui::tooltips {

// The pointer is over `widget` now (null: over nothing), at `pointer` in the
// window's coordinates.
void hovered(Widget* widget, const Point& pointer);
// A button went down: the tip goes until the pointer is on another widget.
void pressed();
// Takes the one showing away, as the popup goes.
void hide();
// Paints the one showing, if any, over a window `size` large.
void paint(Painter& painter, const Size& size);

} // namespace rog::ui::tooltips
