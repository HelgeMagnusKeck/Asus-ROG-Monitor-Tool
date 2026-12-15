#include "app/TrayIcon.h"

#include "app/Desktop.h"
#include "ui/MainThread.h"
#include "ui/Log.h"
#include "ui/Application.h"

#if defined(ROG_HAVE_DBUS)
#include <dbus/dbus.h>
#endif
#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// Last: Xlib's macros (None, Status, Bool) are not for the headers above.
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

// The tray on Linux, in one of two ways; its icon
// either way a screen on its stand, drawn here.
//
// - On GNOME, an XEmbed tray icon (the System Tray Protocol), which the
//   AppIndicator extension Ubuntu ships shows in the top bar beside the
//   others. The extension passes a click on it -- any button -- straight
//   on to the icon's window, so a click opens the popup at once, as on
//   macOS; and the shell tells the window where its icon stands, so the
//   popup opens under it. (A StatusNotifierItem gets nothing from a
//   single click there but its menu, and Activate on a double click.)
// - Elsewhere -- KDE first -- a StatusNotifierItem on the session bus: KDE
//   calls Activate on a left click, which opens the popup where the
//   pointer is, and shows its menu (com.canonical.dbusmenu: the inputs,
//   Quit) on a right one.
//
//   Built only where libdbus is found (ROG_HAVE_DBUS); without it the tray
//   is the XEmbed one alone.
//
// ROG_TRAY=xembed or ROG_TRAY=sni takes the one named. Each is served on a
// thread of its own -- the X connection, the bus -- blocked on it, so a
// click is answered at once and nothing polls; what the application is to
// do is posted to the main thread (MainThread::post()).

namespace rog::ui {

namespace {

constexpr const char* kLog = "rog.tray";

#if defined(ROG_HAVE_DBUS)

constexpr const char* kWatcher = "org.kde.StatusNotifierWatcher";
constexpr const char* kWatcherPath = "/StatusNotifierWatcher";
constexpr const char* kItemInterface = "org.kde.StatusNotifierItem";
constexpr const char* kItemPath = "/StatusNotifierItem";
constexpr const char* kMenuInterface = "com.canonical.dbusmenu";
constexpr const char* kMenuPath = "/MenuBar";
constexpr const char* kProperties = "org.freedesktop.DBus.Properties";
constexpr const char* kIntrospectable = "org.freedesktop.DBus.Introspectable";
constexpr int kCallTimeoutMs = 1000;

// The menu: an id each, 0 its root.
enum MenuId : int32_t { kRoot = 0, kInputs = 1, kSeparator = 2, kQuit = 3 };

struct MenuItem {
    MenuId id;
    const char* label;   // null: a separator
};
constexpr MenuItem kMenu[] = {
    { kInputs, "Switch Input" },
    { kSeparator, nullptr },
    { kQuit, "Quit ROG Monitor Tool" },
};

const char* const kItemIntrospection = R"xml(<!DOCTYPE node PUBLIC "-//freedesktop//DTD D-BUS Object Introspection 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd">
<node>
  <interface name="org.kde.StatusNotifierItem">
    <property name="Category" type="s" access="read"/>
    <property name="Id" type="s" access="read"/>
    <property name="Title" type="s" access="read"/>
    <property name="Status" type="s" access="read"/>
    <property name="WindowId" type="i" access="read"/>
    <property name="IconName" type="s" access="read"/>
    <property name="IconPixmap" type="a(iiay)" access="read"/>
    <property name="OverlayIconName" type="s" access="read"/>
    <property name="OverlayIconPixmap" type="a(iiay)" access="read"/>
    <property name="AttentionIconName" type="s" access="read"/>
    <property name="AttentionIconPixmap" type="a(iiay)" access="read"/>
    <property name="AttentionMovieName" type="s" access="read"/>
    <property name="ToolTip" type="(sa(iiay)ss)" access="read"/>
    <property name="ItemIsMenu" type="b" access="read"/>
    <property name="Menu" type="o" access="read"/>
    <property name="IconThemePath" type="s" access="read"/>
    <method name="ContextMenu"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
    <method name="Activate"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
    <method name="SecondaryActivate"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
    <method name="Scroll"><arg name="delta" type="i" direction="in"/><arg name="orientation" type="s" direction="in"/></method>
    <signal name="NewTitle"/>
    <signal name="NewIcon"/>
    <signal name="NewToolTip"/>
    <signal name="NewStatus"><arg name="status" type="s"/></signal>
  </interface>
  <interface name="org.freedesktop.DBus.Properties">
    <method name="Get"><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="v" direction="out"/></method>
    <method name="GetAll"><arg type="s" direction="in"/><arg type="a{sv}" direction="out"/></method>
  </interface>
  <interface name="org.freedesktop.DBus.Introspectable">
    <method name="Introspect"><arg type="s" direction="out"/></method>
  </interface>
</node>
)xml";

const char* const kMenuIntrospection = R"xml(<!DOCTYPE node PUBLIC "-//freedesktop//DTD D-BUS Object Introspection 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd">
<node>
  <interface name="com.canonical.dbusmenu">
    <property name="Version" type="u" access="read"/>
    <property name="TextDirection" type="s" access="read"/>
    <property name="Status" type="s" access="read"/>
    <property name="IconThemePath" type="as" access="read"/>
    <method name="GetLayout">
      <arg type="i" name="parentId" direction="in"/>
      <arg type="i" name="recursionDepth" direction="in"/>
      <arg type="as" name="propertyNames" direction="in"/>
      <arg type="u" name="revision" direction="out"/>
      <arg type="(ia{sv}av)" name="layout" direction="out"/>
    </method>
    <method name="GetGroupProperties">
      <arg type="ai" name="ids" direction="in"/>
      <arg type="as" name="propertyNames" direction="in"/>
      <arg type="a(ia{sv})" name="properties" direction="out"/>
    </method>
    <method name="GetProperty">
      <arg type="i" name="id" direction="in"/>
      <arg type="s" name="name" direction="in"/>
      <arg type="v" name="value" direction="out"/>
    </method>
    <method name="Event">
      <arg type="i" name="id" direction="in"/>
      <arg type="s" name="eventId" direction="in"/>
      <arg type="v" name="data" direction="in"/>
      <arg type="u" name="timestamp" direction="in"/>
    </method>
    <method name="EventGroup">
      <arg type="a(isvu)" name="events" direction="in"/>
      <arg type="ai" name="idErrors" direction="out"/>
    </method>
    <method name="AboutToShow">
      <arg type="i" name="id" direction="in"/>
      <arg type="b" name="needUpdate" direction="out"/>
    </method>
    <method name="AboutToShowGroup">
      <arg type="ai" name="ids" direction="in"/>
      <arg type="ai" name="updatesNeeded" direction="out"/>
      <arg type="ai" name="idErrors" direction="out"/>
    </method>
    <signal name="ItemsPropertiesUpdated">
      <arg type="a(ia{sv})" name="updatedProps"/>
      <arg type="a(ias)" name="removedProps"/>
    </signal>
    <signal name="LayoutUpdated">
      <arg type="u" name="revision"/>
      <arg type="i" name="parent"/>
    </signal>
  </interface>
  <interface name="org.freedesktop.DBus.Properties">
    <method name="Get"><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="v" direction="out"/></method>
    <method name="GetAll"><arg type="s" direction="in"/><arg type="a{sv}" direction="out"/></method>
  </interface>
  <interface name="org.freedesktop.DBus.Introspectable">
    <method name="Introspect"><arg type="s" direction="out"/></method>
  </interface>
</node>
)xml";

