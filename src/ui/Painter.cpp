#include "ui/Painter.h"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace rog::ui {

namespace {

ImVec2 vec(float x, float y)
{
    return ImVec2(x, y);
}

// Device pixels per logical pixel, for snapping text to the pixel grid.
float density()
{
    if (!ImGui::GetCurrentContext())
        return 1.0f;
    const float scale = ImGui::GetIO().DisplayFramebufferScale.x;
    return scale > 0.0f ? scale : 1.0f;
}

} // namespace

Painter::Painter(ImDrawList* list, const PointF& origin)
    : m_list(list)
{
    m_state.origin = origin;
}

Painter::DrawMark Painter::drawMark() const
{
    DrawMark mark;
    mark.vertex = m_list ? m_list->VtxBuffer.Size : 0;
    return mark;
}

void Painter::save()
{
    m_saved.push_back(m_state);
}

void Painter::restore()
{
    if (m_saved.empty())
        return;
    m_state = m_saved.back();
    m_saved.pop_back();
}

void Painter::translate(float dx, float dy)
{
    m_state.origin.x += dx;
    m_state.origin.y += dy;
}

uint32_t Painter::color(const Color& c) const
{
    Color out = c;
    out.a = static_cast<uint8_t>(std::lround(c.a * std::clamp(m_state.opacity, 0.0f, 1.0f)));
    return out.toImU32();
}

void Painter::fillRect(const RectF& rect, const Color& c)
{
    if (!m_list)
        return;
    m_list->AddRectFilled(vec(px(rect.x), py(rect.y)), vec(px(rect.right()), py(rect.bottom())), color(c));
}

void Painter::fillRoundedRect(const RectF& rect, float radius, const Color& c, int corners)
{
    if (!m_list)
        return;
    ImDrawFlags flags = 0;
    if (corners & RoundTop)
        flags |= ImDrawFlags_RoundTop;
    if (corners & RoundBottom)
        flags |= ImDrawFlags_RoundBottom;
    m_list->AddRectFilled(vec(px(rect.x), py(rect.y)), vec(px(rect.right()), py(rect.bottom())), color(c),
                          radius, flags);
}

void Painter::fillRectGradient(const RectF& rect, const Color& topLeft, const Color& topRight,
                               const Color& bottomRight, const Color& bottomLeft)
{
    if (!m_list)
        return;
    m_list->AddRectFilledMultiColor(vec(px(rect.x), py(rect.y)), vec(px(rect.right()), py(rect.bottom())),
                                    color(topLeft), color(topRight), color(bottomRight), color(bottomLeft));
}

void Painter::fillConvexPolygon(const std::vector<PointF>& points, const Color& c)
{
    if (!m_list || points.size() < 3)
        return;
    std::vector<ImVec2> at;
    at.reserve(points.size());
    for (const PointF& p : points)
        at.push_back(vec(px(p.x), py(p.y)));
    m_list->AddConvexPolyFilled(at.data(), static_cast<int>(at.size()), color(c));
}

void Painter::drawLine(float x1, float y1, float x2, float y2)
{
    if (!m_list || m_state.pen.none)
        return;
    m_list->AddLine(vec(px(x1), py(y1)), vec(px(x2), py(y2)), color(m_state.pen.color), m_state.pen.width);
}

void Painter::drawRect(const RectF& rect)
{
    if (!m_list)
        return;
    if (m_state.hasBrush)
        fillRect(rect, m_state.brush);
    if (!m_state.pen.none)
        m_list->AddRect(vec(px(rect.x), py(rect.y)), vec(px(rect.right()), py(rect.bottom())),
                        color(m_state.pen.color), 0.0f, m_state.pen.width);
}

void Painter::drawPolygon(const std::vector<PointF>& points)
{
    if (!m_list || points.size() < 2)
        return;
    if (m_state.hasBrush)
        fillConvexPolygon(points, m_state.brush);
    if (m_state.pen.none)
        return;
    std::vector<ImVec2> at;
    at.reserve(points.size());
    for (const PointF& p : points)
        at.push_back(vec(px(p.x), py(p.y)));
    m_list->AddPolyline(at.data(), static_cast<int>(at.size()), color(m_state.pen.color), m_state.pen.width,
                        ImDrawFlags_Closed);
}

void Painter::drawEllipse(const RectF& rect)
{
    if (!m_list)
        return;
    const ImVec2 center = vec(px(rect.x + rect.width / 2.0f), py(rect.y + rect.height / 2.0f));
    const ImVec2 radii = vec(rect.width / 2.0f, rect.height / 2.0f);
    if (m_state.hasBrush)
        m_list->AddEllipseFilled(center, radii, color(m_state.brush));
    if (!m_state.pen.none)
        m_list->AddEllipse(center, radii, color(m_state.pen.color), 0.0f, 0, m_state.pen.width);
}

void Painter::drawArc(const RectF& rect, float startDegrees, float spanDegrees)
{
    if (!m_list || m_state.pen.none)
        return;
    const float cx = px(rect.x + rect.width / 2.0f);
    const float cy = py(rect.y + rect.height / 2.0f);
    const float rx = rect.width / 2.0f;
    const float ry = rect.height / 2.0f;
    const int segments = std::max(8, static_cast<int>(std::ceil(std::abs(spanDegrees) / 6.0f)));
    std::vector<ImVec2> at;
    at.reserve(static_cast<size_t>(segments) + 1);
    for (int i = 0; i <= segments; ++i) {
        const float degrees = startDegrees + spanDegrees * static_cast<float>(i) / static_cast<float>(segments);
        const float radians = degrees * std::numbers::pi_v<float> / 180.0f;
        // Counter-clockwise on screen, where y runs down.
        at.push_back(vec(cx + rx * std::cos(radians), cy - ry * std::sin(radians)));
    }
    m_list->AddPolyline(at.data(), static_cast<int>(at.size()), color(m_state.pen.color), m_state.pen.width);
}

void Painter::drawText(const RectF& rect, int alignment, const std::string& text)
{
    ImFont* face = Font::face(m_state.font.weight);
    if (!m_list || !face || text.empty() || m_state.pen.none)
        return;
    const float size = m_state.font.size;
    const ImVec2 extent = face->CalcTextSizeA(size, 1.0e9f, 0.0f, text.data(), text.data() + text.size());
    float x = rect.x;
    if (alignment & AlignRight)
        x = rect.right() - extent.x;
    else if (alignment & AlignHCenter)
        x = rect.x + (rect.width - extent.x) / 2.0f;
    float y = rect.y;
    if (alignment & AlignBottom)
        y = rect.bottom() - extent.y;
    else if (alignment & AlignVCenter)
        y = rect.y + (rect.height - extent.y) / 2.0f;
    // On whole device pixels: glyphs placed between them blur.
    const float d = density();
    const float sx = std::round(px(x) * d) / d;
    const float sy = std::round(py(y) * d) / d;
    m_list->AddText(face, size, vec(sx, sy), color(m_state.pen.color), text.data(), text.data() + text.size());
}

void Painter::drawAtlasImage(const RectF& rect, const PointF& uv0, const PointF& uv1, const Color& tint)
{
    if (!m_list || !ImGui::GetCurrentContext())
        return;
    m_list->AddImage(ImGui::GetIO().Fonts->TexRef, vec(px(rect.x), py(rect.y)),
                     vec(px(rect.right()), py(rect.bottom())), vec(uv0.x, uv0.y), vec(uv1.x, uv1.y), color(tint));
}

} // namespace rog::ui
