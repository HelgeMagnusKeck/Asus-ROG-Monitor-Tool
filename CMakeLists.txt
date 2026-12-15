cmake_minimum_required(VERSION 3.24)

project(RogMonitorTool VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

if(APPLE)
    # The platform code is Objective-C++; GLFW's .m sources need plain
    # Objective-C. Both before any target exists.
    enable_language(OBJC OBJCXX)
endif()

option(ROG_BUILD_TESTS "Build the tests" ON)
option(ROG_BUILD_APP "Build the tray application (off: the monitor core, the command-line tool and the tests only)" ON)

# ---------------------------------------------------------------------
# The monitor core: DDC/CI, what is read off a display, and each platform's
# way to its I2C. No toolkit header in sight, so the command-line tool and
# the tests link it alone.
# ---------------------------------------------------------------------
include(RogSources.cmake)

add_library(rogCore STATIC ${ROG_CORE_SOURCES})
target_include_directories(rogCore PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
if(APPLE)
    target_sources(rogCore PRIVATE ${ROG_CORE_MACOS_SOURCES})
    target_link_libraries(rogCore PUBLIC "-framework IOKit" "-framework CoreFoundation")
elseif(WIN32)
    target_sources(rogCore PRIVATE ${ROG_CORE_WINDOWS_SOURCES})
    target_compile_definitions(rogCore PUBLIC NOMINMAX)
    # The monitor configuration API; the configuration manager, for the
    # EDID Windows keeps of each monitor.
    target_link_libraries(rogCore PUBLIC dxva2 user32 cfgmgr32 advapi32)
else()
    target_sources(rogCore PRIVATE ${ROG_CORE_LINUX_SOURCES})
endif()

# The monitor from the command line.
add_executable(rog-monitor-cli tools/rog-monitor-cli.cpp)
target_link_libraries(rog-monitor-cli PRIVATE rogCore)

# ---------------------------------------------------------------------
# The application: an icon in the tray and the popup it opens, drawn with
# the project's own small UI layer (src/ui) on GLFW and Dear ImGui.
# ---------------------------------------------------------------------
if(ROG_BUILD_APP)

include(cmake/Dependencies.cmake)
include(cmake/EmbedFiles.cmake)

add_library(rogUi STATIC ${ROG_UI_SOURCES})
target_link_libraries(rogUi PUBLIC rogCore glfw rog_imgui rog_nanosvg nlohmann_json::nlohmann_json)
find_package(Threads REQUIRED)
target_link_libraries(rogUi PUBLIC Threads::Threads)
if(WIN32)
    target_sources(rogUi PRIVATE ${ROG_UI_WINDOWS_SOURCES})
    target_link_libraries(rogUi PUBLIC shell32 advapi32 ole32 dwmapi)
elseif(APPLE)
    target_sources(rogUi PRIVATE ${ROG_UI_MACOS_SOURCES})
    set_source_files_properties(${ROG_UI_MACOS_OBJC_SOURCES}
        PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(rogUi PUBLIC "-framework AppKit" "-framework OpenGL")
else()
    target_sources(rogUi PRIVATE ${ROG_UI_LINUX_SOURCES})
    find_package(OpenGL REQUIRED)
    find_package(X11 REQUIRED)
    target_link_libraries(rogUi PUBLIC OpenGL::GL X11::X11)
    # The tray icon: an XEmbed icon on GNOME (through the AppIndicator
    # extension Ubuntu ships turned on), which needs X11 alone; and, where
    # libdbus is found, a StatusNotifierItem on the session bus for the
    # desktops that show those (KDE).
    find_package(PkgConfig)
    if(PkgConfig_FOUND)
        pkg_check_modules(ROG_DBUS IMPORTED_TARGET dbus-1)
    endif()
    if(ROG_DBUS_FOUND)
        target_compile_definitions(rogUi PRIVATE ROG_HAVE_DBUS=1)
        target_link_libraries(rogUi PRIVATE PkgConfig::ROG_DBUS)
        message(STATUS "Tray icon through XEmbed, or as a StatusNotifierItem (libdbus ${ROG_DBUS_VERSION})")
    else()
        message(STATUS "Tray icon through XEmbed alone: libdbus-1 not found (libdbus-1-dev), so no StatusNotifierItem -- KDE's tray")
    endif()
endif()

# The fonts and the ROG mark, compiled in (resources/).
rog_embed_files(rogUi
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/resources"
    FILES fonts/Inter-Regular.ttf fonts/Inter-SemiBold.ttf fonts/Inter-Bold.ttf icons/rog.svg)

add_executable(appRog src/main.cpp)
target_link_libraries(appRog PRIVATE rogUi)

if(APPLE)
    set_target_properties(appRog PROPERTIES
        MACOSX_BUNDLE TRUE
        OUTPUT_NAME "ROG Monitor Tool"
        MACOSX_BUNDLE_BUNDLE_NAME "ROG Monitor Tool"
        MACOSX_BUNDLE_GUI_IDENTIFIER "org.rogmonitortool.app"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/packaging/macos/Info.plist.in"
    )
    # Drawn by tools/make-icon.py.
    set(ROG_APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/packaging/macos/RogMonitorTool.icns")
    target_sources(appRog PRIVATE "${ROG_APP_ICON}")
    set_source_files_properties("${ROG_APP_ICON}" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
    set_target_properties(appRog PROPERTIES MACOSX_BUNDLE_ICON_FILE "RogMonitorTool.icns")
elseif(WIN32)
    set_target_properties(appRog PROPERTIES
        OUTPUT_NAME "RogMonitorTool"
        # The Windows subsystem: a tray application opens no console.
        WIN32_EXECUTABLE TRUE
    )
    if(MSVC)
        # Goes with WIN32_EXECUTABLE: the GUI subsystem's CRT startup looks
        # for WinMain, and the application has main().
        target_link_options(appRog PRIVATE /ENTRY:mainCRTStartup)
    endif()
    # The icon and the version, compiled into the executable; the icon by
    # absolute path, as the .rc is compiled from the build tree. The tray's
    # is the same motif only white (tools/make-icon.py), for the taskbar's
    # dark ground.
    set(ROG_APP_ICO "${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/RogMonitorTool.ico")
    set(ROG_APP_TRAY_ICO "${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/RogMonitorTool-tray.ico")
    set(ROG_VER_MAJOR ${PROJECT_VERSION_MAJOR})
    set(ROG_VER_MINOR ${PROJECT_VERSION_MINOR})
    set(ROG_VER_PATCH ${PROJECT_VERSION_PATCH})
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/RogMonitorTool.rc.in"
        "${CMAKE_CURRENT_BINARY_DIR}/RogMonitorTool.rc" @ONLY)
    target_sources(appRog PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/RogMonitorTool.rc")
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/RogMonitorTool.rc"
        PROPERTIES OBJECT_DEPENDS "${ROG_APP_ICO};${ROG_APP_TRAY_ICO}")
    # The application manifest: UTF-8 as the process's code page. A
    # .manifest source is merged by the linker with the one it writes.
    if(MSVC)
        target_sources(appRog PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/RogMonitorTool.manifest")
    endif()
    # The C++ runtime it was built with, next to it, for the installer to
    # take from there (publish/Windows/setup.iss): a machine without Visual
    # Studio has none.
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
    include(InstallRequiredSystemLibraries)
    foreach(runtime_lib ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS})
        add_custom_command(TARGET appRog POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${runtime_lib}" "$<TARGET_FILE_DIR:appRog>"
            VERBATIM)
    endforeach()
else()
    # Installed as macOS has its bundle: the application and its icon in a
    # folder of its own, <prefix>/opt/rog-monitor-tool; `rog-monitor-tool`
    # and `rog-monitor-cli` on PATH; a launcher with the icon
    # (publish/Linux/install.sh, into ~/.local).
    set_target_properties(appRog PROPERTIES OUTPUT_NAME "rog-monitor-tool")
    install(TARGETS appRog rog-monitor-cli RUNTIME DESTINATION opt/rog-monitor-tool)
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/packaging/RogMonitorTool-1024.png"
        DESTINATION opt/rog-monitor-tool RENAME rog-monitor-tool.png)
    # The launcher names the folder installed into, which is known only as
    # the install runs (cmake --install --prefix).
    install(CODE "set(ROG_DESKTOP_TEMPLATE \"${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/rog-monitor-tool.desktop.in\")")
    install(CODE [[
        set(_root "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}")
        set(ROG_APP_DIR "${CMAKE_INSTALL_PREFIX}/opt/rog-monitor-tool")
        message(STATUS "Installing: ${_root}/share/applications/rog-monitor-tool.desktop")
        configure_file("${ROG_DESKTOP_TEMPLATE}" "${_root}/share/applications/rog-monitor-tool.desktop" @ONLY)
        file(MAKE_DIRECTORY "${_root}/bin")
        foreach(_tool rog-monitor-tool rog-monitor-cli)
            message(STATUS "Installing: ${_root}/bin/${_tool}")
            file(REMOVE "${_root}/bin/${_tool}")
            file(CREATE_LINK "../opt/rog-monitor-tool/${_tool}" "${_root}/bin/${_tool}" SYMBOLIC)
        endforeach()
    ]])
endif()

endif() # ROG_BUILD_APP

# ---------------------------------------------------------------------
# The tests.
# ---------------------------------------------------------------------
if(ROG_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# Warnings for this project's own targets.
foreach(rog_target rogCore rogUi appRog rog-monitor-cli)
    if(NOT TARGET ${rog_target})
        continue()
    endif()
    if(MSVC)
        target_compile_options(${rog_target} PRIVATE /W4)
        target_compile_definitions(${rog_target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${rog_target} PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
    endif()
endforeach()
