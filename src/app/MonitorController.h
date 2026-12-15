#pragma once

#include "ui/Signal.h"

#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace rog {
class Monitor;
}

namespace rog::ui {

class Store;

struct InputItem {
    int code = 0;          // VCP 0x60's value
    std::string label;     // "HDMI 1"
    std::string tag;       // "HDMI"
};

// What the popup shows of the monitor.
struct MonitorState {
    enum class Phase {
        Searching,   // being looked for, or asked what it has
        Ready,
        NoMonitor,   // none connected
        NoAccess,    // its I2C is not this account's to open
        NoBus,       // no I2C to it found
        NoReply,     // it does not answer DDC/CI
    };
    Phase phase = Phase::Searching;
    // The monitor's name ("XG27AQDMGR") and its maker ("ASUS"); empty while
    // none is known.
    std::string name;
    std::string maker;
    // What access is wanting to, for NoAccess: "/dev/i2c-13".
    std::string detail;
    std::vector<InputItem> inputs;
    // The input showing, and the one asked for and not yet there; -1 for
    // none.
    int current = -1;
    int switching = -1;
    // Ready, though the monitor answered nothing: what it has is known from
    // before, and is offered all the same -- some monitors take a command on
    // an input they are not showing and answer none. No input is lit then.
    bool answering = true;
    // Its brightness (VCP 0x10) and how far that goes; -1 while it is not
    // known -- not asked yet, or the monitor would not say.
    int brightness = -1;
    int brightnessMax = 100;
};

// The monitor, for the popup: found, asked and switched on a thread of its
// own -- DDC/CI waits tens of milliseconds between a question and its
// answer, and reading what inputs a monitor has takes seconds -- with what
// came of it handed to the main thread.
class MonitorController : public Object
{
public:
    MonitorController();
    ~MonitorController() override;

    const MonitorState& state() const { return m_state; }

    // Looks again: which monitor, what it has, which input it shows. Cheap
    // once a monitor's inputs are known (Store).
    void refresh();
    // Sends the monitor to the input `code`.
    void switchTo(int code);
    // Sets the monitor's brightness, 0..brightnessMax. Shown at once; sent
    // as the worker gets to it, and only the latest of a run of them -- a
    // slider dragged asks for many more than DDC/CI can carry.
    void setBrightness(int value);
    // Turns the monitor off (VCP 0xD6), as its power button does -- which
    // alone turns it on again. poweredOff() says how it went.
    void powerOff();

    // The state changed.
    Signal<> changed;
    // A switch is through: whether the monitor took it.
    Signal<bool> switched;
    // Power off was sent: whether the monitor took it.
    Signal<bool> poweredOff;

private:
    void run();
    void enqueue(std::function<void()> job);
    // On the worker: the look, and the switch.
    void look();
    void change(int code);
    void sendBrightness();
    void sendPowerOff();
    // Hands `state` to the main thread.
    void publish(const MonitorState& state);

    MonitorState m_state;
    bool m_lookQueued = false;
    // A brightness asked for and not yet sent: a look's answer does not
    // take the slider back meanwhile.
    bool m_brightnessBusy = false;

    // Whether the controller is still there for what the worker posts; the
    // main thread alone reads and clears it.
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);

    std::thread m_worker;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    std::deque<std::function<void()>> m_jobs;
    bool m_stop = false;
    // The brightness to send next, under m_mutex; -1 for none.
    int m_brightnessWanted = -1;

    // The worker's own.
    std::unique_ptr<Monitor> m_monitor;
    std::unique_ptr<Store> m_store;
    // What it last published, to build the next on.
    MonitorState m_published;
};

} // namespace rog::ui
