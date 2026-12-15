#include "app/MonitorController.h"

#include "app/Store.h"
#include "ui/MainThread.h"
#include "monitor/Capabilities.h"
#include "monitor/Edid.h"
#include "monitor/Inputs.h"
#include "monitor/Monitor.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <map>

namespace rog::ui {

namespace {

// ROG_MONITOR_DEMO: a monitor made up, for working on the popup where there
// is none to talk to -- "1" one that answers as the XG27AQDMGR does, "none",
// "noaccess" and "noreply" each of the ways it can go wrong.
std::string demoMode()
{
    const char* mode = std::getenv("ROG_MONITOR_DEMO");
    return mode ? mode : "";
}

class DemoMonitor : public Monitor
{
public:
    explicit DemoMonitor(const std::string& mode)
        : m_mode(mode)
    {
        m_info.name = "XG27AQDMGR";
        m_info.manufacturer = "AUS";
        m_info.product = 0xAA1D;
        m_info.connection = "DEMO";
    }

    std::optional<int> input() override
    {
        wait(80);
        if (broken())
            return std::nullopt;
        succeed();
        return s_input;
    }

    bool setInput(int code) override
    {
        wait(450);
        if (broken())
            return false;
        s_input = code;
        succeed();
        return true;
    }

    std::optional<ddc::VcpValue> brightness() override
    {
        wait(60);
        if (broken())
            return std::nullopt;
        succeed();
        return ddc::VcpValue { 100, static_cast<uint16_t>(s_brightness) };
    }

    bool setBrightness(int value) override
    {
        wait(60);
        if (broken())
            return false;
        s_brightness = value;
        succeed();
        return true;
    }

    bool setPowerMode(int mode) override
    {
        wait(60);
        if (broken())
            return false;
        s_power = mode;
        succeed();
        return true;
    }

    std::string capabilities() override
    {
        wait(1800);
        if (broken())
            return {};
        succeed();
        return "(prot(monitor)type(lcd)model(XG27AQDMGR)vcp(10 12 60(0F 11 12) 62)mccs_ver(2.0))";
    }

private:
    static void wait(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

    bool broken()
    {
        if (m_mode == "noaccess")
            fail(MonitorError::NoAccess, "/dev/i2c-13");
        else if (m_mode == "noreply")
            fail(MonitorError::NoReply);
        else
            return false;
        return true;
    }

    std::string m_mode;
    // The input it shows, kept from one look to the next.
    static inline int s_input = 0x0F;
    static inline int s_brightness = 60;
    // The power mode it was last sent.
    static inline int s_power = ddc::kPowerOn;
};

std::unique_ptr<Monitor> findMonitor()
{
    const std::string demo = demoMode();
    if (demo.empty())
        return chooseMonitor(enumerateMonitors());
    if (demo == "none")
        return nullptr;
    return std::make_unique<DemoMonitor>(demo);
}

MonitorState::Phase phaseFor(MonitorError error)
{
    switch (error) {
    case MonitorError::NoAccess: return MonitorState::Phase::NoAccess;
    case MonitorError::NoBus: return MonitorState::Phase::NoBus;
    default: return MonitorState::Phase::NoReply;
    }
}

// The inputs a monitor was found to have this run, by its key: one that
// would not say is not asked again every time the popup opens.
std::map<std::string, std::vector<int>>& asked()
{
    static std::map<std::string, std::vector<int>> all;
    return all;
}

} // namespace

MonitorController::MonitorController()
    : m_store(std::make_unique<Store>())
{
    m_worker = std::thread([this] { run(); });
}

MonitorController::~MonitorController()
{
    *m_alive = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
        m_jobs.clear();
    }
    m_wake.notify_all();
    if (m_worker.joinable())
        m_worker.join();
}

void MonitorController::run()
{
    for (;;) {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_wake.wait(lock, [this] { return m_stop || !m_jobs.empty(); });
            if (m_stop)
                return;
            job = std::move(m_jobs.front());
            m_jobs.pop_front();
        }
        job();
    }
}

void MonitorController::enqueue(std::function<void()> job)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_jobs.push_back(std::move(job));
    }
    m_wake.notify_one();
}

void MonitorController::refresh()
{
    // One look at a time: a second asked for while one is under way would
    // only find the same.
    if (m_lookQueued)
        return;
    m_lookQueued = true;
    // Asked for again where the last look found something wrong: shown as
    // looking, so that the same answer is seen to be a new one.
    if (m_state.phase != MonitorState::Phase::Ready && m_state.phase != MonitorState::Phase::Searching) {
        m_state.phase = MonitorState::Phase::Searching;
        changed.emit();
    }
    enqueue([this] {
        look();
        MainThread::post([this, alive = m_alive] {
            if (*alive)
                m_lookQueued = false;
        });
    });
}

void MonitorController::switchTo(int code)
{
    if (m_state.switching >= 0 || m_state.phase != MonitorState::Phase::Ready)
        return;
    m_state.switching = code;
    changed.emit();
    enqueue([this, code] { change(code); });
}

