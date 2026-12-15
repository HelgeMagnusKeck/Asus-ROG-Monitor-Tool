#pragma once

#include "ui/Event.h"
#include "ui/Geometry.h"
#include "ui/Painter.h"
#include "ui/Signal.h"

#include <string>
#include <vector>

namespace rog::ui {

class Surface;

enum class CursorShape {
    Arrow,
    PointingHand,
};

// A rectangle of a window that paints itself and takes the pointer: the
// popup's parts. Children are owned by their parent and placed by it
// (setGeometry, move) in its coordinates; a widget without a parent is the
// root of a Surface, or stands alone (tests).
//
// The dispatch*() functions deliver an event as the window would; they are
// public so tests can drive a widget without a window.
class Widget : public Object
{
public:
    explicit Widget(Widget* parent = nullptr);
    ~Widget() override;

    Widget* parentWidget() const { return m_parent; }
    const std::vector<Widget*>& children() const { return m_children; }
    // The window the widget is in; null where there is none.
    Surface* surface() const;

    int x() const { return m_geometry.x; }
    int y() const { return m_geometry.y; }
    int width() const { return m_geometry.width; }
    int height() const { return m_geometry.height; }
    Size size() const { return { m_geometry.width, m_geometry.height }; }
    Rect geometry() const { return m_geometry; }
    // In its own coordinates: (0, 0, width, height).
    Rect rect() const { return { 0, 0, m_geometry.width, m_geometry.height }; }
    void setGeometry(int x, int y, int width, int height);
    void move(int x, int y);
    void resize(int width, int height);
    void setFixedSize(int width, int height) { resize(width, height); }
    void setFixedHeight(int height) { resize(m_geometry.width, height); }
    // Its top left in the window's coordinates.
    Point mapToSurface() const;

    // Shown where its parent is (or, for a root, its window).
    bool isVisible() const;
    bool isHidden() const { return !m_visible; }
    void setVisible(bool visible);
    void show() { setVisible(true); }
    void hide() { setVisible(false); }

    bool isEnabled() const;
    void setEnabled(bool enabled);

    void setHoverEnabled(bool) {}
    void setCursor(CursorShape shape) { m_cursor = shape; }
    CursorShape cursor() const { return m_cursor; }
    void setToolTip(const std::string& text) { m_toolTip = text; }
    const std::string& toolTip() const { return m_toolTip; }

    // Asks for a repaint of the window.
    void update();

    // The deepest visible child at `pos` (own coordinates), or this.
    Widget* widgetAt(const Point& pos);

    void paint(Painter& painter);
    void dispatchMousePress(MouseEvent& e) { mousePressEvent(e); }
    void dispatchMouseRelease(MouseEvent& e) { mouseReleaseEvent(e); }
    void dispatchMouseMove(MouseEvent& e) { mouseMoveEvent(e); }
    void dispatchWheel(WheelEvent& e) { wheelEvent(e); }
    void dispatchEnter(const Point& pos) { enterEvent(pos); }
    void dispatchLeave() { leaveEvent(); }

    // Its window was shown or hidden (Surface).
    void surfaceVisibilityChanged(bool visible);
    void attachToSurface(Surface* surface) { m_surface = surface; }

protected:
    virtual void paintEvent(Painter&) {}
    virtual void mousePressEvent(MouseEvent& e) { e.ignore(); }
    virtual void mouseReleaseEvent(MouseEvent& e) { e.ignore(); }
    virtual void mouseMoveEvent(MouseEvent& e) { e.ignore(); }
    virtual void wheelEvent(WheelEvent& e) { e.ignore(); }
    virtual void enterEvent(const Point&) {}
    virtual void leaveEvent() {}
    virtual void showEvent() {}
    virtual void hideEvent() {}
    virtual void resizeEvent(const Size& /*oldSize*/, const Size& /*newSize*/) {}

private:
    void visibilityChanged(bool visible);

    Widget* m_parent = nullptr;
    Surface* m_surface = nullptr;
    std::vector<Widget*> m_children;
    Rect m_geometry;
    bool m_visible = true;
    bool m_enabled = true;
    CursorShape m_cursor = CursorShape::Arrow;
    std::string m_toolTip;
};

} // namespace rog::ui
