#pragma once

#include "ui/Geometry.h"

#include <functional>
#include <memory>
#include <string>

namespace rog::ui {

// The application's icon in the system's tray: on macOS a status item in
// the menu bar, on Windows an icon in the notification area, on Linux an
// XEmbed tray icon (GNOME with the AppIndicator extension Ubuntu ships) or a
// StatusNotifierItem (KDE).
//
// A click on it calls activated() with the icon's rectangle in the screen
// coordinates the windows use, for the popup to stand by it.
class TrayIcon
{
public:
    TrayIcon();
    ~TrayIcon();
    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    // Whether the icon shows: not where the desktop has no tray, or none
    // yet -- as a session starts, the tray may come after the application.
    bool available() const;
    void setToolTip(const std::string& text);
    // Where the icon is, in screen coordinates; empty where that is not
    // known (yet).
    Rect geometry() const;

    std::function<void(const Rect& icon)> activated;
    // Windows: the second click of a double click on it, for the popup to
    // show whatever the first did -- by the time it comes, its press has
    // taken the focus off the popup the first click opened, and hidden it.
    std::function<void(const Rect& icon)> doubleClicked;
    // Its context menu's Quit (Windows' right click, a StatusNotifierItem's
    // menu); macOS's app menu Quit (Cmd-Q) too, see onQuit().
    std::function<void()> quitRequested;
    // Linux: the tray went away (the desktop's StatusNotifierWatcher gone,
    // the extension turned off).
    std::function<void()> lost;

    // The application on the Dock and in the menu bar (macOS: the regular
    // activation policy) or only in the tray (the accessory one). Nothing
    // elsewhere.
    static void showInDock(bool shown);
    // Brings the application forward, a window of it to take the keyboard
    // -- on macOS also while it has no Dock icon.
    static void activateApplication();
    // macOS: the app menu's Quit (Cmd-Q) and the quit Apple Event call
    // `quit`.
    static void onQuit(std::function<void()> quit);

    struct Impl;

private:
    std::unique_ptr<Impl> d;
};

} // namespace rog::ui
