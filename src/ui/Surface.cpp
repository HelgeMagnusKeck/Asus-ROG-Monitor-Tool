#include "ui/Surface.h"

#include "ui/Application.h"
#include "ui/Font.h"
#include "ui/Log.h"
#include "ui/Painter.h"
#include "ui/Widget.h"
#include "app/Desktop.h"

#include "imgui.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#include <d3d11.h>
#include <dxgi.h>
#include "imgui_impl_dx11.h"
#else
#include "imgui_impl_opengl3.h"
#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/gl.h>
#endif
#endif

namespace rog::ui {

namespace {

// Screen coordinates per logical pixel: the monitor's scale where windows
// are sized in device pixels (Windows, X11); macOS sizes them in points.
float screenScale(GLFWwindow* window)
{
#if defined(__APPLE__)
    (void)window;
    return 1.0f;
#else
    float sx = 1.0f, sy = 1.0f;
    if (window)
        glfwGetWindowContentScale(window, &sx, &sy);
    else if (GLFWmonitor* monitor = glfwGetPrimaryMonitor())
        glfwGetMonitorContentScale(monitor, &sx, &sy);
    return sx > 0.0f ? sx : 1.0f;
#endif
}

Key keyFromGlfw(int key)
{
    if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9)
        return static_cast<Key>(static_cast<int>(Key::Digit0) + (key - GLFW_KEY_0));
    if (key >= GLFW_KEY_KP_0 && key <= GLFW_KEY_KP_9)
        return static_cast<Key>(static_cast<int>(Key::Digit0) + (key - GLFW_KEY_KP_0));
    switch (key) {
    case GLFW_KEY_ESCAPE:
        return Key::Escape;
    case GLFW_KEY_LEFT:
        return Key::Left;
    case GLFW_KEY_RIGHT:
        return Key::Right;
    case GLFW_KEY_UP:
        return Key::Up;
    case GLFW_KEY_DOWN:
        return Key::Down;
    default:
        return Key::Unknown;
    }
}

MouseButton buttonFromGlfw(int button)
{
    switch (button) {
    case GLFW_MOUSE_BUTTON_LEFT:
        return MouseButton::Left;
    case GLFW_MOUSE_BUTTON_RIGHT:
        return MouseButton::Right;
    case GLFW_MOUSE_BUTTON_MIDDLE:
        return MouseButton::Middle;
    default:
        return MouseButton::None;
    }
}

} // namespace

// ---------------------------------------------------------------------
// The renderer: what puts Dear ImGui's draw data on the window.
// ---------------------------------------------------------------------

#if defined(_WIN32)

struct Renderer {
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    IDXGISwapChain* swapChain = nullptr;
    ID3D11RenderTargetView* target = nullptr;
    int width = 0;
    int height = 0;

    bool init(GLFWwindow* window)
    {
        HWND hwnd = glfwGetWin32Window(window);
        DXGI_SWAP_CHAIN_DESC desc {};
        desc.BufferCount = 2;
        desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.OutputWindow = hwnd;
        desc.SampleDesc.Count = 1;
        desc.Windowed = TRUE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
        HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2,
                                                   D3D11_SDK_VERSION, &desc, &swapChain, &device, nullptr, &context);
        if (hr == DXGI_ERROR_UNSUPPORTED) // No GPU: WARP, in software.
            hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 2,
                                               D3D11_SDK_VERSION, &desc, &swapChain, &device, nullptr, &context);
        if (FAILED(hr)) {
            logWarning("rog.ui") << "Direct3D 11 could not be set up:" << static_cast<long>(hr);
            return false;
        }
        createTarget();
        return ImGui_ImplDX11_Init(device, context);
    }

    void createTarget()
    {
        ID3D11Texture2D* back = nullptr;
        if (SUCCEEDED(swapChain->GetBuffer(0, IID_PPV_ARGS(&back)))) {
            device->CreateRenderTargetView(back, nullptr, &target);
            back->Release();
        }
    }

    void newFrame() { ImGui_ImplDX11_NewFrame(); }

    void render(ImDrawData* data, int fbWidth, int fbHeight, const float clear[4])
    {
        if (fbWidth != width || fbHeight != height) {
            if (target) {
                target->Release();
                target = nullptr;
            }
            swapChain->ResizeBuffers(0, static_cast<UINT>(fbWidth), static_cast<UINT>(fbHeight),
                                     DXGI_FORMAT_UNKNOWN, 0);
            createTarget();
            width = fbWidth;
            height = fbHeight;
        }
        context->OMSetRenderTargets(1, &target, nullptr);
        context->ClearRenderTargetView(target, clear);
        ImGui_ImplDX11_RenderDrawData(data);
        swapChain->Present(1, 0);
    }

    void shutdown()
    {
        ImGui_ImplDX11_Shutdown();
        if (target)
            target->Release();
        if (swapChain)
            swapChain->Release();
        if (context)
            context->Release();
        if (device)
            device->Release();
    }
};

