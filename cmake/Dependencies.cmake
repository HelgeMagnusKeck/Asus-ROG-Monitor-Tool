# The tray application's third-party libraries, downloaded on the first
# configure and pinned by hash:
#
#   GLFW 3.5.1          windows, input, monitors          zlib license
#   Dear ImGui 1.93.1   drawing, fonts, D3D11/OpenGL      MIT
#   nanosvg             the ROG mark, rasterized          zlib license
#   nlohmann/json       the kept monitor list             MIT
#
# Offline: point FETCHCONTENT_SOURCE_DIR_<NAME> (e.g.
# -DFETCHCONTENT_SOURCE_DIR_IMGUI=/path/to/imgui) at an unpacked copy.
# The monitor core and rog-monitor-cli need none of these.

include(FetchContent)

FetchContent_Declare(glfw
    URL https://github.com/glfw/glfw/archive/refs/tags/3.5.1.tar.gz
    URL_HASH SHA256=5234f4f29473e9a06bc7847d8371858dd135d38466eeeaa652fdc9f8f9ff0c20)
FetchContent_Declare(imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1.tar.gz
    URL_HASH SHA256=ab054563b427b32d3096a1bd975813d355aaabecfeb537f13cfda9d1dedfe2af
    # No CMakeLists.txt of its own: downloaded only, built below.
    SOURCE_SUBDIR no-cmake)
FetchContent_Declare(nanosvg
    URL https://github.com/memononen/nanosvg/archive/239e102ec2c691f2902e20ace2ed36ee4a35cfe6.tar.gz
    URL_HASH SHA256=2bc68bdb518d7800252042e5cad50a0ab321596f0cbf49ef2a752926329063d2
    SOURCE_SUBDIR no-cmake)
FetchContent_Declare(json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa)

# GLFW: the library alone. No Wayland backend: the tool's windows are
# X11's (XWayland under Wayland), which can be placed by the tray icon.
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(glfw json imgui nanosvg)

# Dear ImGui has no build of its own: the core, and the renderer backend
# this platform draws with.
add_library(rog_imgui STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
)
target_include_directories(rog_imgui SYSTEM PUBLIC "${imgui_SOURCE_DIR}" "${imgui_SOURCE_DIR}/backends")
target_compile_definitions(rog_imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS IMGUI_DISABLE_DEMO_WINDOWS
    IMGUI_DISABLE_DEBUG_TOOLS)
if(WIN32)
    target_sources(rog_imgui PRIVATE "${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp")
    target_link_libraries(rog_imgui PUBLIC d3d11 dxgi d3dcompiler)
else()
    target_sources(rog_imgui PRIVATE "${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp")
    target_link_libraries(rog_imgui PUBLIC ${CMAKE_DL_LIBS})
endif()

add_library(rog_nanosvg INTERFACE)
target_include_directories(rog_nanosvg SYSTEM INTERFACE "${nanosvg_SOURCE_DIR}/src")
