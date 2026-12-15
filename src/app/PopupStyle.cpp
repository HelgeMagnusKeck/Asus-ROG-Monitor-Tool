#include "app/PopupStyle.h"



#include "imgui.h"

#include <algorithm>
#include <cmath>

namespace rog::ui::strix {



namespace {

Color mix(const Color& a, const Color& b, float t)
{
    const auto channel = [t](int from, int to) { return static_cast<int>(std::lround(from + (to - from) * t)); };
    return Color(channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b), channel(a.a, b.a));
}

// The bytes of the UTF-8 character that starts at `text[at]`.
size_t characterLength(const std::string& text, size_t at)
{
    const auto lead = static_cast<unsigned char>(text[at]);
    const size_t length = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
    return std::min(length, text.size() - at);
}

} // namespace

Color ground()
{
    return Color(8, 7, 13);
}

Color ink()
{
    return Color(255, 255, 255);
}

Color inkDim()
{
    return Color(164, 160, 188);
}

Color pink()
{
    return Color(255, 38, 122);
}

Color violet()
{
    return Color(146, 58, 255);
}

Color cyan()
{
    return Color(34, 211, 255);
}

Color red()
{
    return Color(255, 26, 60);
}

Color gradientAt(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t < 0.5f ? mix(pink(), violet(), t * 2.0f) : mix(violet(), cyan(), (t - 0.5f) * 2.0f);
}

Font titleFont()
{
    return Font(19, Font::Weight::Bold);
}

Font captionFont()
{
    return Font(10, Font::Weight::DemiBold);
}

Font labelFont()
{
    return Font(15, Font::Weight::Bold);
}

Font indexFont()
{
    return Font(11, Font::Weight::Normal);
}

Font bodyFont()
{
    return Font(12, Font::Weight::Normal);
}

float slantFor(float height)
{
    // The ROG slash stands some 17 degrees off the upright.
    return std::round(height * 0.3f);
}

std::vector<PointF> slanted(const RectF& rect, float slant, bool middle)
{
    const float l = rect.x, r = rect.right(), t = rect.y, b = rect.bottom();
    if (!middle)
        return { { l + slant, t }, { r, t }, { r - slant, b }, { l, b } };
    const float half = (rect.width - slant) / 2.0f;
    return { { l + slant, t }, { l + slant + half, t }, { r, t }, { r - slant, b }, { l + half, b }, { l, b } };
}

Axis across(const RectF& rect, float slant)
{
    // The sides run from (x, bottom) to (x + slant, top): a point's place
    // between them is its distance along their normal.
    Axis axis;
    axis.origin = PointF(rect.x + slant, rect.y);
    axis.normal = PointF(rect.height, slant);
    axis.length = (rect.width - slant) * rect.height;
    return axis;
}

Axis between(const PointF& from, const PointF& to)
{
    Axis axis;
    axis.origin = from;
    axis.normal = to - from;
    axis.length = axis.normal.x * axis.normal.x + axis.normal.y * axis.normal.y;
    return axis;
}

void recolor(Painter& painter, const Painter::DrawMark& mark, const std::function<Color(const PointF&)>& colorAt)
{
    ImDrawList* list = painter.drawList();
    if (!list || mark.vertex < 0 || mark.vertex > list->VtxBuffer.Size)
        return;
    const PointF origin = painter.origin();
    for (int i = mark.vertex; i < list->VtxBuffer.Size; ++i) {
        ImDrawVert& vertex = list->VtxBuffer[i];
        const unsigned alpha = (vertex.col >> IM_COL32_A_SHIFT) & 0xFFu;
        Color color = colorAt(PointF(vertex.pos.x - origin.x, vertex.pos.y - origin.y));
        color.a = static_cast<uint8_t>(std::lround(color.a * alpha / 255.0f * std::clamp(painter.opacity(), 0.0f, 1.0f)));
        vertex.col = color.toImU32();
    }
}

void shade(Painter& painter, const Painter::DrawMark& mark, const Axis& axis, float from, float to, float opacity)
{
    const float length = axis.length != 0.0f ? axis.length : 1.0f;
    recolor(painter, mark, [&](const PointF& at) {
        const float along = ((at.x - axis.origin.x) * axis.normal.x + (at.y - axis.origin.y) * axis.normal.y) / length;
        Color color = gradientAt(from + (to - from) * std::clamp(along, 0.0f, 1.0f));
        color.a = static_cast<uint8_t>(std::lround(255.0f * std::clamp(opacity, 0.0f, 1.0f)));
        return color;
    });
}

