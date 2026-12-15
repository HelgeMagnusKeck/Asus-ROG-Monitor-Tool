#include "ui/Log.h"

#include <cstdio>
#include <cstdlib>

namespace rog::ui {

bool debugLogging()
{
    static const bool enabled = [] {
        const char* value = std::getenv("ROG_DEBUG");
        return value && *value && std::string(value) != "0";
    }();
    return enabled;
}

LogLine::LogLine(const char* level, const char* category, bool enabled)
    : m_enabled(enabled)
{
    if (m_enabled)
        m_text << category << ' ' << level << ": ";
}

LogLine::~LogLine()
{
    if (m_enabled)
        std::fprintf(stderr, "%s\n", m_text.str().c_str());
}

} // namespace rog::ui
