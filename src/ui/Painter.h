#pragma once

#include "ui/Color.h"
#include "ui/Font.h"
#include "ui/Geometry.h"

#include <string>
#include <vector>

struct ImDrawList;

namespace rog::ui {

struct Pen {
    Color color;
    float width = 1.0f;
    bool none = false;

    Pen() = default;
    Pen(const Color& c, float w = 1.0f) : color(c), width(w) {}

    static Pen noPen()
    {
        Pen pen;
        pen.none = true;
        return pen;
    }
};

enum Alignment : int {
    AlignLeft = 0x01,
    AlignRight = 0x02,
    AlignHCenter = 0x04,
    AlignTop = 0x20,
    AlignBottom = 0x40,
    AlignVCenter = 0x80,
    AlignCenter = AlignHCenter | AlignVCenter,
};

// Which corners fillRoundedRect() rounds.
enum Corners : int {
    RoundTop = 0x1,
    RoundBottom = 0x2,
    RoundAll = RoundTop | RoundBottom,
};

// Paints into a Dear ImGui draw list, in logical pixels relative to an
// origin (the widget being painted). A pen strokes outlines and colours
// text; a brush fills the shapes that take one (drawEllipse, drawPolygon).
//
// Everything drawn is vertices in the draw list: drawMark() notes where the
// list stands, so what was drawn after it can be reworked (PopupStyle's
// recolor and lean).
class Painter
{
public:
    Painter(ImDrawList* list, const PointF& origin);

    struct DrawMark {
        int vertex = 0;
    };
    DrawMark drawMark() const;
    ImDrawList* drawList() const { return m_list; }
    PointF origin() const { return m_state.origin; }
    float opacity() const { return m_state.opacity; }

    void save();
    void restore();
    void translate(float dx, float dy);

    void setPen(const Pen& pen) { m_state.pen = pen; }
    void setPen(const Color& color) { m_state.pen = Pen(color); }
    void setBrush(const Color& color)
    {
        m_state.brush = color;
        m_state.hasBrush = true;
    }
    void setNoBrush() { m_state.hasBrush = false; }
    void setFont(const Font& font) { m_state.font = font; }
    const Font& font() const { return m_state.font; }
    // Scales the alpha of everything drawn from now on, 0..1.
    void setOpacity(float opacity) { m_state.opacity = opacity; }

    void fillRect(const RectF& rect, const Color& color);
    void fillRoundedRect(const RectF& rect, float radius, const Color& color, int corners = RoundAll);
    // A colour at each corner: top left, top right, bottom right, bottom left.
    void fillRectGradient(const RectF& rect, const Color& topLeft, const Color& topRight, const Color& bottomRight,
                          const Color& bottomLeft);
    void fillConvexPolygon(const std::vector<PointF>& points, const Color& color);

    void drawLine(float x1, float y1, float x2, float y2);
    void drawRect(const RectF& rect);
    void drawPolygon(const std::vector<PointF>& points);
    void drawEllipse(const RectF& rect);
    // Part of the ellipse in `rect`, in degrees: 0 at three o'clock,
    // counter-clockwise.
    void drawArc(const RectF& rect, float startDegrees, float spanDegrees);
    void drawText(const RectF& rect, int alignment, const std::string& text);
    // A texture region of the current ImGui font atlas (Icon.cpp).
    void drawAtlasImage(const RectF& rect, const PointF& uv0, const PointF& uv1, const Color& tint);

private:
    struct State {
        PointF origin;
        Pen pen;
        Color brush;
        bool hasBrush = false;
        Font font;
        float opacity = 1.0f;
    };

    uint32_t color(const Color& c) const;
    float px(float x) const { return m_state.origin.x + x; }
    float py(float y) const { return m_state.origin.y + y; }

    ImDrawList* m_list;
    State m_state;
    std::vector<State> m_saved;
};

} // namespace rog::ui
