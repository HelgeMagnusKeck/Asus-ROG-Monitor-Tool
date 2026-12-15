#pragma once

#include <sstream>
#include <string>

// Diagnostics on stderr, one line per statement, the values separated by
// spaces:  logInfo("rog.tray") << "Tray icon at" << x << y;
// Warnings always show; info and debug lines only with ROG_DEBUG set.
namespace rog::ui {

class LogLine
{
public:
    LogLine(const char* level, const char* category, bool enabled);
    ~LogLine();
    LogLine(const LogLine&) = delete;
    LogLine& operator=(const LogLine&) = delete;

    template <typename T>
    LogLine& operator<<(const T& value)
    {
        if (m_enabled) {
            if (!m_first)
                m_text << ' ';
            m_text << value;
            m_first = false;
        }
        return *this;
    }

private:
    std::ostringstream m_text;
    bool m_enabled;
    bool m_first = true;
};

bool debugLogging();

inline LogLine logDebug(const char* category) { return LogLine("debug", category, debugLogging()); }
inline LogLine logInfo(const char* category) { return LogLine("info", category, debugLogging()); }
inline LogLine logWarning(const char* category) { return LogLine("warning", category, true); }

} // namespace rog::ui
