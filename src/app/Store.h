#pragma once

#include <string>
#include <vector>

namespace rog::ui {

// What the tool keeps from one run to the next: the inputs each monitor
// said it has, and its name. Asking a monitor takes a second or two, so it
// is asked once -- monitors.json in the tool's own folder (~/.config/
// rog-monitor-tool, ~/Library/Application Support/ROG Monitor Tool,
// %APPDATA%\ROG Monitor Tool).
class Store
{
public:
    struct Entry {
        std::string name;
        std::vector<int> inputs;
    };

    Store();

    // What is known of the monitor with this key (MonitorInfo::key()); no
    // inputs for one never asked.
    Entry monitor(const std::string& key) const;
    void setMonitor(const std::string& key, const Entry& entry);

    // The tool's folder; empty where the system names none.
    static std::string folder();

private:
    std::string m_path;
    // The file as JSON text: read on every look, the file being small and
    // looks rare.
    std::string m_text;
};

} // namespace rog::ui
