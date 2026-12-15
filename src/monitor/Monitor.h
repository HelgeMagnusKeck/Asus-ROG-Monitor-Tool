#pragma once

#include "monitor/Ddc.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// A monitor the machine can talk to over DDC/CI, and the ones there are.
//
// Each platform has its own way to the display's I2C: /dev/i2c-N on Linux
// (MonitorLinux.cpp), the DCP's AV service on a Mac with Apple silicon
// (MonitorMac.cpp), the monitor configuration API on Windows
// (MonitorWin.cpp), which speaks DDC/CI itself. None of it knows the
// toolkit, so the command-line tool and the tests link it alone.
namespace rog {

struct MonitorInfo {
    // The display's name as its EDID gives it ("XG27AQDMGR"); empty where
    // the platform does not show the EDID -- its capabilities name it then.
    std::string name;
    // The maker's PNP ID ("AUS"), where known.
    std::string manufacturer;
    uint16_t product = 0;
    std::string serial;
    // Where it is plugged in, in the platform's words: "DP-1", "\\.\DISPLAY1".
    std::string connection;
    // One monitor among others, the same from start to start: what its
    // inputs are remembered under.
    std::string key() const;
};

enum class MonitorError {
    None,
    // The system keeps the display's I2C to itself: on Linux /dev/i2c-N is
    // root's until a udev rule opens it (packaging/linux).
    NoAccess,
    // There is no I2C to the display: none found for its connector, the
    // device gone.
    NoBus,
    // The display does not answer: DDC/CI switched off in its menu, or a
    // dock or adapter in between that does not pass it on.
    NoReply,
};

class Monitor
{
public:
    virtual ~Monitor() = default;

    const MonitorInfo& info() const { return m_info; }

    // Which input it shows: VCP feature 0x60's value.
    virtual std::optional<int> input() = 0;
    virtual bool setInput(int code) = 0;
    // Its brightness: VCP feature 0x10's value and its maximum.
    virtual std::optional<ddc::VcpValue> brightness() = 0;
    virtual bool setBrightness(int value) = 0;
    // Off (VCP feature 0xD6: kPowerOff), as by its button, or on (kPowerOn).
    // Not read back: the ROG monitors, off, still say they are on.
    virtual bool setPowerMode(int mode) = 0;
    // Its capabilities string; empty where it gives none. Slow: a second or
    // two.
    virtual std::string capabilities() = 0;

    // Why the last of the ones above failed, and what with -- the device
    // that would not open, say.
    MonitorError lastError() const { return m_error; }
    const std::string& lastErrorDetail() const { return m_errorDetail; }

protected:
    void fail(MonitorError error, std::string detail = {})
    {
        m_error = error;
        m_errorDetail = std::move(detail);
    }
    void succeed() { fail(MonitorError::None); }

    MonitorInfo m_info;

private:
    MonitorError m_error = MonitorError::None;
    std::string m_errorDetail;
};

// A monitor reached through raw I2C, which speaks DDC/CI itself: Linux's and
// macOS's.
class DdcMonitor : public Monitor
{
public:
    std::optional<int> input() override;
    bool setInput(int code) override;
    std::optional<ddc::VcpValue> brightness() override;
    bool setBrightness(int value) override;
    bool setPowerMode(int mode) override;
    std::string capabilities() override;

protected:
    // The way to the display, opened on first use; null, with the error
    // set (fail()), where there is none.
    virtual ddc::Bus* bus() = 0;
};

// Every external monitor connected, in the platform's order.
std::vector<std::unique_ptr<Monitor>> enumerateMonitors();

// The one the tool is for: the first whose name holds `preferred` (the
// ROG_MONITOR_MODEL environment variable where that is empty), else the
// first of ASUS's, else the first there is. Null for none.
std::unique_ptr<Monitor> chooseMonitor(std::vector<std::unique_ptr<Monitor>> monitors, const std::string& preferred = {});

} // namespace rog
