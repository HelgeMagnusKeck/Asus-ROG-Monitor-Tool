#include "app/Store.h"

#include "ui/Paths.h"

#include <nlohmann/json.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace rog::ui {

namespace {

namespace fs = std::filesystem;
using Json = nlohmann::json;

Json parsed(const std::string& text)
{
    Json doc = Json::parse(text, nullptr, false);
    return doc.is_object() ? doc : Json::object();
}

} // namespace

std::string Store::folder()
{
#if defined(__APPLE__)
    const std::string home = paths::home();
    return home.empty() ? std::string() : home + "/Library/Application Support/ROG Monitor Tool";
#elif defined(_WIN32)
    const char* appData = std::getenv("APPDATA");
    return appData && *appData ? std::string(appData) + "/ROG Monitor Tool" : std::string();
#else
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg == '/')
        return std::string(xdg) + "/rog-monitor-tool";
    const std::string home = paths::home();
    return home.empty() ? std::string() : home + "/.config/rog-monitor-tool";
#endif
}

Store::Store()
{
    const std::string dir = folder();
    if (dir.empty())
        return;
    m_path = dir + "/monitors.json";
    std::ifstream in(paths::toFsPath(m_path));
    std::ostringstream text;
    text << in.rdbuf();
    m_text = text.str();
}

Store::Entry Store::monitor(const std::string& key) const
{
    Entry entry;
    const Json doc = parsed(m_text);
    const auto monitors = doc.find("monitors");
    if (monitors == doc.end() || !monitors->is_object())
        return entry;
    const auto found = monitors->find(key);
    if (found == monitors->end() || !found->is_object())
        return entry;
    entry.name = found->value("name", std::string());
    if (const auto inputs = found->find("inputs"); inputs != found->end() && inputs->is_array()) {
        for (const Json& value : *inputs)
            if (value.is_number_integer())
                entry.inputs.push_back(value.get<int>());
    }
    return entry;
}

void Store::setMonitor(const std::string& key, const Entry& entry)
{
    Json doc = parsed(m_text);
    doc["monitors"][key] = { { "name", entry.name }, { "inputs", entry.inputs } };
    m_text = doc.dump(2);
    if (m_path.empty())
        return;
    std::error_code ec;
    const fs::path path = paths::toFsPath(m_path);
    fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::trunc);
    out << m_text << '\n';
}

} // namespace rog::ui