#else

struct Renderer {
    GLFWwindow* window = nullptr;

    bool init(GLFWwindow* w)
    {
        window = w;
        glfwMakeContextCurrent(window);
        glfwSwapInterval(1);
#if defined(__APPLE__)
        return ImGui_ImplOpenGL3_Init("#version 150");
#else
        return ImGui_ImplOpenGL3_Init("#version 130");
#endif
    }

    void newFrame()
    {
        glfwMakeContextCurrent(window);
        ImGui_ImplOpenGL3_NewFrame();
    }

    void render(ImDrawData* data, int fbWidth, int fbHeight, const float clear[4])
    {
        glViewport(0, 0, fbWidth, fbHeight);
        glClearColor(clear[0], clear[1], clear[2], clear[3]);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(data);
        glfwSwapBuffers(window);
    }

    void shutdown()
    {
        glfwMakeContextCurrent(window);
        ImGui_ImplOpenGL3_Shutdown();
    }
};

#endif

// ---------------------------------------------------------------------
// The window
// ---------------------------------------------------------------------

struct Surface::Impl {
    Surface* self = nullptr;
    GLFWwindow* window = nullptr;
    ImGuiContext* imgui = nullptr;
    Renderer renderer;
    bool ready = false;
    float scale = 1.0f;
    std::chrono::steady_clock::time_point lastFrame = std::chrono::steady_clock::now();

    // The pointer: where it is (logical pixels), the widget under it, the
    // one a button went down on.
    Point pointer;
    bool pointerInside = false;
    Widget* hovered = nullptr;
    Widget* grabbed = nullptr;
    MouseButton grabbedButton = MouseButton::None;
    GLFWcursor* hand = nullptr;
    bool handShown = false;

    static Impl* of(GLFWwindow* window) { return static_cast<Impl*>(glfwGetWindowUserPointer(window)); }

    Point logical(double x, double y) const
    {
        return Point(static_cast<int>(std::floor(x / scale)), static_cast<int>(std::floor(y / scale)));
    }

    // `widget`'s own coordinates for a point in the window's.
    static Point local(Widget* widget, const Point& at) { return at - widget->mapToSurface(); }

    Widget* widgetUnder(const Point& at) const
    {
        Widget* root = self->m_root;
        if (!root || !pointerInside || !self->m_shown || !root->rect().contains(at))
            return nullptr;
        return root->widgetAt(at);
    }

    void setHovered(Widget* widget)
    {
        if (widget != hovered) {
            if (hovered)
                hovered->dispatchLeave();
            hovered = widget;
            if (hovered)
                hovered->dispatchEnter(local(hovered, pointer));
            self->hoverChanged(hovered, pointer);
            self->update();
        }
        const bool wantHand = hovered && hovered->isEnabled() && hovered->cursor() == CursorShape::PointingHand;
        if (wantHand != handShown && window) {
            if (wantHand && !hand)
                hand = glfwCreateStandardCursor(GLFW_POINTING_HAND_CURSOR);
            glfwSetCursor(window, wantHand ? hand : nullptr);
            handShown = wantHand;
        }
    }