#endif // ROG_HAVE_DBUS

// ---------------------------------------------------------------------
// The icon: a screen on its stand, in white for the panel (GNOME's top bar
// is dark whatever the style), as ARGB32 in network byte order.
// ---------------------------------------------------------------------

struct IconImage {
    int size = 0;
    std::vector<unsigned char> argb;
};

float clamp01(float v)
{
    return std::clamp(v, 0.0f, 1.0f);
}

// How far (x, y) is from the segment a-b.
float segmentDistance(float x, float y, float ax, float ay, float bx, float by)
{
    const float dx = bx - ax;
    const float dy = by - ay;
    const float length2 = dx * dx + dy * dy;
    const float t = length2 > 0.0f ? clamp01(((x - ax) * dx + (y - ay) * dy) / length2) : 0.0f;
    return std::hypot(x - (ax + t * dx), y - (ay + t * dy));
}

IconImage drawIcon(int size)
{
    IconImage p;
    p.size = size;
    p.argb.assign(static_cast<size_t>(size) * static_cast<size_t>(size) * 4, 0);
    // Drawn on a grid of 22: the screen's outline, rounded; the stand under
    // it, a stem and a foot. Each a stroke with round ends, as far as a
    // pixel's centre is covered by it.
    const float s = static_cast<float>(size) / 22.0f;
    const float halfStroke = 0.85f * s;
    const float cx = 11.0f * s, cy = 9.25f * s;       // the screen's middle
    const float hw = 8.0f * s, hh = 5.5f * s;         // half its width and height
    const float radius = 1.8f * s;
    for (int py = 0; py < size; ++py) {
        for (int px = 0; px < size; ++px) {
            const float x = static_cast<float>(px) + 0.5f;
            const float y = static_cast<float>(py) + 0.5f;
            // The rounded rectangle's edge, by its signed distance.
            const float qx = std::fabs(x - cx) - (hw - radius);
            const float qy = std::fabs(y - cy) - (hh - radius);
            const float outside = std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f));
            const float edge = outside + std::min(std::max(qx, qy), 0.0f) - radius;
            float cover = clamp01(halfStroke - std::fabs(edge) + 0.5f);
            // The stem, from the screen down, and the foot.
            cover = std::max(cover, clamp01(halfStroke - segmentDistance(x, y, cx, cy + hh, cx, 18.4f * s) + 0.5f));
            cover = std::max(cover,
                             clamp01(halfStroke - segmentDistance(x, y, 7.4f * s, 18.4f * s, 14.6f * s, 18.4f * s) + 0.5f));
            unsigned char* out = &p.argb[(static_cast<size_t>(py) * static_cast<size_t>(size) + static_cast<size_t>(px)) * 4];
            out[0] = static_cast<unsigned char>(std::lround(cover * 255.0f));
            out[1] = out[2] = out[3] = 255;
        }
    }
    return p;
}

#if defined(ROG_HAVE_DBUS)

const std::vector<IconImage>& icons()
{
    static const std::vector<IconImage> all = [] {
        std::vector<IconImage> v;
        for (int size : { 16, 22, 24, 32, 48, 64 })
            v.push_back(drawIcon(size));
        return v;
    }();
    return all;
}

// ---------------------------------------------------------------------
// Marshalling.
// ---------------------------------------------------------------------

void appendString(DBusMessageIter* it, const std::string& value)
{
    const char* s = value.c_str();
    dbus_message_iter_append_basic(it, DBUS_TYPE_STRING, &s);
}

void appendVariant(DBusMessageIter* it, int type, const char* signature, const void* value)
{
    DBusMessageIter v;
    dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, signature, &v);
    dbus_message_iter_append_basic(&v, type, value);
    dbus_message_iter_close_container(it, &v);
}

void appendVariantString(DBusMessageIter* it, const std::string& value)
{
    const char* s = value.c_str();
    appendVariant(it, DBUS_TYPE_STRING, "s", &s);
}

void appendVariantBool(DBusMessageIter* it, bool value)
{
    const dbus_bool_t b = value ? TRUE : FALSE;
    appendVariant(it, DBUS_TYPE_BOOLEAN, "b", &b);
}

void appendPixmaps(DBusMessageIter* it, bool withIcons)
{
    DBusMessageIter array;
    dbus_message_iter_open_container(it, DBUS_TYPE_ARRAY, "(iiay)", &array);
    if (withIcons) {
        for (const IconImage& p : icons()) {
            DBusMessageIter entry;
            dbus_message_iter_open_container(&array, DBUS_TYPE_STRUCT, nullptr, &entry);
            const dbus_int32_t side = p.size;
            dbus_message_iter_append_basic(&entry, DBUS_TYPE_INT32, &side);
            dbus_message_iter_append_basic(&entry, DBUS_TYPE_INT32, &side);
            DBusMessageIter bytes;
            dbus_message_iter_open_container(&entry, DBUS_TYPE_ARRAY, "y", &bytes);
            const unsigned char* data = p.argb.data();
            dbus_message_iter_append_fixed_array(&bytes, DBUS_TYPE_BYTE, &data, static_cast<int>(p.argb.size()));
            dbus_message_iter_close_container(&entry, &bytes);
            dbus_message_iter_close_container(&array, &entry);
        }
    }
    dbus_message_iter_close_container(it, &array);
}

void appendVariantPixmaps(DBusMessageIter* it, bool withIcons)
{
    DBusMessageIter v;
    dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, "a(iiay)", &v);
    appendPixmaps(&v, withIcons);
    dbus_message_iter_close_container(it, &v);
}

void appendVariantToolTip(DBusMessageIter* it, const std::string& title, const std::string& text)
{
    DBusMessageIter v;
    dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, "(sa(iiay)ss)", &v);
    DBusMessageIter s;
    dbus_message_iter_open_container(&v, DBUS_TYPE_STRUCT, nullptr, &s);
    appendString(&s, "");
    appendPixmaps(&s, false);
    appendString(&s, title);
    appendString(&s, text);
    dbus_message_iter_close_container(&v, &s);
    dbus_message_iter_close_container(it, &v);
}

// One {sv} entry of an a{sv} being written: the key, and `value` writing
// the variant.
template <typename Value>
void appendEntry(DBusMessageIter* dict, const char* key, Value&& value)
{
    DBusMessageIter entry;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
    appendString(&entry, key);
    value(&entry);
    dbus_message_iter_close_container(dict, &entry);
}

