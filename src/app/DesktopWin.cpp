#include "app/Desktop.h"

#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include <dwmapi.h>

namespace rog::ui {

void prepareWindow(GLFWwindow* window)
{
    HWND hwnd = glfwGetWin32Window(window);
    if (!hwnd)
        return;
    // A tool window: no taskbar button, not in Alt+Tab. Changed while the
    // window is hidden, which is when the shell reads it.
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    style = (style & ~static_cast<LONG_PTR>(WS_EX_APPWINDOW)) | WS_EX_TOOLWINDOW;
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, style);

    // Rounded corners, as Windows 11 rounds its own popups (ignored before
    // Windows 11).
    const DWM_WINDOW_CORNER_PREFERENCE corners = DWMWCP_ROUND;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof corners);
}

} // namespace rog::ui
