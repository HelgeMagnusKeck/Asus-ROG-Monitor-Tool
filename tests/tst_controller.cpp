// The popup's side of the monitor: the controller's worker thread and what
// it hands the main thread, against the made-up monitor (ROG_MONITOR_DEMO) --
// no display, no window; and the popup's own parts taking a click.

#include "Check.h"
#include "app/MonitorController.h"
#include "app/PopupParts.h"
#include "ui/MainThread.h"
#include "ui/Event.h"

#include <chrono>
#include <cstdlib>
#include <functional>
#include <thread>

using namespace rog::ui;

namespace {

void setDemo(const char* mode)
{
#if defined(_WIN32)
    _putenv_s("ROG_MONITOR_DEMO", mode);
#else
    setenv("ROG_MONITOR_DEMO", mode, 1);
#endif
}

// Runs what the worker posts until `done` says so, or five seconds are up.
bool waitFor(const std::function<bool()>& done)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < deadline) {
        MainThread::drain();
        if (done())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

void click(Widget& widget)
{
    MouseEvent press;
    press.pos = Point(widget.width() / 2, widget.height() / 2);
    press.button = MouseButton::Left;
    widget.dispatchMousePress(press);
    MouseEvent release = press;
    widget.dispatchMouseRelease(release);
}

} // namespace

