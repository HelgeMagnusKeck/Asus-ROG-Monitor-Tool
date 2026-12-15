#pragma once

#include "ui/Geometry.h"

#include <vector>

namespace rog::ui {

class Surface;

// A monitor as the windowing system has it, in screen coordinates (device
// pixels on Windows and X11, points on macOS).
struct Screen {
    Rect geometry;
    // Less the taskbar, menu bar and docks, as far as GLFW knows.
    Rect availableGeometry;
    float scale = 1.0f;
};

// GLFW, set up, and the event loop: what is posted to the main thread, the
// timers, the animations and the windows' repaints, between waits for
// events. One, made in main() before any Surface is shown.
class Application
{
public:
    Application();
    ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    static Application* instanceOrNull();

    // Runs until quit(); returns its code.
    int exec();
    void quit(int code = 0);

    static std::vector<Screen> screens();
    static Screen primaryScreen();
    // The screen containing `point`; the primary one where none does.
    static Screen screenAt(const Point& point);

    // For Surface.
    void addSurface(Surface* surface);
    void removeSurface(Surface* surface);

private:
    std::vector<Surface*> m_surfaces;
    bool m_quit = false;
    int m_code = 0;
};

} // namespace rog::ui