void lean(Painter& painter, const Painter::DrawMark& mark, float baseline, float factor)
{
    ImDrawList* list = painter.drawList();
    if (!list || mark.vertex < 0 || mark.vertex > list->VtxBuffer.Size)
        return;
    const float line = painter.origin().y + baseline;
    for (int i = mark.vertex; i < list->VtxBuffer.Size; ++i)
        list->VtxBuffer[i].pos.x += (line - list->VtxBuffer[i].pos.y) * factor;
}

void fillRun(Painter& painter, const RectF& rect, float slant, float opacity)
{
    // In two halves that overlap by a pixel, each within one half of the
    // run: a single shape's colours are blended corner to corner, which
    // would take pink straight to cyan and leave the violet out.
    const Axis axis = across(rect, slant);
    const float half = (rect.width - slant) / 2.0f;
    const Painter::DrawMark mark = painter.drawMark();
    painter.fillConvexPolygon(slanted(RectF(rect.x, rect.y, half + slant + 1.0f, rect.height), slant), Color::white());
    painter.fillConvexPolygon(slanted(RectF(rect.x + half, rect.y, rect.width - half, rect.height), slant), Color::white());
    shade(painter, mark, axis, 0.0f, 1.0f, opacity);
}

void fillRunPart(Painter& painter, const RectF& rect, float slant, float upTo, float opacity)
{
    upTo = std::clamp(upTo, 0.0f, 1.0f);
    if (upTo <= 0.0f)
        return;
    // As fillRun(), in its two halves -- the second one only once the
    // level is past the middle -- and shaded along the whole.
    const float body = rect.width - slant;
    const float filled = body * upTo;
    const float half = body / 2.0f;
    const Painter::DrawMark mark = painter.drawMark();
    painter.fillConvexPolygon(slanted(RectF(rect.x, rect.y, std::min(filled, half + 1.0f) + slant, rect.height), slant),
                              Color::white());
    if (filled > half)
        painter.fillConvexPolygon(slanted(RectF(rect.x + half, rect.y, filled - half + slant, rect.height), slant),
                                  Color::white());
    shade(painter, mark, across(rect, slant), 0.0f, 1.0f, opacity);
}

void strokeRun(Painter& painter, const RectF& rect, float slant, float width, float opacity)
{
    const Painter::DrawMark mark = painter.drawMark();
    painter.save();
    painter.setPen(Pen(Color::white(), width));
    painter.setNoBrush();
    painter.drawPolygon(slanted(rect, slant, true));
    painter.restore();
    shade(painter, mark, across(rect, slant), 0.0f, 1.0f, opacity);
}

void glowRun(Painter& painter, const RectF& rect, float slant, float opacity)
{
    // Wider and fainter, three times over.
    strokeRun(painter, rect, slant, 11.0f, 0.07f * opacity);
    strokeRun(painter, rect, slant, 7.0f, 0.11f * opacity);
    strokeRun(painter, rect, slant, 3.5f, 0.20f * opacity);
}

float trackedWidth(const Font& font, const std::string& text, float tracking)
{
    const FontMetrics metrics(font);
    float width = 0.0f;
    for (size_t at = 0; at < text.size();) {
        const size_t length = characterLength(text, at);
        width += metrics.horizontalAdvanceF(text.substr(at, length)) + tracking;
        at += length;
    }
    return width > 0.0f ? width - tracking : 0.0f;
}

float drawTracked(Painter& painter, float left, float centerY, const std::string& text, float tracking)
{
    const FontMetrics metrics(painter.font());
    float x = left;
    for (size_t at = 0; at < text.size();) {
        const size_t length = characterLength(text, at);
        const std::string character = text.substr(at, length);
        const float advance = metrics.horizontalAdvanceF(character);
        painter.drawText(RectF(x, centerY - 10.0f, advance + 2.0f, 20.0f), AlignLeft | AlignVCenter, character);
        x += advance + tracking;
        at += length;
    }
    return x > left ? x - tracking - left : 0.0f;
}

float drawLeaning(Painter& painter, float left, float centerY, const std::string& text, float maxWidth)
{
    const FontMetrics metrics(painter.font());
    const std::string shown = metrics.elidedText(text, static_cast<int>(maxWidth));
    const float height = static_cast<float>(metrics.height());
    painter.save();
    const Painter::DrawMark mark = painter.drawMark();
    painter.drawText(RectF(left, centerY - height / 2.0f, maxWidth + 8.0f, height), AlignLeft | AlignVCenter, shown);
    // About the middle of the capitals, so the word stays where it was set.
    lean(painter, mark, centerY, 0.2f);
    painter.restore();
    return metrics.horizontalAdvanceF(shown);
}

} // namespace rog::ui::strix
