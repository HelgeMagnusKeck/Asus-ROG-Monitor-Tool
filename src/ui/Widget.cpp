#include "ui/Widget.h"

#include "ui/Surface.h"

#include <algorithm>

namespace rog::ui {

Widget::Widget(Widget* parent)
    : m_parent(parent)
{
    if (m_parent)
        m_parent->m_children.push_back(this);
}

Widget::~Widget()
{
    // Children first; each takes itself off this list as it goes.
    while (!m_children.empty())
        delete m_children.back();
    if (m_parent)
        std::erase(m_parent->m_children, this);
}

Surface* Widget::surface() const
{
    const Widget* w = this;
    while (w->m_parent)
        w = w->m_parent;
    return w->m_surface;
}

void Widget::setGeometry(int x, int y, int width, int height)
{
    const Size before = size();
    m_geometry = Rect(x, y, width, height);
    if (!(before == size()))
        resizeEvent(before, size());
    update();
}

void Widget::move(int x, int y)
{
    setGeometry(x, y, m_geometry.width, m_geometry.height);
}

void Widget::resize(int width, int height)
{
    setGeometry(m_geometry.x, m_geometry.y, width, height);
}

Point Widget::mapToSurface() const
{
    Point at;
    for (const Widget* w = this; w && w->m_parent; w = w->m_parent)
        at = at + Point(w->m_geometry.x, w->m_geometry.y);
    return at;
}

bool Widget::isVisible() const
{
    if (!m_visible)
        return false;
    if (m_parent)
        return m_parent->isVisible();
    // A root: as its window is; standing alone (no window), as it is set.
    return m_surface ? m_surface->isWindowVisible() : true;
}

void Widget::setVisible(bool visible)
{
    if (m_visible == visible)
        return;
    const bool before = isVisible();
    m_visible = visible;
    const bool after = isVisible();
    if (before != after)
        visibilityChanged(after);
    update();
}

void Widget::surfaceVisibilityChanged(bool visible)
{
    if (m_visible)
        visibilityChanged(visible);
}

void Widget::visibilityChanged(bool visible)
{
    if (visible)
        showEvent();
    else
        hideEvent();
    for (Widget* child : std::vector<Widget*>(m_children))
        if (child->m_visible)
            child->visibilityChanged(visible);
}

bool Widget::isEnabled() const
{
    return m_enabled && (!m_parent || m_parent->isEnabled());
}

void Widget::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    update();
}

void Widget::update()
{
    if (Surface* s = surface())
        s->update();
}

Widget* Widget::widgetAt(const Point& pos)
{
    // The last child painted is on top.
    for (auto it = m_children.rbegin(); it != m_children.rend(); ++it) {
        Widget* child = *it;
        if (!child->m_visible || !child->m_geometry.contains(pos))
            continue;
        return child->widgetAt(pos - Point(child->m_geometry.x, child->m_geometry.y));
    }
    return this;
}

void Widget::paint(Painter& painter)
{
    paintEvent(painter);
    for (Widget* child : m_children) {
        if (!child->m_visible)
            continue;
        painter.save();
        painter.translate(static_cast<float>(child->m_geometry.x), static_cast<float>(child->m_geometry.y));
        child->paint(painter);
        painter.restore();
    }
}

} // namespace rog::ui
