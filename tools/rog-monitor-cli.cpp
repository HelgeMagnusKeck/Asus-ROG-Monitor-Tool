// The monitor from the command line: what the tray application does, with no
// window -- for scripts, and for trying the DDC/CI link on its own.
//
//   rog-monitor-cli                   the monitor, its inputs, the one it shows
//   rog-monitor-cli list              every external monitor found
//   rog-monitor-cli input             the input it shows
//   rog-monitor-cli input hdmi1       switch: dp, hdmi1, hdmi2 ..., or a code (0x11)
//   rog-monitor-cli brightness        its brightness, and how far it goes
//   rog-monitor-cli brightness 40     set: 0 up to that maximum
//   rog-monitor-cli off               power off, as its button (VCP 0xD6)
//   rog-monitor-cli on                power on, where DDC/CI still reaches it
//   rog-monitor-cli capabilities      its capabilities string
//
// ROG_MONITOR_MODEL names the monitor as its EDID does, in whole or in part,
// where several are connected; ASUS's is taken otherwise.

#include "monitor/Capabilities.h"
#include "monitor/Edid.h"
#include "monitor/Inputs.h"
#include "monitor/Monitor.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

int usage()
{
    std::fprintf(stderr, "usage: rog-monitor-cli [list | input [dp|hdmi1|hdmi2|<code>] | brightness [<level>] | off | on | capabilities]\n");
    return 2;
}

std::string displayName(const rog::MonitorInfo& info)
{
    const std::string maker = rog::manufacturerName(info.manufacturer);
    std::string name = info.name.empty() ? "monitor" : info.name;
    if (!maker.empty())
        name = maker + " " + name;
    return name + " (" + info.connection + ")";
}

int failed(const rog::Monitor& monitor)
{
    switch (monitor.lastError()) {
    case rog::MonitorError::NoAccess:
        std::fprintf(stderr, "no access to %s -- on Linux, publish/Linux/install.sh installs the udev rule that gives it\n",
                     monitor.lastErrorDetail().c_str());
        break;
    case rog::MonitorError::NoBus:
        std::fprintf(stderr, "no I2C bus to the monitor (%s)\n", monitor.lastErrorDetail().c_str());
        break;
    default:
        std::fprintf(stderr, "the monitor does not answer -- is DDC/CI switched on in its menu?\n");
        break;
    }
    return 1;
}

} // namespace

int main(int argc, char* argv[])
{
    const std::string command = argc > 1 ? argv[1] : "";
    if (command == "-h" || command == "--help")
        return usage(), 0;

    std::vector<std::unique_ptr<rog::Monitor>> monitors = rog::enumerateMonitors();
    if (command == "list") {
        for (const auto& monitor : monitors)
            std::printf("%s\n", displayName(monitor->info()).c_str());
        return monitors.empty() ? 1 : 0;
    }

    const std::unique_ptr<rog::Monitor> monitor = rog::chooseMonitor(std::move(monitors));
    if (!monitor) {
        std::fprintf(stderr, "no external monitor found\n");
        return 1;
    }

    if (command == "capabilities") {
        const std::string text = monitor->capabilities();
        if (text.empty())
            return failed(*monitor);
        std::printf("%s\n", text.c_str());
        return 0;
    }

    if (command == "brightness" && argc > 2) {
        char* end = nullptr;
        const long level = std::strtol(argv[2], &end, 10);
        if (end == argv[2] || *end != '\0' || level < 0 || level > 0xFFFF)
            return usage();
        if (!monitor->setBrightness(static_cast<int>(level)))
            return failed(*monitor);
        std::printf("%s -> brightness %ld\n", displayName(monitor->info()).c_str(), level);
        return 0;
    }

    if (command == "brightness") {
        const std::optional<rog::ddc::VcpValue> level = monitor->brightness();
        if (!level)
            return failed(*monitor);
        std::printf("%d of %d\n", level->current, level->maximum);
        return 0;
    }

    if (command == "off" || command == "on") {
        const bool on = command == "on";
        if (!monitor->setPowerMode(on ? rog::ddc::kPowerOn : rog::ddc::kPowerOff))
            return failed(*monitor);
        std::printf("%s -> %s\n", displayName(monitor->info()).c_str(), on ? "on" : "off");
        return 0;
    }

    if (command == "input" && argc > 2) {
        const int code = rog::inputs::parse(argv[2]);
        if (code < 0)
            return usage();
        if (!monitor->setInput(code))
            return failed(*monitor);
        std::printf("%s -> %s (0x%02x)\n", displayName(monitor->info()).c_str(),
                    rog::inputs::label(code, rog::inputs::fallback()).c_str(), code);
        return 0;
    }

    if (command == "input") {
        const std::optional<int> current = monitor->input();
        if (!current)
            return failed(*monitor);
        std::printf("%s (0x%02x)\n", rog::inputs::label(*current, rog::inputs::fallback()).c_str(), *current);
        return 0;
    }

    if (!command.empty())
        return usage();

    // Everything: the monitor, and its inputs with the one showing marked.
    std::printf("%s\n", displayName(monitor->info()).c_str());
    const std::optional<int> current = monitor->input();
    if (!current)
        return failed(*monitor);
    std::vector<int> all = rog::capabilities::featureValues(monitor->capabilities(), rog::ddc::kInputSource);
    if (all.empty())
        all = rog::inputs::fallback();
    for (const int code : all)
        std::printf("  %c %-14s 0x%02x\n", code == *current ? '*' : ' ', rog::inputs::label(code, all).c_str(), code);
    return 0;
}
