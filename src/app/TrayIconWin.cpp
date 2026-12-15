#include "app/TrayIcon.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <iterator>
#include <string>
#include <utility>

namespace rog::ui {

namespace {

constexpr UINT kTrayMessage = WM_APP + 0x51;
constexpr UINT kQuitCommand = 1;

std::wstring wide(const std::string& utf8)
{
    if (utf8.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, out.data(), n);
    if (!out.empty() && out.back() == L'\0')
        out.pop_back();
    return out;
}

// Windows 11 puts a new icon in the notification area's overflow, out of
// sight. Explorer keeps one key per icon under NotifyIconSettings, with the
// executable's path, and IsPromoted once the user has said where it goes:
// 1 beside the clock, 0 in the overflow. The key is made a moment after the
// icon is first added. Until the user has chosen, the icon is put beside the
// clock -- a choice made since is left as it is.
constexpr UINT_PTR kPromoteTimer = 1;
constexpr UINT kPromoteIntervalMs = 1000;
constexpr int kPromoteTries = 15;

// A path as Explorer writes it, "{known-folder GUID}\rest" or whole.
std::wstring resolveKnownFolder(const std::wstring& path)
{
    if (path.size() < 39 || path[0] != L'{' || path[37] != L'}')
        return path;
    GUID id{};
    if (FAILED(CLSIDFromString(path.substr(0, 38).c_str(), &id)))
        return path;
    PWSTR folder = nullptr;
    std::wstring out = path;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &folder)))
        out = std::wstring(folder) + path.substr(38);
    CoTaskMemFree(folder);
    return out;
}

// true once there is nothing more to do: this executable's key found (and
// promoted where no choice was made), or no such key to be had.
bool promoteIcon()
{
    wchar_t self[MAX_PATH * 2]{};
    if (GetModuleFileNameW(nullptr, self, static_cast<DWORD>(std::size(self))) == 0)
        return true;
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\NotifyIconSettings", 0, KEY_READ, &root) != ERROR_SUCCESS)
        return false;
    bool found = false;
    wchar_t name[256];
    for (DWORD i = 0;; ++i) {
        DWORD nameLength = static_cast<DWORD>(std::size(name));
        if (RegEnumKeyExW(root, i, name, &nameLength, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
            break;
        HKEY icon = nullptr;
        if (RegOpenKeyExW(root, name, 0, KEY_READ | KEY_SET_VALUE, &icon) != ERROR_SUCCESS)
            continue;
        wchar_t path[MAX_PATH * 2]{};
        DWORD size = sizeof path - sizeof(wchar_t);
        if (RegGetValueW(icon, nullptr, L"ExecutablePath", RRF_RT_REG_SZ, nullptr, path, &size) == ERROR_SUCCESS
            && _wcsicmp(resolveKnownFolder(path).c_str(), self) == 0) {
            found = true;
            DWORD promoted = 0;
            DWORD promotedSize = sizeof promoted;
            if (RegGetValueW(icon, nullptr, L"IsPromoted", RRF_RT_REG_DWORD, nullptr, &promoted, &promotedSize)
                == ERROR_FILE_NOT_FOUND) {
                promoted = 1;
                RegSetValueExW(icon, L"IsPromoted", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&promoted),
                               sizeof promoted);
            }
        }
        RegCloseKey(icon);
    }
    RegCloseKey(root);
    return found;
}

} // namespace

// A window that is never shown receives the icon's mouse messages; they
// come on the thread that made it, the main one, as GLFW pumps its
// messages. A top-level one, not message-only: a message-only window hears
// no broadcast, and TaskbarCreated -- Explorer started again, every icon
// gone with the old one -- is a broadcast; nor can it be the foreground
// window, which the icon's menu needs to go when a click lands elsewhere.
struct TrayIcon::Impl {
    TrayIcon* self = nullptr;
    HWND window = nullptr;
    NOTIFYICONDATAW data{};
    bool added = false;
    // The shell took NOTIFYICON_VERSION_4: clicks come as NIN_SELECT and
    // WM_CONTEXTMENU.
    bool version4 = false;
    // A double click's second press came: the click it ends is the second.
    bool secondClick = false;
    // Looks left for the icon's key under NotifyIconSettings.
    int promoteTriesLeft = 0;

    static UINT taskbarCreated()
    {
        static const UINT message = RegisterWindowMessageW(L"TaskbarCreated");
        return message;
    }

    // The icon into the notification area: at the start, and again for a
    // new Explorer. One still there takes the add as a modify.
    bool add()
    {
        data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        added = Shell_NotifyIconW(NIM_ADD, &data) != FALSE || Shell_NotifyIconW(NIM_MODIFY, &data) != FALSE;
        if (added) {
            data.uVersion = NOTIFYICON_VERSION_4;
            version4 = Shell_NotifyIconW(NIM_SETVERSION, &data) != FALSE;
            // Beside the clock, unless the user has put it elsewhere: looked
            // for until Explorer has written the icon's key.
            promoteTriesLeft = kPromoteTries;
            SetTimer(window, kPromoteTimer, kPromoteIntervalMs, nullptr);
        }
        return added;
    }

