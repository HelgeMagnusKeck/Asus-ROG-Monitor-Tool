#pragma once

#include "ui/Geometry.h"
#include "ui/Color.h"
#include "ui/Font.h"
#include "ui/Painter.h"

#include <functional>
#include <string>
#include <vector>

// The popup's look: ROG Strix's -- black ground, the slash, and the run of
// pink through violet to cyan its lighting has -- drawn with the toolkit's
// painter. Everything the popup's parts paint with is here, so the look is
// changed in one place.
namespace rog::ui::strix {

// ---- the palette ----
Color ground();     // the window's own colour, near black
Color ink();        // text
Color inkDim();     // what is said beside it
Color pink();
Color violet();
Color cyan();
Color red();        // ROG's red: what is wrong, and out
// Along the run: 0 pink, 0.5 violet, 1 cyan.
Color gradientAt(float t);

// ---- type ----
Font titleFont();     // the monitor's name
Font captionFont();   // small capitals, spaced out
Font labelFont();     // an input's name
Font indexFont();     // its number
Font bodyFont();      // a sentence

// ---- shapes ----
// How far a shape `height` tall leans: the slash's angle.
float slantFor(float height);
// `rect` as a parallelogram leaning right -- its top edge `slant` further
// right than its bottom one -- clockwise from the top left. `middle` puts a
// point halfway along the top and the bottom edge too, for an outline the
// run is shaded along (shade()).
std::vector<PointF> slanted(const RectF& rect, float slant, bool middle = false);

// ---- what the painter has no word for ----
// Where along the run a point lies: 0 on `origin`, 1 `length` further along
// `normal`.
struct Axis {
    PointF origin;
    PointF normal { 1.0f, 0.0f };
    float length = 1.0f;
};
// Across a parallelogram made by slanted(): 0 along its left side, 1 along
// its right one.
Axis across(const RectF& rect, float slant);
// From one point to another, straight.
Axis between(const PointF& from, const PointF& to);

// Gives everything painted since `mark` the colour `colorAt` has for where
// it lies (in the painter's coordinates); what was painted keeps its shape
// and its soft edges -- its own alpha scales the colour's.
void recolor(Painter& painter, const Painter::DrawMark& mark,
             const std::function<Color(const PointF&)>& colorAt);
// In the run along `axis`, from `from` to `to` of it (0..1), at `opacity`.
// Exact for shapes that lie in one half of the run; fillRun() splits one
// that spans it.
void shade(Painter& painter, const Painter::DrawMark& mark, const Axis& axis, float from = 0.0f,
           float to = 1.0f, float opacity = 1.0f);
// Leans everything painted since `mark` to the right about the line
// y = `baseline`: text set oblique, as ROG sets its headlines.
void lean(Painter& painter, const Painter::DrawMark& mark, float baseline, float factor = 0.2f);

// A parallelogram filled with the run, pink on its left to cyan on its
// right.
void fillRun(Painter& painter, const RectF& rect, float slant, float opacity = 1.0f);
// Its left part only, `upTo` (0..1) of the way across, each point in the
// colour it has in the whole: a level in the run.
void fillRunPart(Painter& painter, const RectF& rect, float slant, float upTo, float opacity = 1.0f);
// Its outline in the run, `width` thick.
void strokeRun(Painter& painter, const RectF& rect, float slant, float width, float opacity = 1.0f);
// A soft light round it, in the run.
void glowRun(Painter& painter, const RectF& rect, float slant, float opacity = 1.0f);

// Text with its letters spaced `tracking` apart, from `left`, centred on
// `centerY`; returns its width. In the pen and the font in force.
float drawTracked(Painter& painter, float left, float centerY, const std::string& text, float tracking);
float trackedWidth(const Font& font, const std::string& text, float tracking);
// Text leaning (lean()), from `left`, centred on `centerY`, no wider than
// `maxWidth`; returns its width.
float drawLeaning(Painter& painter, float left, float centerY, const std::string& text, float maxWidth);

} // namespace rog::ui::strix