// A menu item's properties, an a{sv}.
void appendMenuProperties(DBusMessageIter* it, int32_t id)
{
    DBusMessageIter dict;
    dbus_message_iter_open_container(it, DBUS_TYPE_ARRAY, "{sv}", &dict);
    if (id == kRoot) {
        appendEntry(&dict, "children-display", [](DBusMessageIter* e) { appendVariantString(e, "submenu"); });
    } else {
        for (const MenuItem& item : kMenu) {
            if (item.id != id)
                continue;
            if (item.label) {
                appendEntry(&dict, "label", [&](DBusMessageIter* e) { appendVariantString(e, item.label); });
                appendEntry(&dict, "enabled", [](DBusMessageIter* e) { appendVariantBool(e, true); });
            } else {
                appendEntry(&dict, "type", [](DBusMessageIter* e) { appendVariantString(e, "separator"); });
            }
            appendEntry(&dict, "visible", [](DBusMessageIter* e) { appendVariantBool(e, true); });
        }
    }
    dbus_message_iter_close_container(it, &dict);
}

bool knownMenuId(int32_t id)
{
    return id == kRoot || std::any_of(std::begin(kMenu), std::end(kMenu), [id](const MenuItem& m) { return m.id == id; });
}

// A layout node, (ia{sv}av): the item, and the root's items under it while
// `depth` allows (-1: all).
void appendLayout(DBusMessageIter* it, int32_t id, int32_t depth)
{
    DBusMessageIter node;
    dbus_message_iter_open_container(it, DBUS_TYPE_STRUCT, nullptr, &node);
    const dbus_int32_t nodeId = id;
    dbus_message_iter_append_basic(&node, DBUS_TYPE_INT32, &nodeId);
    appendMenuProperties(&node, id);
    DBusMessageIter children;
    dbus_message_iter_open_container(&node, DBUS_TYPE_ARRAY, "v", &children);
    if (id == kRoot && depth != 0) {
        for (const MenuItem& item : kMenu) {
            DBusMessageIter v;
            dbus_message_iter_open_container(&children, DBUS_TYPE_VARIANT, "(ia{sv}av)", &v);
            appendLayout(&v, item.id, depth > 0 ? depth - 1 : -1);
            dbus_message_iter_close_container(&children, &v);
        }
    }
    dbus_message_iter_close_container(&node, &children);
    dbus_message_iter_close_container(it, &node);
}

DBusHandlerResult replyWith(DBusConnection* conn, DBusMessage* reply)
{
    if (!reply)
        return DBUS_HANDLER_RESULT_NEED_MEMORY;
    dbus_connection_send(conn, reply, nullptr);
    dbus_message_unref(reply);
    return DBUS_HANDLER_RESULT_HANDLED;
}

DBusHandlerResult replyEmpty(DBusConnection* conn, DBusMessage* msg)
{
    return replyWith(conn, dbus_message_new_method_return(msg));
}

DBusHandlerResult replyError(DBusConnection* conn, DBusMessage* msg, const char* name, const char* text)
{
    return replyWith(conn, dbus_message_new_error(msg, name, text));
}

DBusHandlerResult replyIntrospection(DBusConnection* conn, DBusMessage* msg, const char* xml)
{
    DBusMessage* reply = dbus_message_new_method_return(msg);
    if (reply)
        dbus_message_append_args(reply, DBUS_TYPE_STRING, &xml, DBUS_TYPE_INVALID);
    return replyWith(conn, reply);
}

// The first two arguments as int32s, where they are.
bool readTwoInts(DBusMessage* msg, int32_t& a, int32_t& b)
{
    DBusError err;
    dbus_error_init(&err);
    dbus_int32_t x = 0, y = 0;
    const bool ok = dbus_message_get_args(msg, &err, DBUS_TYPE_INT32, &x, DBUS_TYPE_INT32, &y, DBUS_TYPE_INVALID);
    dbus_error_free(&err);
    a = x;
    b = y;
    return ok;
}

#endif // ROG_HAVE_DBUS

// ---------------------------------------------------------------------
// The XEmbed tray icon: a window of its own the tray manager -- on GNOME
// the shell, through the AppIndicator extension -- embeds. On an X
// connection of its own, which GLFW's event loop never sees.
// ---------------------------------------------------------------------

class XembedIcon
{
public:
    // A click on it, on the X thread: where the icon stands, in the
    // screen coordinates the windows use.
    std::function<void(const Rect& icon)> clicked;
    // The tray manager gone, on the X thread.
    std::function<void()> managerGone;

    ~XembedIcon() { stop(); }

    // Docked: false where there is no tray manager, or it did not take the
    // icon within a second.
    bool start()
    {
        m_display = XOpenDisplay(nullptr);
        if (!m_display)
            return false;
        const int screen = DefaultScreen(m_display);
        const ::Window root = RootWindow(m_display, screen);
        const std::string selection = "_NET_SYSTEM_TRAY_S" + std::to_string(screen);
        XGrabServer(m_display);
        m_manager = XGetSelectionOwner(m_display, XInternAtom(m_display, selection.c_str(), False));
        if (m_manager != None)
            XSelectInput(m_display, m_manager, StructureNotifyMask);
        XUngrabServer(m_display);
        XFlush(m_display);
        if (m_manager == None) {
            stop();
            return false;
        }

        // The visual the tray asks for -- one with alpha, so the icon
        // stands on the bar's own ground.
        m_visual = DefaultVisual(m_display, screen);
        m_depth = DefaultDepth(m_display, screen);
        const std::vector<unsigned long> visualId = cardinals(m_manager, "_NET_SYSTEM_TRAY_VISUAL", XA_VISUALID);
        if (!visualId.empty()) {
            XVisualInfo wanted{};
            wanted.visualid = static_cast<VisualID>(visualId.front());
            int count = 0;
            if (XVisualInfo* found = XGetVisualInfo(m_display, VisualIDMask, &wanted, &count)) {
                if (count > 0) {
                    m_visual = found[0].visual;
                    m_depth = found[0].depth;
                }
                XFree(found);
            }
        }
        m_colormap = XCreateColormap(m_display, root, m_visual, AllocNone);
        XSetWindowAttributes attributes{};
        attributes.colormap = m_colormap;
        attributes.background_pixel = 0;
        attributes.border_pixel = 0;
        attributes.event_mask = ExposureMask | StructureNotifyMask | ButtonPressMask | ButtonReleaseMask;
        m_window = XCreateWindow(m_display, root, 0, 0, static_cast<unsigned>(m_width),
                                 static_cast<unsigned>(m_height), 0, m_depth, InputOutput, m_visual,
                                 CWColormap | CWBackPixel | CWBorderPixel | CWEventMask, &attributes);
        m_gc = XCreateGC(m_display, m_window, 0, nullptr);

        // Named as the application's windows are: the shell keys the icon
        // by its class and gives its title to the screen reader.
        char className[] = "rog-monitor-tool";
        XClassHint hint{ className, className };
        XSetClassHint(m_display, m_window, &hint);
        XStoreName(m_display, m_window, "ROG Monitor Tool");
        const char* title = "ROG Monitor Tool";
        XChangeProperty(m_display, m_window, XInternAtom(m_display, "_NET_WM_NAME", False),
                        XInternAtom(m_display, "UTF8_STRING", False), 8, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(title), static_cast<int>(std::strlen(title)));
        const long pid = static_cast<long>(getpid());
        XChangeProperty(m_display, m_window, XInternAtom(m_display, "_NET_WM_PID", False), XA_CARDINAL, 32,
                        PropModeReplace, reinterpret_cast<const unsigned char*>(&pid), 1);
        // XEmbed version 0, to be mapped once embedded.
        const long info[2] = { 0, 1 };
        const Atom xembedInfo = XInternAtom(m_display, "_XEMBED_INFO", False);
        XChangeProperty(m_display, m_window, xembedInfo, xembedInfo, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(info), 2);

        // Asked to be docked, and waited for: the manager takes the window
        // into one of its own.
        XEvent dock{};
        dock.xclient.type = ClientMessage;
        dock.xclient.window = m_manager;
        dock.xclient.message_type = XInternAtom(m_display, "_NET_SYSTEM_TRAY_OPCODE", False);
        dock.xclient.format = 32;
        dock.xclient.data.l[0] = CurrentTime;
        dock.xclient.data.l[1] = 0;   // SYSTEM_TRAY_REQUEST_DOCK
        dock.xclient.data.l[2] = static_cast<long>(m_window);
        XSendEvent(m_display, m_manager, False, NoEventMask, &dock);
        XSync(m_display, False);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
        while (!m_embedded && std::chrono::steady_clock::now() < deadline) {
            while (XPending(m_display)) {
                XEvent e;
                XNextEvent(m_display, &e);
                handle(e);
            }
            if (!m_embedded) {
                pollfd p{ ConnectionNumber(m_display), POLLIN, 0 };
                poll(&p, 1, 50);
            }
        }
        if (!m_embedded) {
            logInfo(kLog) << "The system tray did not take the icon";
            stop();
            return false;
        }
        m_thread = std::thread([this] { run(); });
        return true;
    }

