#include "ui/Application.h"

#include "ui/Animation.h"
#include "ui/Log.h"
#include "ui/MainThread.h"
#include "ui/Surface.h"
#include "ui/Timer.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>

namespace rog::ui {

namespace {

Application* g_instance = nullptr;

// How long the loop sleeps at most while an animation runs and no window
// paces it with its vertical sync.
constexpr double kFrameSeconds = 1.0 / 60.0;

void glfwError(int code, const char* description)
{
    logWarning("rog.ui") << "GLFW error" << code << (description ? description : "");
}

Screen screenOf(GLFWmonitor* monitor)
{
    Screen screen;
    int x = 0, y = 0;
    glfwGetMonitorPos(monitor, &x, &y);
    if (const GLFWvidmode* mode = glfwGetVideoMode(monitor))
        screen.geometry = Rect(x, y, mode->width, mode->height);
    int wx = 0, wy = 0, ww = 0, wh = 0;
    glfwGetMonitorWorkarea(monitor, &wx, &wy, &ww, &wh);
    screen.availableGeometry = ww > 0 && wh > 0 ? Rect(wx, wy, ww, wh) : screen.geometry;
    float sx = 1.0f, sy = 1.0f;
    glfwGetMonitorContentScale(monitor, &sx, &sy);
    screen.scale = sx > 0.0f ? sx : 1.0f;
    return screen;
}

} // namespace

Application::Application()
{
    g_instance = this;
    glfwSetErrorCallback(glfwError);
#if defined(__linux__)
    // X11 (XWayland under a Wayland session): the tray icon and the popup
    // standing by it need windows that can be placed, which Wayland's
    // cannot.
    glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
#elif defined(__APPLE__)
    // No menu bar and no regular activation policy from GLFW: the tray
    // icon decides whether the application shows on the Dock.
    glfwInitHint(GLFW_COCOA_MENUBAR, GLFW_FALSE);
    glfwInitHint(GLFW_COCOA_CHDIR_RESOURCES, GLFW_FALSE);
#endif
    if (!glfwInit()) {
        logWarning("rog.ui") << "GLFW could not be initialised: no windows";
        return;
    }
    MainThread::setWaker([] { glfwPostEmptyEvent(); });
}

Application::~Application()
{
    MainThread::setWaker(nullptr);
    glfwTerminate();
    g_instance = nullptr;
}

Application* Application::instanceOrNull()
{
    return g_instance;
}

void Application::addSurface(Surface* surface)
{
    m_surfaces.push_back(surface);
}

void Application::removeSurface(Surface* surface)
{
    std::erase(m_surfaces, surface);
}

void Application::quit(int code)
{
    m_code = code;
    m_quit = true;
    glfwPostEmptyEvent();
}

int Application::exec()
{
    using Clock = std::chrono::steady_clock;
    m_quit = false;
    while (!m_quit) {
        MainThread::drain();
        const Clock::time_point now = Clock::now();
        Timer::fireDue(now);
        Animation::tickAll(now);
        if (m_quit)
            break;

        const bool animating = Animation::anyRunning();
        bool painted = false;
        for (Surface* surface : std::vector<Surface*>(m_surfaces)) {
            if (surface->isWindowVisible()) {
                surface->renderIfNeeded(animating);
                painted = painted || animating;
            }
        }

        if (MainThread::hasPending())
            continue;
        // Until the next timer, the next frame of an animation, or an event.
        double wait = -1.0;
        Clock::time_point deadline;
        if (Timer::nextDeadline(deadline))
            wait = std::max(0.0, std::chrono::duration<double>(deadline - Clock::now()).count());
        if (animating) {
            // A window that painted waited for the display's refresh as it
            // presented: no need to sleep as well.
            const double frame = painted ? 0.0 : kFrameSeconds;
            wait = wait < 0.0 ? frame : std::min(wait, frame);
        }
        if (wait < 0.0)
            glfwWaitEvents();
        else if (wait == 0.0)
            glfwPollEvents();
        else
            glfwWaitEventsTimeout(wait);
    }
    return m_code;
}

std::vector<Screen> Application::screens()
{
    std::vector<Screen> list;
    if (!g_instance)
        return list;
    int count = 0;
    GLFWmonitor** monitors = glfwGetMonitors(&count);
    for (int i = 0; i < count; ++i)
        list.push_back(screenOf(monitors[i]));
    return list;
}

Screen Application::primaryScreen()
{
    if (!g_instance)
        return {};
    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    return monitor ? screenOf(monitor) : Screen {};
}

Screen Application::screenAt(const Point& point)
{
    for (const Screen& screen : screens())
        if (screen.geometry.contains(point))
            return screen;
    return primaryScreen();
}

} // namespace rog::ui
