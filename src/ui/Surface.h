#pragma once

#include "ui/Event.h"
#include "ui/Geometry.h"
#include "ui/Signal.h"

#include <memory>

struct GLFWwindow;

namespace rog::ui {

class Painter;
class Widget;

// A borderless top-level window that stays on top and hosts one widget
// tree: GLFW's window, a Dear ImGui context to draw with, and Direct3D 11
// (Windows) or OpenGL (Linux, macOS) to put it on screen.
//
// Sizes are logical pixels; positions on screen are screen coordinates
// (Screen). The window is made as it is first shown.
class Surface : public Object
{
public:
    Surface();
    ~Surface() override;

    // The widget tree it shows, sized to the window. Owned.
    void setContent(Widget* root);
    Widget* content() const { return m_root; }

    void setFixedSize(int width, int height);
    int width() const { return m_size.width; }
    int height() const { return m_size.height; }
    // Its size on screen, in screen coordinates.
    Size frameSize() const;
    void setScreenPos(const Point& pos);

    void showWindow();
    void hideWindow();
    bool isWindowVisible() const { return m_shown; }
    void activateWindow();

    // Asks for a repaint.
    void update();
    // Its corners' radius: drawn rounded on Linux and macOS, rounded by the
    // system on Windows 11.
    static float cornerRadius();

    GLFWwindow* glfwWindow() const;

    // For Application: paints a frame if one is wanted.
    void renderIfNeeded(bool animating);

protected:
    virtual void keyPressEvent(KeyEvent&) {}
    // It took or lost the keyboard focus.
    virtual void activeChangeEvent(bool) {}
    virtual void showEvent() {}
    virtual void hideEvent() {}
    // Over the widgets: what floats above them (tooltips).
    virtual void paintOverlay(Painter&) {}
    // The pointer is over another widget now (null: none, or gone).
    virtual void hoverChanged(Widget*, const Point& /*pointer*/) {}
    // A mouse button went down anywhere in the window.
    virtual void pressed() {}

public:
    struct Impl;

private:
    friend struct Impl;
    bool ensureWindow();
    void render();

    Widget* m_root = nullptr;
    Size m_size { 100, 100 };
    Point m_screenPos;
    bool m_positioned = false;
    bool m_shown = false;
    bool m_dirty = true;
    std::unique_ptr<Impl> d;
};

} // namespace rog::ui