    void stop()
    {
        m_stop = true;
        if (m_thread.joinable())
            m_thread.join();
        if (!m_display)
            return;
        if (m_gc)
            XFreeGC(m_display, m_gc);
        if (m_window)
            XDestroyWindow(m_display, m_window);
        if (m_colormap)
            XFreeColormap(m_display, m_colormap);
        XCloseDisplay(m_display);
        m_display = nullptr;
        m_gc = nullptr;
        m_window = 0;
        m_colormap = 0;
    }

    // Where the tray last placed the icon; empty before it said.
    Rect geometry() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_geometry;
    }

private:
    std::vector<unsigned long> cardinals(::Window window, const char* name, Atom type)
    {
        Atom actual = None;
        int format = 0;
        unsigned long count = 0, remaining = 0;
        unsigned char* data = nullptr;
        std::vector<unsigned long> out;
        if (XGetWindowProperty(m_display, window, XInternAtom(m_display, name, False), 0, 16, False, type, &actual,
                               &format, &count, &remaining, &data)
                == Success
            && data) {
            if (format == 32) {
                const unsigned long* values = reinterpret_cast<const unsigned long*>(data);
                out.assign(values, values + count);
            }
            XFree(data);
        }
        return out;
    }

    void run()
    {
        const int fd = ConnectionNumber(m_display);
        while (!m_stop.load()) {
            while (XPending(m_display)) {
                XEvent e;
                XNextEvent(m_display, &e);
                handle(e);
            }
            pollfd p{ fd, POLLIN, 0 };
            poll(&p, 1, 200);
        }
    }

    void handle(XEvent& e)
    {
        switch (e.type) {
        case ReparentNotify:
            if (e.xreparent.window == m_window) {
                m_embedded = e.xreparent.parent != RootWindow(m_display, DefaultScreen(m_display));
                // The window the tray holds the icon in, which it moves
                // along the bar as icons come and go: followed.
                if (m_embedded && e.xreparent.parent != m_parent) {
                    m_parent = e.xreparent.parent;
                    XSelectInput(m_display, m_parent, StructureNotifyMask);
                }
                placed();
            }
            break;
        case ConfigureNotify:
            if (e.xconfigure.window == m_parent) {
                placed();
                break;
            }
            if (e.xconfigure.window != m_window)
                break;
            placed();
            if (e.xconfigure.width != m_width || e.xconfigure.height != m_height) {
                m_width = e.xconfigure.width;
                m_height = e.xconfigure.height;
                draw();
            }
            // The shell's own, sent: where the icon stands on screen, which
            // the window itself -- embedded off it -- does not.
            if (e.xconfigure.send_event) {
                const Rect at(e.xconfigure.x, e.xconfigure.y, e.xconfigure.width, e.xconfigure.height);
                std::lock_guard<std::mutex> lock(m_mutex);
                if (at.x != m_geometry.x || at.y != m_geometry.y || at.width != m_geometry.width
                    || at.height != m_geometry.height)
                    logDebug(kLog) << "Tray icon at" << at.x << at.y << at.width << "x" << at.height;
                m_geometry = at;
            }
            break;
        case Expose:
            if (e.xexpose.window == m_window && e.xexpose.count == 0)
                draw();
            break;
        case ButtonPress:
            if (e.xbutton.window == m_window)
                m_pressed = static_cast<int>(e.xbutton.button);
            break;
        case ButtonRelease:
            // Left or right, as macOS's status item takes either; a wheel's
            // steps (4 to 7) are no click.
            if (e.xbutton.window == m_window && static_cast<int>(e.xbutton.button) == m_pressed
                && e.xbutton.button <= Button3) {
                Rect icon = geometry();
                // The shell clicks the icon's centre, in screen coordinates.
                if (e.xbutton.x_root != 0 || e.xbutton.y_root != 0)
                    icon = Rect(e.xbutton.x_root - m_width / 2, e.xbutton.y_root - m_height / 2, m_width,
                                       m_height);
                if (clicked)
                    clicked(icon);
            }
            m_pressed = 0;
            break;
        case DestroyNotify:
            if (e.xdestroywindow.window == m_manager) {
                m_manager = None;
                if (managerGone)
                    managerGone();
            }
            break;
        default:
            break;
        }
    }

    // Where the icon's window stands on the screen: the shell keeps the
    // window it embeds the icon in where the icon is drawn on the bar. One
    // off the screen -- parked there by a tray that draws it elsewhere --
    // says nothing; the shell's own word (a ConfigureNotify it sends) or a
    // click then does.
    void placed()
    {
        if (!m_embedded)
            return;
        const ::Window root = RootWindow(m_display, DefaultScreen(m_display));
        int x = 0, y = 0;
        ::Window child = None;
        if (!XTranslateCoordinates(m_display, m_window, root, 0, 0, &x, &y, &child))
            return;
        const int screenWidth = DisplayWidth(m_display, DefaultScreen(m_display));
        const int screenHeight = DisplayHeight(m_display, DefaultScreen(m_display));
        // Just embedded, the window stands at the screen's corner and then
        // a pixel wide until the shell has laid the bar out: the corner is
        // no place for an icon, and a pixel's width is taken as the bar's
        // usual 16.
        if ((x == 0 && y == 0) || x < 0 || y < 0 || x + m_width > screenWidth || y + m_height > screenHeight)
            return;
        constexpr int kUsualSide = 16;
        const Rect at(x, y, m_width > 1 ? m_width : kUsualSide, m_height > 1 ? m_height : kUsualSide);
        std::lock_guard<std::mutex> lock(m_mutex);
        if (at.x != m_geometry.x || at.y != m_geometry.y || at.width != m_geometry.width
            || at.height != m_geometry.height)
            logDebug(kLog) << "Tray icon at" << at.x << at.y << at.width << "x" << at.height;
        m_geometry = at;
    }

    void draw()
    {
        if (!m_window || m_width <= 0 || m_height <= 0)
            return;
        const int side = std::max(1, std::min(m_width, m_height));
        auto cached = m_icons.find(side);
        if (cached == m_icons.end())
            cached = m_icons.emplace(side, drawIcon(side)).first;
        const IconImage& icon = cached->second;

        // White, its alpha premultiplied where the visual has alpha; on
        // black where it has not.
        const bool alpha = m_depth == 32;
        const auto channel = [](unsigned long mask, unsigned value) -> unsigned long {
            if (!mask)
                return 0;
            int shift = 0;
            while (!((mask >> shift) & 1))
                ++shift;
            int bits = 0;
            while ((mask >> (shift + bits)) & 1)
                ++bits;
            return (static_cast<unsigned long>(value >> (8 - std::min(bits, 8))) << shift) & mask;
        };
        const unsigned long colour = m_visual->red_mask | m_visual->green_mask | m_visual->blue_mask;
        const unsigned long alphaMask = alpha ? (0xFFFFFFFFul & ~colour) : 0;

        const size_t count = static_cast<size_t>(m_width) * static_cast<size_t>(m_height);
        // malloc'd: XDestroyImage frees it.
        auto* pixels = static_cast<uint32_t*>(std::calloc(count, sizeof(uint32_t)));
        if (!pixels)
            return;
        const int left = (m_width - side) / 2;
        const int top = (m_height - side) / 2;
        for (int y = 0; y < side; ++y) {
            for (int x = 0; x < side; ++x) {
                const unsigned a = icon.argb[(static_cast<size_t>(y) * static_cast<size_t>(side) + static_cast<size_t>(x)) * 4];
                pixels[static_cast<size_t>(top + y) * static_cast<size_t>(m_width) + static_cast<size_t>(left + x)] =
                    static_cast<uint32_t>(channel(alphaMask, a) | channel(m_visual->red_mask, a)
                                          | channel(m_visual->green_mask, a) | channel(m_visual->blue_mask, a));
            }
        }
        XImage* image = XCreateImage(m_display, m_visual, static_cast<unsigned>(m_depth), ZPixmap, 0,
                                     reinterpret_cast<char*>(pixels), static_cast<unsigned>(m_width),
                                     static_cast<unsigned>(m_height), 32, 0);
        if (!image) {
            std::free(pixels);
            return;
        }
        XPutImage(m_display, m_window, m_gc, image, 0, 0, 0, 0, static_cast<unsigned>(m_width),
                  static_cast<unsigned>(m_height));
        XDestroyImage(image);
        XFlush(m_display);
    }

    Display* m_display = nullptr;
    ::Window m_manager = None;
    ::Window m_window = 0;
    ::Window m_parent = None;
    Visual* m_visual = nullptr;
    int m_depth = 24;
    Colormap m_colormap = 0;
    GC m_gc = nullptr;
    int m_width = 22;
    int m_height = 22;
    bool m_embedded = false;
    int m_pressed = 0;
    std::map<int, IconImage> m_icons;
    std::thread m_thread;
    std::atomic<bool> m_stop{ false };
    mutable std::mutex m_mutex;
    Rect m_geometry;
};

} // namespace