    // Forgets widgets that are hidden or gone from the tree.
    void forgetStale()
    {
        if (grabbed && !grabbed->isVisible())
            grabbed = nullptr;
        if (hovered && !hovered->isVisible())
            setHovered(nullptr);
    }

    void reset()
    {
        grabbed = nullptr;
        pointerInside = false;
        setHovered(nullptr);
    }

    static void onCursorPos(GLFWwindow* w, double x, double y)
    {
        Impl* d = of(w);
        d->pointer = d->logical(x, y);
        d->pointerInside = true;
        if (d->grabbed) {
            MouseEvent e;
            e.pos = local(d->grabbed, d->pointer);
            e.button = MouseButton::None;
            d->grabbed->dispatchMouseMove(e);
            return;
        }
        d->setHovered(d->widgetUnder(d->pointer));
        if (d->hovered && d->hovered->isEnabled()) {
            MouseEvent e;
            e.pos = local(d->hovered, d->pointer);
            d->hovered->dispatchMouseMove(e);
        }
    }

    static void onCursorEnter(GLFWwindow* w, int entered)
    {
        Impl* d = of(w);
        d->pointerInside = entered != 0;
        if (!entered && !d->grabbed)
            d->setHovered(nullptr);
    }

    static void onMouseButton(GLFWwindow* w, int button, int action, int)
    {
        Impl* d = of(w);
        const MouseButton which = buttonFromGlfw(button);
        if (action == GLFW_PRESS) {
            d->self->pressed();
            Widget* target = d->widgetUnder(d->pointer);
            if (!target || !target->isEnabled() || d->grabbed)
                return;
            MouseEvent e;
            e.pos = local(target, d->pointer);
            e.button = which;
            target->dispatchMousePress(e);
            d->grabbed = target;
            d->grabbedButton = which;
        } else if (action == GLFW_RELEASE && d->grabbed && which == d->grabbedButton) {
            Widget* target = d->grabbed;
            d->grabbed = nullptr;
            MouseEvent e;
            e.pos = local(target, d->pointer);
            e.button = which;
            target->dispatchMouseRelease(e);
            // What a click did may have hidden the window.
            if (d->self->m_shown)
                d->setHovered(d->widgetUnder(d->pointer));
        }
    }

    static void onScroll(GLFWwindow* w, double dx, double dy)
    {
        Impl* d = of(w);
        for (Widget* target = d->widgetUnder(d->pointer); target; target = target->parentWidget()) {
            if (!target->isEnabled())
                break;
            WheelEvent e;
            e.pos = local(target, d->pointer);
            e.angleDelta = Point(static_cast<int>(std::lround(dx * 120.0)), static_cast<int>(std::lround(dy * 120.0)));
            target->dispatchWheel(e);
            if (e.accepted)
                break;
        }
    }

    static void onKey(GLFWwindow* w, int key, int, int action, int)
    {
        if (action != GLFW_PRESS && action != GLFW_REPEAT)
            return;
        KeyEvent e;
        e.key = keyFromGlfw(key);
        if (e.key != Key::Unknown)
            of(w)->self->keyPressEvent(e);
    }

    static void onFocus(GLFWwindow* w, int focused)
    {
        of(w)->self->activeChangeEvent(focused != 0);
    }

    static void onContentScale(GLFWwindow* w, float, float)
    {
        Impl* d = of(w);
        // On a monitor of another scale: the same logical size, in its pixels.
        d->self->setFixedSize(d->self->m_size.width, d->self->m_size.height);
    }

    static void onRefresh(GLFWwindow* w) { of(w)->self->update(); }
};

Surface::Surface()
    : d(std::make_unique<Impl>())
{
    d->self = this;
    if (Application* app = Application::instanceOrNull())
        app->addSurface(this);
}

