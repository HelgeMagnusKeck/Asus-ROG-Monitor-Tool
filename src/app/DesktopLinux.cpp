#include "app/Desktop.h"

#include "ui/Timer.h"

#include <algorithm>
#include <string>
#include <vector>

// Last: Xlib's macros (None, Status, Bool) are not for the headers above.
#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>

namespace rog::ui {

namespace {

char kClass[] = "rog-monitor-tool";

// The root window's CARDINAL property `name`, as longs (format 32 comes
// back as long whatever its size); empty where it is not set.
std::vector<long> rootCardinals(Display* display, const char* name)
{
    const Atom atom = XInternAtom(display, name, True);
    if (atom == None)
        return {};
    Atom type = None;
    int format = 0;
    unsigned long count = 0;
    unsigned long remaining = 0;
    unsigned char* data = nullptr;
    if (XGetWindowProperty(display, DefaultRootWindow(display), atom, 0, 1024, False, XA_CARDINAL, &type, &format,
                           &count, &remaining, &data)
            != Success
        || !data) {
        return {};
    }
    std::vector<long> values;
    if (type == XA_CARDINAL && format == 32) {
        const long* longs = reinterpret_cast<const long*>(data);
        values.assign(longs, longs + count);
    }
    XFree(data);
    return values;
}

bool onX11()
{
    return glfwGetPlatform() == GLFW_PLATFORM_X11 && glfwGetX11Display();
}

} // namespace

void prepareWindow(GLFWwindow* window)
{
    if (!onX11() || !window)
        return;
    Display* display = glfwGetX11Display();
    const ::Window handle = glfwGetX11Window(window);
    if (!display || !handle)
        return;
    // A utility window: GNOME Shell neither zooms it in nor fades it out,
    // and it still takes the keyboard. Set before it is first mapped.
    const Atom utility = XInternAtom(display, "_NET_WM_WINDOW_TYPE_UTILITY", False);
    XChangeProperty(display, handle, XInternAtom(display, "_NET_WM_WINDOW_TYPE", False), XA_ATOM, 32,
                    PropModeReplace, reinterpret_cast<const unsigned char*>(&utility), 1);
    // Not in the taskbar or the window switcher.
    Atom states[2] = { XInternAtom(display, "_NET_WM_STATE_SKIP_TASKBAR", False),
                       XInternAtom(display, "_NET_WM_STATE_SKIP_PAGER", False) };
    XChangeProperty(display, handle, XInternAtom(display, "_NET_WM_STATE", False), XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<const unsigned char*>(states), 2);
    XFlush(display);
}

Rect workArea(const Rect& screen)
{
    if (!onX11())
        return screen;
    Display* display = glfwGetX11Display();
    // One rectangle a desktop: the current one's.
    const std::vector<long> area = rootCardinals(display, "_NET_WORKAREA");
    const std::vector<long> current = rootCardinals(display, "_NET_CURRENT_DESKTOP");
    const size_t desktop = current.empty() ? 0 : static_cast<size_t>(std::max(0L, current.front()));
    if (area.size() < 4 * (desktop + 1))
        return screen;
    const long* r = area.data() + 4 * desktop;
    const Rect work(static_cast<int>(r[0]), static_cast<int>(r[1]), static_cast<int>(r[2]),
                           static_cast<int>(r[3]));
    const int left = std::max(screen.left(), work.left());
    const int top = std::max(screen.top(), work.top());
    const int right = std::min(screen.right(), work.right());
    const int bottom = std::min(screen.bottom(), work.bottom());
    // A work area that leaves nothing of this screen -- another monitor's,
    // where the desktop gives one for all -- says nothing about it.
    if (right <= left || bottom <= top)
        return screen;
    return Rect(left, top, right - left + 1, bottom - top + 1);
}

// ---------------------------------------------------------------------
// Presses on the desktop's background
// ---------------------------------------------------------------------

// The window is plain Xlib's, on a connection of its own -- GLFW's event
// loop passes over the events of a window it did not make -- which is
// looked at a few times a second while the window is up, on the main
// thread.
struct BackgroundClicks::Impl {
    std::function<void()> pressed;
    Display* display = nullptr;
    ::Window window = 0;
    Colormap colormap = 0;
    bool tried = false;
    bool shown = false;
    Timer poll;