    static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        auto* impl = reinterpret_cast<Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (impl && msg == taskbarCreated() && msg != 0) {
            impl->add();
            return 0;
        }
        if (impl && msg == WM_TIMER && wp == kPromoteTimer) {
            if (promoteIcon() || --impl->promoteTriesLeft <= 0)
                KillTimer(hwnd, kPromoteTimer);
            return 0;
        }
        if (impl && msg == kTrayMessage) {
            const UINT event = LOWORD(lp);
            // One message for each click, of the several the shell sends: a
            // left click comes as WM_LBUTTONDOWN, WM_LBUTTONUP and then
            // NIN_SELECT (a double click as two such runs), a right click as
            // WM_RBUTTONUP and then WM_CONTEXTMENU. Acted on twice, a click
            // would show the popup and hide it again at once. A shell that
            // did not take NOTIFYICON_VERSION_4 sends the buttons' alone.
            const bool select = impl->version4 ? event == NIN_SELECT || event == NIN_KEYSELECT : event == WM_LBUTTONUP;
            const bool context = impl->version4 ? event == WM_CONTEXTMENU : event == WM_RBUTTONUP;
            if (event == WM_LBUTTONDBLCLK)
                impl->secondClick = true;
            if (select) {
                const bool second = impl->secondClick;
                impl->secondClick = false;
                impl->activate(second);
                return 0;
            }
            if (context) {
                impl->menu();
                return 0;
            }
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    // A click on the icon; `second`, the second of a double click.
    void activate(bool second)
    {
        if (!self)
            return;
        const std::function<void(const Rect&)>& call = second ? self->doubleClicked : self->activated;
        if (!call)
            return;
        NOTIFYICONIDENTIFIER id{};
        id.cbSize = sizeof id;
        id.hWnd = window;
        id.uID = 1;
        RECT r{};
        if (FAILED(Shell_NotifyIconGetRect(&id, &r))) {
            POINT p{};
            GetCursorPos(&p);
            r = RECT{ p.x - 8, p.y - 8, p.x + 8, p.y + 8 };
        }
        call(Rect(r.left, r.top, r.right - r.left, r.bottom - r.top));
    }

    void menu()
    {
        HMENU m = CreatePopupMenu();
        AppendMenuW(m, MF_STRING, kQuitCommand, L"Quit ROG Monitor Tool");
        POINT p{};
        GetCursorPos(&p);
        SetForegroundWindow(window);
        const UINT chosen = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, window, nullptr);
        // So that the menu opens again on the next click (the shell's own
        // advice, as old as the notification area).
        PostMessageW(window, WM_NULL, 0, 0);
        DestroyMenu(m);
        if (chosen == kQuitCommand && self && self->quitRequested)
            self->quitRequested();
    }
};

TrayIcon::TrayIcon()
    : d(std::make_unique<Impl>())
{
    d->self = this;
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.lpfnWndProc = &Impl::proc;
    wc.hInstance = instance;
    wc.lpszClassName = L"RogMonitorToolTray";
    RegisterClassW(&wc);
    // Never shown; a tool window, should anything show it, for no button
    // on the taskbar and none in Alt+Tab.
    d->window = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"ROG Monitor Tool", WS_POPUP, 0, 0, 0, 0, nullptr,
                                nullptr, instance, nullptr);
    if (!d->window)
        return;
    SetWindowLongPtrW(d->window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(d.get()));
    d->data.cbSize = sizeof d->data;
    d->data.hWnd = d->window;
    d->data.uID = 1;
    d->data.uCallbackMessage = kTrayMessage;
    // The tray's own icon (ROG_TRAY_ICON, packaging/windows): the macOS
    // motif only white, which the taskbar lays on its own ground. At the
    // notification area's size; the executable's (GLFW_ICON) serves when a
    // build has no tray icon packed in.
    const int iconWidth = GetSystemMetrics(SM_CXSMICON);
    const int iconHeight = GetSystemMetrics(SM_CYSMICON);
    d->data.hIcon =
        static_cast<HICON>(LoadImageW(instance, L"ROG_TRAY_ICON", IMAGE_ICON, iconWidth, iconHeight, LR_DEFAULTCOLOR));
    if (!d->data.hIcon)
        d->data.hIcon =
            static_cast<HICON>(LoadImageW(instance, L"GLFW_ICON", IMAGE_ICON, iconWidth, iconHeight, LR_DEFAULTCOLOR));
    // IDI_APPLICATION, spelled wide: with no UNICODE defined the macro is
    // MAKEINTRESOURCEA's, which LoadIconW does not take.
    if (!d->data.hIcon)
        d->data.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
    wcsncpy_s(d->data.szTip, L"ROG Monitor Tool", _TRUNCATE);
    d->add();
}

TrayIcon::~TrayIcon()
{
    if (d->added)
        Shell_NotifyIconW(NIM_DELETE, &d->data);
    if (d->window)
        DestroyWindow(d->window);
}

Rect TrayIcon::geometry() const
{
    if (!d->added)
        return {};
    NOTIFYICONIDENTIFIER id{};
    id.cbSize = sizeof id;
    id.hWnd = d->window;
    id.uID = 1;
    RECT r{};
    if (FAILED(Shell_NotifyIconGetRect(&id, &r)))
        return {};
    return Rect(r.left, r.top, r.right - r.left, r.bottom - r.top);
}

bool TrayIcon::available() const
{
    return d->added;
}

void TrayIcon::setToolTip(const std::string& text)
{
    if (!d->added)
        return;
    wcsncpy_s(d->data.szTip, wide(text).c_str(), _TRUNCATE);
    d->data.uFlags = NIF_TIP;
    Shell_NotifyIconW(NIM_MODIFY, &d->data);
    d->data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
}

void TrayIcon::showInDock(bool) {}

void TrayIcon::activateApplication() {}

void TrayIcon::onQuit(std::function<void()>) {}

} // namespace rog::ui