// ---------------------------------------------------------------------

struct TrayIcon::Impl {
    TrayIcon* self = nullptr;
    // Whether `self` is still there for what the bus thread posts; the main
    // thread alone reads and clears it.
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    // Shown, one way or the other.
    bool available = false;
    // The XEmbed icon, where that is the way.
    std::unique_ptr<XembedIcon> xembed;

#if defined(ROG_HAVE_DBUS)
    // The StatusNotifierItem, where that is.
    DBusConnection* conn = nullptr;
    std::string service;
    bool registered = false;
    std::thread thread;
    std::atomic<bool> stop{ false };
#endif

    mutable std::mutex mutex;
    std::string toolTip;
    // Where the pointer was at the last Activate, around which the popup
    // opens; empty until there was one.
    Rect lastClick;

    // Runs `work` with the icon on the main thread, if it is still there.
    template <typename Work>
    void post(Work work)
    {
        TrayIcon* owner = self;
        std::shared_ptr<bool> flag = alive;
        MainThread::post([owner, flag, work] {
            if (*flag)
                work(*owner);
        });
    }

#if defined(ROG_HAVE_DBUS)
    bool callWatcherBool(const char* property)
    {
        DBusMessage* msg = dbus_message_new_method_call(kWatcher, kWatcherPath, kProperties, "Get");
        if (!msg)
            return false;
        const char* iface = kWatcher;
        dbus_message_append_args(msg, DBUS_TYPE_STRING, &iface, DBUS_TYPE_STRING, &property, DBUS_TYPE_INVALID);
        DBusError err;
        dbus_error_init(&err);
        DBusMessage* reply = dbus_connection_send_with_reply_and_block(conn, msg, kCallTimeoutMs, &err);
        dbus_message_unref(msg);
        bool value = false;
        if (reply) {
            DBusMessageIter it, v;
            if (dbus_message_iter_init(reply, &it) && dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_VARIANT) {
                dbus_message_iter_recurse(&it, &v);
                if (dbus_message_iter_get_arg_type(&v) == DBUS_TYPE_BOOLEAN) {
                    dbus_bool_t b = FALSE;
                    dbus_message_iter_get_basic(&v, &b);
                    value = b;
                }
            }
            dbus_message_unref(reply);
        }
        dbus_error_free(&err);
        return value;
    }

    // Tells the watcher the item is here. `wait`: for its answer, which
    // the bus thread cannot while it dispatches.
    bool registerWithWatcher(bool wait)
    {
        DBusMessage* msg =
            dbus_message_new_method_call(kWatcher, kWatcherPath, kWatcher, "RegisterStatusNotifierItem");
        if (!msg)
            return false;
        const char* name = service.c_str();
        dbus_message_append_args(msg, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID);
        bool ok = true;
        if (wait) {
            DBusError err;
            dbus_error_init(&err);
            DBusMessage* reply = dbus_connection_send_with_reply_and_block(conn, msg, kCallTimeoutMs, &err);
            ok = reply != nullptr;
            if (!ok)
                logWarning(kLog) << "The StatusNotifierWatcher refused the icon:" << (err.message ? err.message : "");
            if (reply)
                dbus_message_unref(reply);
            dbus_error_free(&err);
        } else {
            dbus_message_set_no_reply(msg, TRUE);
            dbus_connection_send(conn, msg, nullptr);
        }
        dbus_message_unref(msg);
        return ok;
    }