void MonitorController::setBrightness(int value)
{
    if (m_state.phase != MonitorState::Phase::Ready || m_state.brightness < 0)
        return;
    value = std::clamp(value, 0, m_state.brightnessMax);
    if (value == m_state.brightness)
        return;
    m_state.brightness = value;
    m_brightnessBusy = true;
    changed.emit();
    // One send queued at a time, which takes whatever is wanted when it
    // runs.
    bool queue = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        queue = m_brightnessWanted < 0;
        m_brightnessWanted = value;
    }
    if (queue)
        enqueue([this] { sendBrightness(); });
}

void MonitorController::powerOff()
{
    if (m_state.phase != MonitorState::Phase::Ready)
        return;
    enqueue([this] { sendPowerOff(); });
}

void MonitorController::publish(const MonitorState& state)
{
    m_published = state;
    MainThread::post([this, alive = m_alive, state] {
        if (!*alive)
            return;
        // A switch under way is the main thread's to end; and so is a
        // brightness being set, which the look may have read before it.
        const int switching = m_state.switching;
        const int brightness = m_state.brightness;
        m_state = state;
        m_state.switching = switching;
        if (m_brightnessBusy && state.brightness >= 0)
            m_state.brightness = brightness;
        changed.emit();
    });
}

void MonitorController::look()
{
    const bool demo = !demoMode().empty();
    std::unique_ptr<Monitor> monitor = findMonitor();
    MonitorState state;
    if (!monitor) {
        m_monitor.reset();
        state.phase = MonitorState::Phase::NoMonitor;
        publish(state);
        return;
    }

    const MonitorInfo info = monitor->info();
    const std::string key = info.key();
    const Store::Entry known = demo ? Store::Entry {} : m_store->monitor(key);
    state.name = info.name.empty() ? known.name : info.name;
    state.maker = manufacturerName(info.manufacturer);

    // What inputs it has, where that is known: as remembered, or as found
    // earlier this run.
    std::vector<int> codes = known.inputs;
    if (codes.empty())
        if (const auto found = asked().find(key); found != asked().end())
            codes = found->second;

    // Which input it shows -- which also says whether it can be reached at
    // all.
    const std::optional<int> current = monitor->input();
    if (!current) {
        // Silent, but its inputs known: offered all the same, none lit.
        // Anything else wrong, or nothing known of it: said.
        if (monitor->lastError() != MonitorError::NoReply || codes.empty()) {
            state.phase = phaseFor(monitor->lastError());
            state.detail = monitor->lastErrorDetail();
            m_monitor = std::move(monitor);
            publish(state);
            return;
        }
        state.answering = false;
    } else {
        state.current = *current;
        // Its brightness, where it says: none, and there is no slider.
        if (const std::optional<ddc::VcpValue> level = monitor->brightness(); level && level->maximum > 0) {
            state.brightnessMax = level->maximum;
            state.brightness = std::min<int>(level->current, level->maximum);
        }
    }

    // Not known: asked now -- with its name shown meanwhile, the asking
    // takes a second or two.
    if (codes.empty()) {
        state.phase = MonitorState::Phase::Searching;
        publish(state);
        const std::string text = monitor->capabilities();
        codes = capabilities::featureValues(text, ddc::kInputSource);
        if (state.name.empty())
            state.name = capabilities::model(text);
        if (!codes.empty() && !demo)
            m_store->setMonitor(key, { state.name, codes });
        // One that does not say is taken to have what the ROG monitors
        // have.
        if (codes.empty())
            codes = inputs::fallback();
        asked()[key] = codes;
    }
    // The one it shows is one of them, whatever its list says.
    if (current && std::find(codes.begin(), codes.end(), *current) == codes.end())
        codes.push_back(*current);
    for (const int code : codes)
        state.inputs.push_back({ code, inputs::label(code, codes), inputs::tag(code) });

    state.phase = MonitorState::Phase::Ready;
    m_monitor = std::move(monitor);
    publish(state);
}

void MonitorController::change(int code)
{
    if (!m_monitor)
        m_monitor = findMonitor();
    const bool taken = m_monitor && m_monitor->setInput(code);
    if (taken)
        m_published.current = code;
    MainThread::post([this, alive = m_alive, code, taken] {
        if (!*alive)
            return;
        m_state.switching = -1;
        if (taken)
            m_state.current = code;
        changed.emit();
        switched.emit(taken);
    });
    // Not taken: looked at again, for what is wrong with it.
    if (!taken)
        look();
}

void MonitorController::sendBrightness()
{
    int value = -1;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        value = m_brightnessWanted;
        m_brightnessWanted = -1;
    }
    if (value < 0)
        return;
    if (!m_monitor)
        m_monitor = findMonitor();
    // Not taken: left as shown; the next look reads what it is.
    if (m_monitor && m_monitor->setBrightness(value))
        m_published.brightness = value;
    MainThread::post([this, alive = m_alive] {
        if (!*alive)
            return;
        // Done, unless another was asked for meanwhile -- queued, and
        // that one's to end.
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_brightnessWanted < 0)
            m_brightnessBusy = false;
    });
}

void MonitorController::sendPowerOff()
{
    if (!m_monitor)
        m_monitor = findMonitor();
    const bool taken = m_monitor && m_monitor->setPowerMode(ddc::kPowerOff);
    MainThread::post([this, alive = m_alive, taken] {
        if (*alive)
            poweredOff.emit(taken);
    });
}

} // namespace rog::ui