Surface::~Surface()
{
    if (Application* app = Application::instanceOrNull())
        app->removeSurface(this);
    delete m_root;
    m_root = nullptr;
    if (d->window) {
        if (d->ready) {
            ImGui::SetCurrentContext(d->imgui);
            d->renderer.shutdown();
        }
        if (d->imgui)
            ImGui::DestroyContext(d->imgui);
        if (d->hand)
            glfwDestroyCursor(d->hand);
        glfwDestroyWindow(d->window);
    }
}

void Surface::setContent(Widget* root)
{
    delete m_root;
    m_root = root;
    if (m_root) {
        m_root->attachToSurface(this);
        m_root->setGeometry(0, 0, m_size.width, m_size.height);
    }
    update();
}

GLFWwindow* Surface::glfwWindow() const
{
    return d->window;
}

float Surface::cornerRadius()
{
#if defined(_WIN32)
    return 8.0f;
#else
    return 10.0f;
#endif
}

void Surface::setFixedSize(int width, int height)
{
    m_size = Size(width, height);
    if (m_root)
        m_root->setGeometry(0, 0, width, height);
    if (d->window) {
        d->scale = screenScale(d->window);
        const Size frame = frameSize();
        glfwSetWindowSize(d->window, frame.width, frame.height);
    }
    update();
}

Size Surface::frameSize() const
{
    const float scale = screenScale(d->window);
    return Size(static_cast<int>(std::lround(m_size.width * scale)), static_cast<int>(std::lround(m_size.height * scale)));
}

void Surface::setScreenPos(const Point& pos)
{
    m_screenPos = pos;
    m_positioned = true;
    if (d->window) {
        glfwSetWindowPos(d->window, pos.x, pos.y);
        // Moved onto a monitor of another scale: sized for it.
        if (screenScale(d->window) != d->scale)
            setFixedSize(m_size.width, m_size.height);
    }
}

bool Surface::ensureWindow()
{
    if (d->window)
        return d->ready;
    if (!Application::instanceOrNull())
        return false;

    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
    glfwWindowHint(GLFW_FLOATING, GLFW_TRUE);
    glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_TRUE);
#if defined(_WIN32)
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
#else
    // Clear where nothing is drawn: the corners are rounded by painting.
    glfwWindowHint(GLFW_TRANSPARENT_FRAMEBUFFER, GLFW_TRUE);
#if defined(__APPLE__)
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#else
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    // Matched by the desktop against rog-monitor-tool.desktop's
    // StartupWMClass, for the window's icon and name.
    glfwWindowHintString(GLFW_X11_CLASS_NAME, "rog-monitor-tool");
    glfwWindowHintString(GLFW_X11_INSTANCE_NAME, "rog-monitor-tool");
#endif
#endif

    const Size frame = frameSize();
    d->window = glfwCreateWindow(std::max(1, frame.width), std::max(1, frame.height), "ROG Monitor Tool", nullptr,
                                 nullptr);
    if (!d->window) {
        logWarning("rog.ui") << "The window could not be made";
        return false;
    }
    d->scale = screenScale(d->window);
    glfwSetWindowUserPointer(d->window, d.get());
    glfwSetCursorPosCallback(d->window, Impl::onCursorPos);
    glfwSetCursorEnterCallback(d->window, Impl::onCursorEnter);
    glfwSetMouseButtonCallback(d->window, Impl::onMouseButton);
    glfwSetScrollCallback(d->window, Impl::onScroll);
    glfwSetKeyCallback(d->window, Impl::onKey);
    glfwSetWindowFocusCallback(d->window, Impl::onFocus);
    glfwSetWindowContentScaleCallback(d->window, Impl::onContentScale);
    glfwSetWindowRefreshCallback(d->window, Impl::onRefresh);
    prepareWindow(d->window);

    IMGUI_CHECKVERSION();
    ImGuiContext* previous = ImGui::GetCurrentContext();
    d->imgui = ImGui::CreateContext();
    ImGui::SetCurrentContext(d->imgui);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    Font::load();
    d->ready = d->renderer.init(d->window);
    if (previous)
        ImGui::SetCurrentContext(previous);
    return d->ready;
}

