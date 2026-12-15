# Every source of the tool, by name: there is no glob, so a file left out
# here is not compiled.

set(ROG_ROOT "${CMAKE_CURRENT_LIST_DIR}/src")

# The monitor core, with no toolkit: DDC/CI and what is read off a display.
set(ROG_CORE_SOURCES
    ${ROG_ROOT}/monitor/Capabilities.cpp
    ${ROG_ROOT}/monitor/Ddc.cpp
    ${ROG_ROOT}/monitor/Edid.cpp
    ${ROG_ROOT}/monitor/Inputs.cpp
    ${ROG_ROOT}/monitor/Monitor.cpp
)
# Each platform's way to the display's I2C.
set(ROG_CORE_LINUX_SOURCES
    ${ROG_ROOT}/monitor/MonitorLinux.cpp
)
set(ROG_CORE_MACOS_SOURCES
    ${ROG_ROOT}/monitor/MonitorMac.cpp
)
set(ROG_CORE_WINDOWS_SOURCES
    ${ROG_ROOT}/monitor/MonitorWin.cpp
)

# The application: the UI layer (src/ui), the popup, and what it shows.
set(ROG_UI_SOURCES
    ${ROG_ROOT}/ui/Animation.cpp
    ${ROG_ROOT}/ui/Application.cpp
    ${ROG_ROOT}/ui/Font.cpp
    ${ROG_ROOT}/ui/Icon.cpp
    ${ROG_ROOT}/ui/Log.cpp
    ${ROG_ROOT}/ui/MainThread.cpp
    ${ROG_ROOT}/ui/Painter.cpp
    ${ROG_ROOT}/ui/Paths.cpp
    ${ROG_ROOT}/ui/SingleInstance.cpp
    ${ROG_ROOT}/ui/Surface.cpp
    ${ROG_ROOT}/ui/Timer.cpp
    ${ROG_ROOT}/ui/Widget.cpp
    ${ROG_ROOT}/app/InputPopup.cpp
    ${ROG_ROOT}/app/MonitorController.cpp
    ${ROG_ROOT}/app/PopupParts.cpp
    ${ROG_ROOT}/app/PopupStyle.cpp
    ${ROG_ROOT}/app/Store.cpp
    ${ROG_ROOT}/app/ToolTips.cpp
)

set(ROG_UI_LINUX_SOURCES
    ${ROG_ROOT}/app/AutostartUnix.cpp
    ${ROG_ROOT}/app/DesktopLinux.cpp
    ${ROG_ROOT}/app/TrayIconLinux.cpp
)

# Objective-C++, compiled with ARC.
set(ROG_UI_MACOS_OBJC_SOURCES
    ${ROG_ROOT}/app/DesktopMac.mm
    ${ROG_ROOT}/app/TrayIconMac.mm
)
set(ROG_UI_MACOS_SOURCES
    ${ROG_ROOT}/app/AutostartUnix.cpp
    ${ROG_UI_MACOS_OBJC_SOURCES}
)

set(ROG_UI_WINDOWS_SOURCES
    ${ROG_ROOT}/app/AutostartWin.cpp
    ${ROG_ROOT}/app/DesktopWin.cpp
    ${ROG_ROOT}/app/TrayIconWin.cpp
)
