#pragma once

#include "ui/Geometry.h"

#include <functional>
#include <memory>

struct GLFWwindow;

namespace rog::ui {

// What each desktop needs done to the popup's window that GLFW does not do,
// and what it tells about itself that GLFW does not ask.

// Called once as the window is made, before it is first shown:
// - Windows: no taskbar button (a tool window), and rounded corners on
//   Windows 11.
// - Linux: typed a utility window, which GNOME Shell neither animates in
//   and out nor lists in the dash, and which still takes the keyboard.
// - macOS: no zoom animation as it is ordered in, and not in Mission
//   Control or the window cycle.
void prepareWindow(GLFWwindow* window);

#if defined(__linux__)

// `screen` -- a screen's available geometry as GLFW has it -- less what the
// desktop keeps for its panels and docks (_NET_WORKAREA). GLFW reports the
// whole monitor as the work area under GNOME's XWayland, so a popup placed
// by it ran under the dock.
Rect workArea(const Rect& screen);

#else

inline Rect workArea(const Rect& screen)
{
    return screen;
}

#endif

// A press on the desktop's background, told. The popup goes as the focus
// goes, and on GNOME a click on the background moves no focus: the
// background is the shell's own, no window. While watched, a clear window
// as large as the screen lies in the desktop's layer, under every other
// window, so that only what would have hit the background hits it; a press
// on it calls `pressed`, on the main thread.
//
// Linux alone: Windows and macOS have a desktop that takes the focus when
// clicked.
class BackgroundClicks
{
public:
    explicit BackgroundClicks(std::function<void()> pressed);
    ~BackgroundClicks();
    BackgroundClicks(const BackgroundClicks&) = delete;
    BackgroundClicks& operator=(const BackgroundClicks&) = delete;

    void watch(bool on);

private:
#if defined(__linux__)
    struct Impl;
    std::unique_ptr<Impl> d;
#endif
};

#if !defined(__linux__)
inline BackgroundClicks::BackgroundClicks(std::function<void()>) {}
inline BackgroundClicks::~BackgroundClicks() = default;
inline void BackgroundClicks::watch(bool) {}
#endif

} // namespace rog::ui