void Surface::showWindow()
{
    if (!ensureWindow())
        return;
    setFixedSize(m_size.width, m_size.height);
    if (m_positioned)
        glfwSetWindowPos(d->window, m_screenPos.x, m_screenPos.y);
    const bool was = m_shown;
    m_shown = true;
    if (!was) {
        if (m_root)
            m_root->surfaceVisibilityChanged(true);
        showEvent();
    }
    // A frame drawn before it is seen: no flash of an empty window.
    render();
    glfwShowWindow(d->window);
    // The window manager may have placed it elsewhere as it mapped it.
    if (m_positioned)
        glfwSetWindowPos(d->window, m_screenPos.x, m_screenPos.y);
}

void Surface::hideWindow()
{
    if (!m_shown)
        return;
    m_shown = false;
    if (d->window)
        glfwHideWindow(d->window);
    d->reset();
    if (m_root)
        m_root->surfaceVisibilityChanged(false);
    hideEvent();
}

void Surface::activateWindow()
{
    if (d->window && m_shown)
        glfwFocusWindow(d->window);
}

void Surface::update()
{
    m_dirty = true;
}

void Surface::renderIfNeeded(bool animating)
{
    if (m_shown && (m_dirty || animating))
        render();
}

void Surface::render()
{
    if (!d->ready)
        return;
    m_dirty = false;
    d->forgetStale();

    ImGuiContext* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(d->imgui);
    ImGuiIO& io = ImGui::GetIO();

    int fbWidth = 0, fbHeight = 0;
    glfwGetFramebufferSize(d->window, &fbWidth, &fbHeight);
    if (fbWidth <= 0 || fbHeight <= 0) {
        ImGui::SetCurrentContext(previous);
        return;
    }
    io.DisplaySize = ImVec2(static_cast<float>(m_size.width), static_cast<float>(m_size.height));
    io.DisplayFramebufferScale = ImVec2(static_cast<float>(fbWidth) / std::max(1, m_size.width),
                                        static_cast<float>(fbHeight) / std::max(1, m_size.height));
    const auto now = std::chrono::steady_clock::now();
    io.DeltaTime = std::max(1.0e-4f, std::chrono::duration<float>(now - d->lastFrame).count());
    d->lastFrame = now;

    d->renderer.newFrame();
    ImGui::NewFrame();
    Font::setDensity(io.DisplayFramebufferScale.x);

    Painter painter(ImGui::GetBackgroundDrawList(), PointF(0.0f, 0.0f));
    // The ground, and a hairline round it.
    const auto W = static_cast<float>(m_size.width);
    const auto H = static_cast<float>(m_size.height);
    const Color ground(8, 7, 13);
#if defined(_WIN32)
    painter.fillRect(RectF(0.0f, 0.0f, W, H), ground);
    painter.setPen(Pen(Color(255, 255, 255, 28), 1.0f));
    painter.setNoBrush();
    painter.drawRect(RectF(0.5f, 0.5f, W - 1.0f, H - 1.0f));
#else
    painter.fillRoundedRect(RectF(0.0f, 0.0f, W, H), cornerRadius(), ground);
    ImGui::GetBackgroundDrawList()->AddRect(ImVec2(0.5f, 0.5f), ImVec2(W - 0.5f, H - 0.5f),
                                            Color(255, 255, 255, 28).toImU32(), cornerRadius(), 1.0f);
#endif
    if (m_root)
        m_root->paint(painter);
    Painter overlay(ImGui::GetForegroundDrawList(), PointF(0.0f, 0.0f));
    paintOverlay(overlay);

    ImGui::Render();
#if defined(_WIN32)
    const float clear[4] = { ground.r / 255.0f, ground.g / 255.0f, ground.b / 255.0f, 1.0f };
#else
    const float clear[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
#endif
    d->renderer.render(ImGui::GetDrawData(), fbWidth, fbHeight, clear);
    if (previous && previous != d->imgui)
        ImGui::SetCurrentContext(previous);
}

} // namespace rog::ui
