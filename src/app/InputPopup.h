#pragma once

#include "app/Desktop.h"
#include "ui/Geometry.h"
#include "ui/Surface.h"

#include <chrono>

namespace rog::ui {

class MonitorController;
class PopupBody;

// The popup the tray icon opens: the monitor's name over its inputs, each a
// button that sends the monitor to it, and under them the brightness and
// the switch that has the application start with the session.
//
// A borderless window standing by the icon -- under it on macOS's menu bar
// and GNOME's top bar, over it on a taskbar at the bottom -- and gone as
// soon as anything else is clicked: another window, or the desktop's
// background.
class InputPopup : public Surface
{
public:
    static constexpr int kWidth = 340;

    explicit InputPopup(MonitorController* controller);

    // Shown by the icon at `icon` (screen coordinates), or hidden where it
    // shows.
    void toggleAt(const Rect& icon);
    void showAt(const Rect& icon);
    // With no tray to stand by: in the middle of the screen.
    void showCentred();

    // The door glyph was clicked.
    Signal<> quitRequested;
    // It went: by a click elsewhere, Escape, or a switch made.
    Signal<> dismissed;

protected:
    void activeChangeEvent(bool active) override;
    void keyPressEvent(KeyEvent& e) override;
    void hideEvent() override;
    void paintOverlay(Painter& painter) override;
    void hoverChanged(Widget* widget, const Point& pointer) override;
    void pressed() override;

private:
    // The popup as tall as what it shows needs, and where it stands kept.
    void fit();
    void place();
    void open();
    void dismiss();

    MonitorController* m_controller;
    PopupBody* m_body = nullptr;
    // A click on the desktop's background takes no focus from the popup on
    // GNOME: told of it, while the popup shows (Desktop.h).
    BackgroundClicks m_background { [this] { dismiss(); } };
    // The icon it stands by; empty while it stands in the middle.
    Rect m_icon;
    std::chrono::steady_clock::time_point m_hiddenAt {};
};

} // namespace rog::ui