    // The window, made once: clear -- a visual with alpha, nothing drawn --
    // typed as the desktop, and never the keyboard's.
    bool create()
    {
        if (tried)
            return window != 0;
        tried = true;
        if (!onX11())
            return false;
        display = XOpenDisplay(nullptr);
        if (!display)
            return false;
        const int screen = DefaultScreen(display);
        const ::Window root = RootWindow(display, screen);
        XVisualInfo visual {};
        if (!XMatchVisualInfo(display, screen, 32, TrueColor, &visual)) {
            XCloseDisplay(display);
            display = nullptr;
            return false;
        }
        colormap = XCreateColormap(display, root, visual.visual, AllocNone);
        XSetWindowAttributes attributes {};
        attributes.colormap = colormap;
        attributes.background_pixel = 0;
        attributes.border_pixel = 0;
        attributes.event_mask = ButtonPressMask;
        window = XCreateWindow(display, root, 0, 0, 16, 16, 0, 32, InputOutput, visual.visual,
                               CWColormap | CWBackPixel | CWBorderPixel | CWEventMask, &attributes);

        // In the desktop's layer, under every window there is.
        const Atom desktop = XInternAtom(display, "_NET_WM_WINDOW_TYPE_DESKTOP", False);
        XChangeProperty(display, window, XInternAtom(display, "_NET_WM_WINDOW_TYPE", False), XA_ATOM, 32,
                        PropModeReplace, reinterpret_cast<const unsigned char*>(&desktop), 1);
        // Not given the keyboard, as it appears or as it is pressed: the
        // popup keeps it until the press has been told.
        XWMHints hints {};
        hints.flags = InputHint;
        hints.input = False;
        XSetWMHints(display, window, &hints);
        const long never = 0;
        XChangeProperty(display, window, XInternAtom(display, "_NET_WM_USER_TIME", False), XA_CARDINAL, 32,
                        PropModeReplace, reinterpret_cast<const unsigned char*>(&never), 1);
        XClassHint name { kClass, kClass };
        XSetClassHint(display, window, &name);
        XStoreName(display, window, "ROG Monitor Tool");
        return true;
    }

    void show()
    {
        if (shown || !create())
            return;
        // As large as the screen is now.
        ::Window root = 0;
        int x = 0, y = 0;
        unsigned int width = 0, height = 0, border = 0, depth = 0;
        if (!XGetGeometry(display, DefaultRootWindow(display), &root, &x, &y, &width, &height, &border, &depth))
            return;
        XSizeHints size {};
        size.flags = USPosition | USSize;
        size.width = static_cast<int>(width);
        size.height = static_cast<int>(height);
        XSetWMNormalHints(display, window, &size);
        XMoveResizeWindow(display, window, 0, 0, width, height);
        XMapWindow(display, window);
        XFlush(display);
        shown = true;
        poll.start();
    }

    void hide()
    {
        if (!shown)
            return;
        shown = false;
        poll.stop();
        XWithdrawWindow(display, window, DefaultScreen(display));
        XFlush(display);
        // What came for it meanwhile is nobody's any more.
        while (XPending(display)) {
            XEvent event;
            XNextEvent(display, &event);
        }
    }

    void look()
    {
        bool hit = false;
        while (display && XPending(display)) {
            XEvent event;
            XNextEvent(display, &event);
            // A button, not the wheel's steps (4 to 7).
            if (event.type == ButtonPress && event.xbutton.window == window && event.xbutton.button <= Button3)
                hit = true;
        }
        if (hit && shown && pressed)
            pressed();
    }
};

BackgroundClicks::BackgroundClicks(std::function<void()> pressed)
    : d(std::make_unique<Impl>())
{
    d->pressed = std::move(pressed);
    d->poll.setInterval(40);
    d->poll.timeout.connect(&d->poll, [impl = d.get()] { impl->look(); });
}

BackgroundClicks::~BackgroundClicks()
{
    d->hide();
    if (d->display) {
        if (d->window)
            XDestroyWindow(d->display, d->window);
        if (d->colormap)
            XFreeColormap(d->display, d->colormap);
        XCloseDisplay(d->display);
    }
}

void BackgroundClicks::watch(bool on)
{
    if (on)
        d->show();
    else
        d->hide();
}

} // namespace rog::ui