    void emitSignal(const char* member)
    {
        DBusMessage* sig = dbus_message_new_signal(kItemPath, kItemInterface, member);
        if (!sig)
            return;
        dbus_connection_send(conn, sig, nullptr);
        dbus_message_unref(sig);
        dbus_connection_flush(conn);
    }

    void activated(int32_t x, int32_t y)
    {
        // Ubuntu's extension and KDE both send where the pointer is; a
        // host that sends nothing leaves the guess (TrayIcon::geometry()).
        if (x != 0 || y != 0) {
            std::lock_guard<std::mutex> lock(mutex);
            lastClick = Rect(x - 12, y - 12, 24, 24);
        }
        post([](TrayIcon& icon) {
            if (icon.activated)
                icon.activated(icon.geometry());
        });
    }

    void menuClicked(int32_t id)
    {
        switch (id) {
        case kInputs:
            post([](TrayIcon& icon) {
                if (icon.activated)
                    icon.activated(icon.geometry());
            });
            break;
        case kQuit:
            post([](TrayIcon& icon) {
                if (icon.quitRequested)
                    icon.quitRequested();
            });
            break;
        default:
            break;
        }
    }

    // org.kde.StatusNotifierItem's properties, by name, into a variant.
    bool appendItemProperty(DBusMessageIter* it, const std::string& name)
    {
        std::string tip;
        {
            std::lock_guard<std::mutex> lock(mutex);
            tip = toolTip;
        }
        if (name == "Category")
            appendVariantString(it, "ApplicationStatus");
        else if (name == "Id")
            appendVariantString(it, "rog-monitor-tool");
        else if (name == "Title")
            appendVariantString(it, "ROG Monitor Tool");
        else if (name == "Status")
            appendVariantString(it, "Active");
        else if (name == "WindowId") {
            const dbus_int32_t none = 0;
            appendVariant(it, DBUS_TYPE_INT32, "i", &none);
        } else if (name == "IconName" || name == "OverlayIconName" || name == "AttentionIconName"
                   || name == "AttentionMovieName" || name == "IconThemePath")
            appendVariantString(it, "");
        else if (name == "IconPixmap")
            appendVariantPixmaps(it, true);
        else if (name == "OverlayIconPixmap" || name == "AttentionIconPixmap")
            appendVariantPixmaps(it, false);
        else if (name == "ToolTip")
            appendVariantToolTip(it, "ROG Monitor Tool", tip);
        else if (name == "ItemIsMenu")
            appendVariantBool(it, false);
        else if (name == "Menu") {
            const char* path = kMenuPath;
            appendVariant(it, DBUS_TYPE_OBJECT_PATH, "o", &path);
        } else
            return false;
        return true;
    }