int main()
{
    MainThread::adopt();

    // A monitor that answers: found, asked what it has, and switched.
    {
        setDemo("1");
        MonitorController controller;
        int changes = 0;
        controller.changed.connect([&changes] { ++changes; });
        CHECK(controller.state().phase == MonitorState::Phase::Searching);
        controller.refresh();
        // Its name first, while it is asked for its inputs.
        CHECK(waitFor([&] { return !controller.state().name.empty(); }));
        CHECK(controller.state().name == "XG27AQDMGR");
        CHECK(controller.state().maker == "ASUS");
        CHECK(waitFor([&] { return controller.state().phase == MonitorState::Phase::Ready; }));
        const MonitorState& state = controller.state();
        CHECK_EQ(state.inputs.size(), 3u);
        if (state.inputs.size() == 3) {
            CHECK(state.inputs[0].label == "DisplayPort");
            CHECK(state.inputs[1].label == "HDMI 1");
            CHECK(state.inputs[2].label == "HDMI 2");
            CHECK(state.inputs[2].tag == "HDMI");
        }
        CHECK_EQ(state.current, 0x0F);
        CHECK_EQ(state.switching, -1);
        CHECK(changes >= 2);
        CHECK_EQ(state.brightness, 60);
        CHECK_EQ(state.brightnessMax, 100);

        // Brightness, dragged: shown at once, held to its range, and what
        // the monitor is left at is the last asked for.
        for (int level = 61; level < 80; ++level)
            controller.setBrightness(level);
        CHECK_EQ(controller.state().brightness, 79);
        controller.setBrightness(500);
        CHECK_EQ(controller.state().brightness, 100);
        controller.setBrightness(80);
        CHECK_EQ(controller.state().brightness, 80);

        // Sent to HDMI 1: on its way at once, there once the monitor took it.
        int taken = -1;
        controller.switched.connect([&taken](bool ok) { taken = ok ? 1 : 0; });
        controller.switchTo(0x11);
        CHECK_EQ(controller.state().switching, 0x11);
        CHECK_EQ(controller.state().current, 0x0F);
        // A second asked for meanwhile is not sent.
        controller.switchTo(0x12);
        CHECK_EQ(controller.state().switching, 0x11);
        CHECK(waitFor([&] { return taken >= 0; }));
        CHECK_EQ(taken, 1);
        CHECK_EQ(controller.state().current, 0x11);
        CHECK_EQ(controller.state().switching, -1);

        // Looked at again: quick now, and it shows what it was sent to.
        controller.refresh();
        controller.refresh();   // one look at a time
        const auto before = std::chrono::steady_clock::now();
        const int seen = changes;
        CHECK(waitFor([&] { return changes > seen; }));
        CHECK(std::chrono::steady_clock::now() - before < std::chrono::milliseconds(1000));
        CHECK(controller.state().phase == MonitorState::Phase::Ready);
        CHECK_EQ(controller.state().current, 0x11);
        CHECK_EQ(controller.state().brightness, 80);

        // Turned off: sent, and said to be taken.
        int off = -1;
        controller.poweredOff.connect([&off](bool ok) { off = ok ? 1 : 0; });
        controller.powerOff();
        CHECK(waitFor([&] { return off >= 0; }));
        CHECK_EQ(off, 1);
    }

    // Each way it can go wrong.
    {
        setDemo("none");
        MonitorController controller;
        controller.refresh();
        CHECK(waitFor([&] { return controller.state().phase == MonitorState::Phase::NoMonitor; }));
        // Nothing to send while there is no monitor.
        controller.switchTo(0x11);
        CHECK_EQ(controller.state().switching, -1);
        // Nor turned off.
        bool off = false;
        controller.poweredOff.connect([&off](bool) { off = true; });
        controller.powerOff();
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        MainThread::drain();
        CHECK(!off);
    }
    {
        setDemo("noaccess");
        MonitorController controller;
        controller.refresh();
        CHECK(waitFor([&] { return controller.state().phase == MonitorState::Phase::NoAccess; }));
        CHECK(controller.state().detail == "/dev/i2c-13");
        CHECK(controller.state().name == "XG27AQDMGR");
        CHECK(controller.state().inputs.empty());
        // Looked at again: seen to look, and the same found.
        controller.refresh();
        CHECK(controller.state().phase == MonitorState::Phase::Searching);
        CHECK(waitFor([&] { return controller.state().phase == MonitorState::Phase::NoAccess; }));
    }
    {
        // The made-up monitor's inputs are known by now (the first block
        // asked): silent, it is offered with them all the same, none lit --
        // and a switch it does not take leaves it so.
        setDemo("noreply");
        MonitorController controller;
        controller.refresh();
        CHECK(waitFor([&] { return controller.state().phase == MonitorState::Phase::Ready; }));
        CHECK(!controller.state().answering);
        CHECK_EQ(controller.state().current, -1);
        CHECK_EQ(controller.state().inputs.size(), 3u);
        // Silent: no brightness, and none sent.
        CHECK_EQ(controller.state().brightness, -1);
        controller.setBrightness(20);
        CHECK_EQ(controller.state().brightness, -1);
        int taken = -1;
        controller.switched.connect([&taken](bool ok) { taken = ok ? 1 : 0; });
        controller.switchTo(0x12);
        CHECK(waitFor([&] { return taken >= 0; }));
        CHECK_EQ(taken, 0);
        CHECK_EQ(controller.state().switching, -1);
        CHECK_EQ(controller.state().current, -1);
        // Answering again: lit again.
        setDemo("1");
        controller.refresh();
        CHECK(waitFor([&] { return controller.state().answering && controller.state().current > 0; }));
        // Read afresh by a controller of its own: the drag's last level is
        // the one the monitor kept.
        CHECK_EQ(controller.state().brightness, 80);
    }
    {
        // Gone while a look is under way: the worker is waited for, and
        // what it posts afterwards finds nobody.
        setDemo("1");
        {
            MonitorController controller;
            controller.refresh();
        }
        MainThread::drain();
    }

    // The popup's parts: a click on an input asks for it, one on the switch
    // turns it; neither while it is out of reach.
    {
        InputButton button(nullptr);
        button.setInput(2, "HDMI 1", "HDMI");
        button.resize(300, InputButton::kHeight);
        int clicks = 0;
        button.clicked.connect([&clicks] { ++clicks; });
        click(button);
        CHECK_EQ(clicks, 1);
        button.setState(InputButton::State::Active);
        CHECK(button.state() == InputButton::State::Active);
        // Pressed on it, let go elsewhere: no click.
        MouseEvent press;
        press.pos = Point(20, 20);
        press.button = MouseButton::Left;
        button.dispatchMousePress(press);
        MouseEvent release = press;
        release.pos = Point(20, 400);
        button.dispatchMouseRelease(release);
        CHECK_EQ(clicks, 1);

        SlantSwitch toggle(nullptr);
        int toggles = 0;
        bool last = false;
        toggle.toggled.connect([&](bool on) {
            ++toggles;
            last = on;
        });
        CHECK(!toggle.isChecked());
        click(toggle);
        CHECK(toggle.isChecked());
        CHECK_EQ(toggles, 1);
        CHECK(last);
        // Put back as it is found, without a word.
        toggle.setCheckedSilently(false);
        CHECK(!toggle.isChecked());
        CHECK_EQ(toggles, 1);

        // The slider: set without a word, moved by a press, a drag, a step
        // and the wheel -- each change said once.
        SlantSlider slider(nullptr);
        slider.resize(300, SlantSlider::kHeight);
        slider.setMaximum(100);
        int moves = 0;
        int moved = -1;
        slider.moved.connect([&](int value) {
            ++moves;
            moved = value;
        });
        slider.setValueSilently(50);
        CHECK_EQ(slider.value(), 50);
        CHECK_EQ(moves, 0);
        MouseEvent grab;
        grab.pos = Point(0, SlantSlider::kHeight / 2);
        grab.button = MouseButton::Left;
        slider.dispatchMousePress(grab);
        CHECK(slider.isDragging());
        CHECK_EQ(slider.value(), 0);
        CHECK_EQ(moved, 0);
        MouseEvent drag = grab;
        drag.button = MouseButton::None;
        drag.pos = Point(400, SlantSlider::kHeight / 2);
        slider.dispatchMouseMove(drag);
        CHECK_EQ(slider.value(), 100);
        MouseEvent letGo = grab;
        letGo.pos = drag.pos;
        slider.dispatchMouseRelease(letGo);
        CHECK(!slider.isDragging());
        CHECK_EQ(moves, 2);
        slider.step(-1);
        CHECK_EQ(slider.value(), 95);
        WheelEvent wheel;
        wheel.angleDelta = Point(0, -240);
        slider.dispatchWheel(wheel);
        CHECK_EQ(slider.value(), 85);
        CHECK_EQ(moved, 85);
        CHECK_EQ(moves, 4);

        GlyphButton quit(GlyphButton::Glyph::Exit, nullptr);
        int quits = 0;
        quit.clicked.connect([&quits] { ++quits; });
        click(quit);
        CHECK_EQ(quits, 1);
    }

    return checkResult("tst_controller");
}
