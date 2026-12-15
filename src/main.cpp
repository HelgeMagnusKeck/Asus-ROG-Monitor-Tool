// ROG Monitor Tool: an icon in the system's tray, and the popup it opens --
// the monitor's inputs, each a button that sends the monitor to it.
//
// The application has no main window: a tray icon, and the popup standing
// by it. The main thread is adopted first; the Application (GLFW and the
// event loop) exists before any window.
//
//   rog-monitor-tool               the icon, and the popup once, to be seen
//   rog-monitor-tool --background  the icon alone, as when started with the
//                                  session
//
// Started again while it runs, it has the running one show its popup, and
// ends.

#include "app/Autostart.h"
#include "app/Desktop.h"
#include "app/InputPopup.h"
#include "app/MonitorController.h"
#include "app/PopupStyle.h"
#include "app/TrayIcon.h"
#include "ui/Application.h"
#include "ui/MainThread.h"
#include "ui/SingleInstance.h"
#include "ui/Timer.h"

#include <cstdlib>
#include <cstring>
#include <memory>

namespace {

// While there is no tray: looked for again this often, this many times. A
// session that is starting brings its tray up after the applications it
// starts; one that has none is given up on.
constexpr int kTrayRetryMs = 2000;
constexpr int kTrayTries = 30;
// Before the popup first opens: the icon placed by then.
constexpr int kFirstShowMs = 400;

} // namespace

int main(int argc, char* argv[])
{
    rog::ui::MainThread::adopt();

    bool background = false;
    for (int i = 1; i < argc; ++i)
        background = background || std::strcmp(argv[i], rog::autostart::kBackgroundArgument) == 0;

    // One of it: there is one icon to stand for it.
    rog::ui::SingleInstanceGuard singleInstance("rog-monitor-tool");
    if (!singleInstance.tryAcquire())
        return 0;

    int code = 0;
    {
        rog::ui::Application app;

        rog::ui::MonitorController controller;
        rog::ui::InputPopup popup(&controller);
        controller.refresh();

        std::unique_ptr<rog::ui::TrayIcon> tray;
        // No tray at the start, and not started in the background: the popup
        // is all there is of the application, which ends as it goes.
        bool standalone = false;
        int triesLeft = kTrayTries;
        rog::ui::Timer retry;
        retry.setInterval(kTrayRetryMs);

        const auto quit = [&app, &popup] {
            if (popup.isWindowVisible())
                popup.hideWindow();
            app.quit();
        };
        const auto showPopup = [&tray, &popup] {
            if (tray && tray->available())
                popup.showAt(tray->geometry());
            else
                popup.showCentred();
        };

        // The icon, where the desktop has a tray now.
        const auto takeTray = [&]() -> bool {
            auto icon = std::make_unique<rog::ui::TrayIcon>();
            if (!icon->available())
                return false;
            icon->setToolTip("ROG Monitor Tool");
            icon->activated = [&popup](const rog::ui::Rect& at) { popup.toggleAt(at); };
            icon->doubleClicked = [&popup](const rog::ui::Rect& at) { popup.showAt(at); };
            icon->quitRequested = quit;
            // The tray gone (Linux): looked for again, from outside the
            // icon's own call.
            icon->lost = [&] {
                rog::ui::Timer::singleShot(0, &popup, [&] {
                    tray.reset();
                    triesLeft = kTrayTries;
                    retry.start();
                });
            };
            tray = std::move(icon);
            rog::ui::TrayIcon::showInDock(false);
            rog::ui::TrayIcon::onQuit(quit);
            return true;
        };

        retry.timeout.connect(&popup, [&] {
            if (takeTray()) {
                retry.stop();
                return;
            }
            if (--triesLeft <= 0) {
                // No tray came: nothing of the application could be reached.
                retry.stop();
                if (!popup.isWindowVisible())
                    quit();
                else
                    standalone = true;
            }
        });

        if (!std::getenv("ROG_NO_TRAY") && takeTray()) {
            // Once, as it starts: the popup under its icon, so it is seen
            // where it lives -- unless started with the session.
            if (!background)
                rog::ui::Timer::singleShot(kFirstShowMs, &popup, showPopup);
        } else if (background && !std::getenv("ROG_NO_TRAY")) {
            retry.start();
        } else {
            standalone = true;
            popup.showCentred();
        }

        popup.quitRequested.connect(&popup, quit);
        popup.dismissed.connect(&popup, [&] {
            if (standalone)
                quit();
        });
        // Started again: shown, as at its own start.
        singleInstance.activationRequested.connect(&popup, showPopup);

        code = app.exec();
    }
    return code;
}