    bool appendMenuBusProperty(DBusMessageIter* it, const std::string& name)
    {
        if (name == "Version") {
            const dbus_uint32_t version = 3;
            appendVariant(it, DBUS_TYPE_UINT32, "u", &version);
        } else if (name == "TextDirection")
            appendVariantString(it, "ltr");
        else if (name == "Status")
            appendVariantString(it, "normal");
        else if (name == "IconThemePath") {
            DBusMessageIter v, a;
            dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, "as", &v);
            dbus_message_iter_open_container(&v, DBUS_TYPE_ARRAY, "s", &a);
            dbus_message_iter_close_container(&v, &a);
            dbus_message_iter_close_container(it, &v);
        } else
            return false;
        return true;
    }

    // org.freedesktop.DBus.Properties for either object.
    DBusHandlerResult properties(DBusConnection* c, DBusMessage* msg, bool menu)
    {
        const char* member = dbus_message_get_member(msg);
        const char* iface = nullptr;
        const char* name = nullptr;
        DBusError err;
        dbus_error_init(&err);
        if (std::strcmp(member, "Get") == 0
            && dbus_message_get_args(msg, &err, DBUS_TYPE_STRING, &iface, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID)) {
            DBusMessage* reply = dbus_message_new_method_return(msg);
            DBusMessageIter it;
            dbus_message_iter_init_append(reply, &it);
            const bool known = menu ? appendMenuBusProperty(&it, name) : appendItemProperty(&it, name);
            if (!known) {
                dbus_message_unref(reply);
                return replyError(c, msg, DBUS_ERROR_UNKNOWN_PROPERTY, "No such property");
            }
            return replyWith(c, reply);
        }
        dbus_error_free(&err);
        if (std::strcmp(member, "GetAll") == 0) {
            DBusMessage* reply = dbus_message_new_method_return(msg);
            DBusMessageIter it, dict;
            dbus_message_iter_init_append(reply, &it);
            dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "{sv}", &dict);
            static const char* const kItemNames[] = { "Category", "Id", "Title", "Status", "WindowId", "IconName",
                                                      "IconPixmap", "OverlayIconName", "OverlayIconPixmap",
                                                      "AttentionIconName", "AttentionIconPixmap",
                                                      "AttentionMovieName", "ToolTip", "ItemIsMenu", "Menu",
                                                      "IconThemePath" };
            static const char* const kMenuNames[] = { "Version", "TextDirection", "Status", "IconThemePath" };
            if (menu) {
                for (const char* n : kMenuNames)
                    appendEntry(&dict, n, [&](DBusMessageIter* e) { appendMenuBusProperty(e, n); });
            } else {
                for (const char* n : kItemNames)
                    appendEntry(&dict, n, [&](DBusMessageIter* e) { appendItemProperty(e, n); });
            }
            dbus_message_iter_close_container(&it, &dict);
            return replyWith(c, reply);
        }
        if (std::strcmp(member, "Set") == 0)
            return replyError(c, msg, DBUS_ERROR_PROPERTY_READ_ONLY, "The properties are read only");
        return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    }

    DBusHandlerResult item(DBusConnection* c, DBusMessage* msg)
    {
        const char* iface = dbus_message_get_interface(msg);
        const char* member = dbus_message_get_member(msg);
        if (!member)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        if (iface && std::strcmp(iface, kIntrospectable) == 0 && std::strcmp(member, "Introspect") == 0)
            return replyIntrospection(c, msg, kItemIntrospection);
        if (iface && std::strcmp(iface, kProperties) == 0)
            return properties(c, msg, false);
        if (iface && std::strcmp(iface, kItemInterface) != 0)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        int32_t x = 0, y = 0;
        if (std::strcmp(member, "Activate") == 0 || std::strcmp(member, "SecondaryActivate") == 0) {
            readTwoInts(msg, x, y);
            activated(x, y);
            return replyEmpty(c, msg);
        }
        // The menu is the host's to show (Menu); the rest has nothing to do.
        if (std::strcmp(member, "ContextMenu") == 0 || std::strcmp(member, "Scroll") == 0)
            return replyEmpty(c, msg);
        return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    }

    DBusHandlerResult menu(DBusConnection* c, DBusMessage* msg)
    {
        const char* iface = dbus_message_get_interface(msg);
        const char* member = dbus_message_get_member(msg);
        if (!member)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        if (iface && std::strcmp(iface, kIntrospectable) == 0 && std::strcmp(member, "Introspect") == 0)
            return replyIntrospection(c, msg, kMenuIntrospection);
        if (iface && std::strcmp(iface, kProperties) == 0)
            return properties(c, msg, true);
        if (iface && std::strcmp(iface, kMenuInterface) != 0)
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;

        DBusMessageIter args;
        const bool hasArgs = dbus_message_iter_init(msg, &args);
        const auto readInt = [&](int32_t& out) {
            if (!hasArgs || dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_INT32)
                return false;
            dbus_int32_t v = 0;
            dbus_message_iter_get_basic(&args, &v);
            out = v;
            dbus_message_iter_next(&args);
            return true;
        };

        if (std::strcmp(member, "GetLayout") == 0) {
            int32_t parent = 0, depth = -1;
            readInt(parent);
            readInt(depth);
            if (!knownMenuId(parent))
                return replyError(c, msg, DBUS_ERROR_INVALID_ARGS, "No such menu item");
            DBusMessage* reply = dbus_message_new_method_return(msg);
            DBusMessageIter it;
            dbus_message_iter_init_append(reply, &it);
            const dbus_uint32_t revision = 1;
            dbus_message_iter_append_basic(&it, DBUS_TYPE_UINT32, &revision);
            appendLayout(&it, parent, depth);
            return replyWith(c, reply);
        }
        if (std::strcmp(member, "GetGroupProperties") == 0) {
            std::vector<int32_t> ids;
            if (hasArgs && dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_ARRAY) {
                DBusMessageIter a;
                dbus_message_iter_recurse(&args, &a);
                while (dbus_message_iter_get_arg_type(&a) == DBUS_TYPE_INT32) {
                    dbus_int32_t v = 0;
                    dbus_message_iter_get_basic(&a, &v);
                    ids.push_back(v);
                    dbus_message_iter_next(&a);
                }
            }
            // None asked for: all.
            if (ids.empty()) {
                ids.push_back(kRoot);
                for (const MenuItem& m : kMenu)
                    ids.push_back(m.id);
            }
            DBusMessage* reply = dbus_message_new_method_return(msg);
            DBusMessageIter it, array;
            dbus_message_iter_init_append(reply, &it);
            dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "(ia{sv})", &array);
            for (int32_t id : ids) {
                if (!knownMenuId(id))
                    continue;
                DBusMessageIter entry;
                dbus_message_iter_open_container(&array, DBUS_TYPE_STRUCT, nullptr, &entry);
                const dbus_int32_t v = id;
                dbus_message_iter_append_basic(&entry, DBUS_TYPE_INT32, &v);
                appendMenuProperties(&entry, id);
                dbus_message_iter_close_container(&array, &entry);
            }
            dbus_message_iter_close_container(&it, &array);
            return replyWith(c, reply);
        }
        if (std::strcmp(member, "GetProperty") == 0) {
            int32_t id = -1;
            readInt(id);
            const char* name = nullptr;
            if (hasArgs && dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_STRING)
                dbus_message_iter_get_basic(&args, &name);
            const MenuItem* found = nullptr;
            for (const MenuItem& m : kMenu)
                if (m.id == id)
                    found = &m;
            if (!found || !name)
                return replyError(c, msg, DBUS_ERROR_INVALID_ARGS, "No such menu item or property");
            DBusMessage* reply = dbus_message_new_method_return(msg);
            DBusMessageIter it;
            dbus_message_iter_init_append(reply, &it);
            if (std::strcmp(name, "label") == 0 && found->label)
                appendVariantString(&it, found->label);
            else if (std::strcmp(name, "type") == 0)
                appendVariantString(&it, found->label ? "standard" : "separator");
            else if (std::strcmp(name, "enabled") == 0 || std::strcmp(name, "visible") == 0)
                appendVariantBool(&it, true);
            else {
                dbus_message_unref(reply);
                return replyError(c, msg, DBUS_ERROR_INVALID_ARGS, "No such property");
            }
            return replyWith(c, reply);
        }
        if (std::strcmp(member, "Event") == 0) {
            int32_t id = -1;
            readInt(id);
            const char* event = nullptr;
            if (hasArgs && dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_STRING)
                dbus_message_iter_get_basic(&args, &event);
            if (event && std::strcmp(event, "clicked") == 0)
                menuClicked(id);
            return replyEmpty(c, msg);
        }
        if (std::strcmp(member, "EventGroup") == 0) {
            if (hasArgs && dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_ARRAY) {
                DBusMessageIter a;
                dbus_message_iter_recurse(&args, &a);
                while (dbus_message_iter_get_arg_type(&a) == DBUS_TYPE_STRUCT) {
                    DBusMessageIter e;
                    dbus_message_iter_recurse(&a, &e);
                    dbus_int32_t id = -1;
                    const char* event = nullptr;
                    if (dbus_message_iter_get_arg_type(&e) == DBUS_TYPE_INT32) {
                        dbus_message_iter_get_basic(&e, &id);
                        dbus_message_iter_next(&e);
                        if (dbus_message_iter_get_arg_type(&e) == DBUS_TYPE_STRING)
                            dbus_message_iter_get_basic(&e, &event);
                    }
                    if (event && std::strcmp(event, "clicked") == 0)
                        menuClicked(id);
                    dbus_message_iter_next(&a);
                }
            }
            DBusMessage* reply = dbus_message_new_method_return(msg);
            DBusMessageIter it, none;
            dbus_message_iter_init_append(reply, &it);
            dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "i", &none);
            dbus_message_iter_close_container(&it, &none);
            return replyWith(c, reply);
        }
        if (std::strcmp(member, "AboutToShow") == 0) {
            DBusMessage* reply = dbus_message_new_method_return(msg);
            const dbus_bool_t needUpdate = FALSE;
            dbus_message_append_args(reply, DBUS_TYPE_BOOLEAN, &needUpdate, DBUS_TYPE_INVALID);
            return replyWith(c, reply);
        }
        if (std::strcmp(member, "AboutToShowGroup") == 0) {
            DBusMessage* reply = dbus_message_new_method_return(msg);
            DBusMessageIter it, a, b;
            dbus_message_iter_init_append(reply, &it);
            dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "i", &a);
            dbus_message_iter_close_container(&it, &a);
            dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "i", &b);
            dbus_message_iter_close_container(&it, &b);
            return replyWith(c, reply);
        }
        return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    }

    // The watcher coming and going: the desktop's shell restarted, the
    // extension turned off or on.
    DBusHandlerResult filter(DBusMessage* msg)
    {
        if (!dbus_message_is_signal(msg, DBUS_INTERFACE_DBUS, "NameOwnerChanged"))
            return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
        const char* name = nullptr;
        const char* before = nullptr;
        const char* after = nullptr;
        DBusError err;
        dbus_error_init(&err);
        if (dbus_message_get_args(msg, &err, DBUS_TYPE_STRING, &name, DBUS_TYPE_STRING, &before, DBUS_TYPE_STRING,
                                  &after, DBUS_TYPE_INVALID)
            && std::strcmp(name, kWatcher) == 0) {
            if (after && *after) {
                logInfo(kLog) << "The StatusNotifierWatcher is back: the icon registered again";
                registerWithWatcher(false);
            } else {
                logWarning(kLog) << "The StatusNotifierWatcher went away";
                post([](TrayIcon& icon) {
                    if (icon.lost)
                        icon.lost();
                });
            }
        }
        dbus_error_free(&err);
        return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    }

    static DBusHandlerResult onItem(DBusConnection* c, DBusMessage* msg, void* user)
    {
        return static_cast<Impl*>(user)->item(c, msg);
    }
    static DBusHandlerResult onMenu(DBusConnection* c, DBusMessage* msg, void* user)
    {
        return static_cast<Impl*>(user)->menu(c, msg);
    }
    static DBusHandlerResult onFilter(DBusConnection*, DBusMessage* msg, void* user)
    {
        return static_cast<Impl*>(user)->filter(msg);
    }
