#include "monitor/Monitor.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace rog {

namespace {

std::string lower(const std::string& text)
{
    std::string out = text;
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

} // namespace

std::string MonitorInfo::key() const
{
    char productText[8];
    std::snprintf(productText, sizeof productText, "%04X", product);
    return manufacturer + "-" + productText + "-" + (name.empty() ? connection : name);
}

std::optional<int> DdcMonitor::input()
{
    ddc::Bus* i2c = bus();
    if (!i2c)
        return std::nullopt;
    const std::optional<ddc::VcpValue> value = ddc::getVcp(*i2c, ddc::kInputSource);
    if (!value) {
        fail(MonitorError::NoReply);
        return std::nullopt;
    }
    succeed();
    // The low byte is the input; some displays put something of their own
    // in the high one.
    return value->current & 0xFF;
}

bool DdcMonitor::setInput(int code)
{
    ddc::Bus* i2c = bus();
    if (!i2c)
        return false;
    // Not read back: a display changing over does not answer for a while.
    if (!ddc::setVcp(*i2c, ddc::kInputSource, static_cast<uint16_t>(code))) {
        fail(MonitorError::NoReply);
        return false;
    }
    succeed();
    return true;
}

std::optional<ddc::VcpValue> DdcMonitor::brightness()
{
    ddc::Bus* i2c = bus();
    if (!i2c)
        return std::nullopt;
    const std::optional<ddc::VcpValue> value = ddc::getVcp(*i2c, ddc::kBrightness);
    if (!value) {
        fail(MonitorError::NoReply);
        return std::nullopt;
    }
    succeed();
    return value;
}

bool DdcMonitor::setBrightness(int value)
{
    ddc::Bus* i2c = bus();
    if (!i2c)
        return false;
    if (!ddc::setVcp(*i2c, ddc::kBrightness, static_cast<uint16_t>(value))) {
        fail(MonitorError::NoReply);
        return false;
    }
    succeed();
    return true;
}

bool DdcMonitor::setPowerMode(int mode)
{
    ddc::Bus* i2c = bus();
    if (!i2c)
        return false;
    if (!ddc::setVcp(*i2c, ddc::kPowerMode, static_cast<uint16_t>(mode))) {
        fail(MonitorError::NoReply);
        return false;
    }
    succeed();
    return true;
}

std::string DdcMonitor::capabilities()
{
    ddc::Bus* i2c = bus();
    if (!i2c)
        return {};
    std::string text = ddc::readCapabilities(*i2c);
    if (text.empty())
        fail(MonitorError::NoReply);
    else
        succeed();
    return text;
}

std::unique_ptr<Monitor> chooseMonitor(std::vector<std::unique_ptr<Monitor>> monitors, const std::string& preferred)
{
    if (monitors.empty())
        return nullptr;
    std::string wanted = preferred;
    if (wanted.empty())
        if (const char* model = std::getenv("ROG_MONITOR_MODEL"))
            wanted = model;
    wanted = lower(wanted);

    size_t chosen = 0;
    bool found = false;
    if (!wanted.empty()) {
        for (size_t i = 0; i < monitors.size() && !found; ++i) {
            if (lower(monitors[i]->info().name).find(wanted) != std::string::npos) {
                chosen = i;
                found = true;
            }
        }
    }
    for (size_t i = 0; i < monitors.size() && !found; ++i) {
        const std::string& maker = monitors[i]->info().manufacturer;
        if (maker == "AUS" || maker == "ACI") {
            chosen = i;
            found = true;
        }
    }
    return std::move(monitors[chosen]);
}

} // namespace rog
