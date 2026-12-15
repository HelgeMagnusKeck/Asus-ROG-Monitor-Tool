#include "app/Autostart.h"

#include "ui/Paths.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace rog::autostart {

namespace {

namespace fs = std::filesystem;

#if defined(__APPLE__)

// As the bundle is named (CMakeLists.txt).
constexpr const char* kLabel = "org.rogmonitortool.app";

fs::path entryPath()
{
    return fs::path(rog::ui::paths::home()) / "Library" / "LaunchAgents" / (std::string(kLabel) + ".plist");
}

std::string xmlEscaped(const std::string& text)
{
    std::string out;
    for (const char c : text) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        default: out.push_back(c);
        }
    }
    return out;
}

// A launch agent that runs the executable as the session comes up, in the
// window server's session alone.
std::string entryText(const std::string& executable)
{
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
           "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
           "<plist version=\"1.0\">\n"
           "<dict>\n"
           "\t<key>Label</key>\n"
           "\t<string>" + std::string(kLabel) + "</string>\n"
           "\t<key>ProgramArguments</key>\n"
           "\t<array>\n"
           "\t\t<string>" + xmlEscaped(executable) + "</string>\n"
           "\t\t<string>" + kBackgroundArgument + "</string>\n"
           "\t</array>\n"
           "\t<key>RunAtLoad</key>\n"
           "\t<true/>\n"
           "\t<key>ProcessType</key>\n"
           "\t<string>Interactive</string>\n"
           "\t<key>LimitLoadToSessionType</key>\n"
           "\t<string>Aqua</string>\n"
           "</dict>\n"
           "</plist>\n";
}

#else

fs::path entryPath()
{
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    const fs::path config = xdg && *xdg == '/' ? fs::path(xdg) : fs::path(rog::ui::paths::home()) / ".config";
    return config / "autostart" / "rog-monitor-tool.desktop";
}

// A path as a desktop entry's Exec takes it: in double quotes, with what
// the quotes leave special escaped.
std::string execQuoted(const std::string& path)
{
    std::string out = "\"";
    for (const char c : path) {
        if (c == '"' || c == '`' || c == '$' || c == '\\')
            out.push_back('\\');
        out.push_back(c);
    }
    return out + "\"";
}

std::string entryText(const std::string& executable)
{
    std::string text = "[Desktop Entry]\n"
                       "Type=Application\n"
                       "Name=ROG Monitor Tool\n"
                       "Comment=Switch the monitor's input from the tray\n"
                       "Exec=" + execQuoted(executable) + " " + kBackgroundArgument + "\n";
    // The icon the install puts beside the executable.
    const std::string icon = rog::ui::paths::parentDir(executable) + "/rog-monitor-tool.png";
    if (rog::ui::paths::isFile(icon))
        text += "Icon=" + icon + "\n";
    text += "Terminal=false\n"
            "X-GNOME-Autostart-enabled=true\n";
    return text;
}

#endif

} // namespace

bool enabled()
{
    std::error_code ec;
    return fs::is_regular_file(entryPath(), ec);
}

bool setEnabled(bool on)
{
    const fs::path path = entryPath();
    std::error_code ec;
    if (!on) {
        fs::remove(path, ec);
        return !fs::exists(path, ec);
    }
    const std::string executable = rog::ui::paths::executablePath();
    if (executable.empty())
        return false;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::trunc);
    out << entryText(executable);
    out.close();
    return out.good();
}

} // namespace rog::autostart