#endif // ROG_HAVE_DBUS

    // The tray: XEmbed on GNOME, where a click on a StatusNotifierItem
    // gets its menu; a StatusNotifierItem elsewhere; XEmbed where there is
    // nothing else. ROG_TRAY names one.
    bool start()
    {
        const char* forced = std::getenv("ROG_TRAY");
        const std::string only = forced ? forced : "";
        const char* desktop = std::getenv("XDG_CURRENT_DESKTOP");
        const bool gnome = desktop && std::strstr(desktop, "GNOME");
        if (only == "xembed")
            return startXembed();
        if (only == "sni")
            return startSni();
        if (gnome && startXembed())
            return true;
        return startSni() || startXembed();
    }

    bool startXembed()
    {
        auto icon = std::make_unique<XembedIcon>();
        icon->clicked = [this](const Rect& at) {
            post([at](TrayIcon& tray) {
                if (tray.activated)
                    tray.activated(at.isEmpty() ? tray.geometry() : at);
            });
        };
        icon->managerGone = [this] {
            logWarning(kLog) << "The system tray went away";
            post([](TrayIcon& tray) {
                if (tray.lost)
                    tray.lost();
            });
        };
        if (!icon->start())
            return false;
        xembed = std::move(icon);
        logInfo(kLog) << "Tray icon docked in the system tray (XEmbed)";
        return true;
    }

#if !defined(ROG_HAVE_DBUS)
    // Built without libdbus: no StatusNotifierItem.
    bool startSni() { return false; }
#else
    bool startSni()
    {
        dbus_threads_init_default();
        DBusError err;
        dbus_error_init(&err);
        // A connection of its own: whatever else in the process speaks on
        // the session bus keeps its own.
        conn = dbus_bus_get_private(DBUS_BUS_SESSION, &err);
        if (!conn) {
            dbus_error_free(&err);
            return false;
        }
        dbus_connection_set_exit_on_disconnect(conn, FALSE);

        // Only where something will show it: a watcher, and a host
        // registered with it (a panel, the extension).
        if (!dbus_bus_name_has_owner(conn, kWatcher, &err) || !callWatcherBool("IsStatusNotifierHostRegistered")) {
            dbus_error_free(&err);
            logInfo(kLog) << "No StatusNotifierItem host on the session bus: no tray icon";
            return false;
        }

        service = "org.kde.StatusNotifierItem-" + std::to_string(getpid()) + "-1";
        if (dbus_bus_request_name(conn, service.c_str(), DBUS_NAME_FLAG_DO_NOT_QUEUE, &err)
            != DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER) {
            dbus_error_free(&err);
            return false;
        }
        static const DBusObjectPathVTable itemTable = { nullptr, &Impl::onItem, nullptr, nullptr, nullptr, nullptr };
        static const DBusObjectPathVTable menuTable = { nullptr, &Impl::onMenu, nullptr, nullptr, nullptr, nullptr };
        if (!dbus_connection_register_object_path(conn, kItemPath, &itemTable, this)
            || !dbus_connection_register_object_path(conn, kMenuPath, &menuTable, this))
            return false;
        dbus_connection_add_filter(conn, &Impl::onFilter, this, nullptr);
        dbus_bus_add_match(conn,
                           "type='signal',sender='org.freedesktop.DBus',interface='org.freedesktop.DBus',"
                           "member='NameOwnerChanged',arg0='org.kde.StatusNotifierWatcher'",
                           &err);
        dbus_error_free(&err);

        if (!registerWithWatcher(true))
            return false;
        registered = true;
        logInfo(kLog) << "Tray icon registered as" << service;

        thread = std::thread([this] {
            while (!stop.load() && dbus_connection_read_write_dispatch(conn, 200)) {
            }
        });
        return true;
    }
#endif // ROG_HAVE_DBUS

    void shutdown()
    {
        xembed.reset();
#if defined(ROG_HAVE_DBUS)
        stop = true;
        if (thread.joinable())
            thread.join();
        if (conn) {
            dbus_connection_close(conn);
            dbus_connection_unref(conn);
            conn = nullptr;
        }
        registered = false;
#endif
    }
};

TrayIcon::TrayIcon()
    : d(std::make_unique<Impl>())
{
    d->self = this;
    d->available = d->start();
    if (!d->available)
        d->shutdown();
}

TrayIcon::~TrayIcon()
{
    *d->alive = false;
    d->shutdown();
}

bool TrayIcon::available() const
{
    return d->available;
}

void TrayIcon::setToolTip(const std::string& text)
{
    {
        std::lock_guard<std::mutex> lock(d->mutex);
        if (d->toolTip == text)
            return;
        d->toolTip = text;
    }
#if defined(ROG_HAVE_DBUS)
    if (d->registered)
        d->emitSignal("NewToolTip");
#endif
}

Rect TrayIcon::geometry() const
{
    // Where the system tray said the icon stands.
    if (d->xembed) {
        const Rect icon = d->xembed->geometry();
        if (!icon.isEmpty())
            return icon;
    }
    {
        std::lock_guard<std::mutex> lock(d->mutex);
        if (!d->lastClick.isEmpty())
            return d->lastClick;
    }
    // Before the first click: where the desktop keeps its tray -- the
    // right end of the panel the work area leaves room for, the top bar on
    // GNOME, a panel at the bottom on KDE.
    const Screen screen = Application::primaryScreen();
    const Rect whole = screen.geometry;
    const Rect work = workArea(screen.availableGeometry);
    constexpr int kIcon = 24;
    const int x = whole.right() - 4 * kIcon;
    if (work.bottom() < whole.bottom() && work.top() <= whole.top())
        return Rect(x, work.bottom() + 1, kIcon, whole.bottom() - work.bottom());
    return Rect(x, whole.top(), kIcon, std::max(kIcon, work.top() - whole.top()));
}

void TrayIcon::showInDock(bool) {}

void TrayIcon::activateApplication() {}

void TrayIcon::onQuit(std::function<void()>) {}

} // namespace rog::ui
