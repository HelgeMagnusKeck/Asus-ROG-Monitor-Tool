// Starting with the session, as Linux has it: the desktop entry written and
// taken away again -- in a folder of the test's own, the account's autostart
// entries not being the test's to touch.

#include "Check.h"
#include "app/Autostart.h"
#include "ui/Paths.h"

#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

int main()
{
    const fs::path config = fs::temp_directory_path() / ("rog-autostart-test-" + std::to_string(getpid()));
    setenv("XDG_CONFIG_HOME", config.c_str(), 1);
    const fs::path entry = config / "autostart" / "rog-monitor-tool.desktop";

    CHECK(!rog::autostart::enabled());
    // Taking away what is not there is no failure.
    CHECK(rog::autostart::setEnabled(false));

    CHECK(rog::autostart::setEnabled(true));
    CHECK(rog::autostart::enabled());
    CHECK(fs::is_regular_file(entry));
    std::ifstream in(entry);
    std::ostringstream text;
    text << in.rdbuf();
    const std::string written = text.str();
    CHECK(written.rfind("[Desktop Entry]\n", 0) == 0);
    CHECK(written.find("Type=Application\n") != std::string::npos);
    // The executable running now, quoted, and started as its icon alone.
    const std::string exec = "Exec=\"" + rog::ui::paths::executablePath() + "\" --background\n";
    CHECK(written.find(exec) != std::string::npos);
    CHECK(!rog::ui::paths::executablePath().empty() && rog::ui::paths::executablePath().front() == '/');

    // Written again over itself, then gone.
    CHECK(rog::autostart::setEnabled(true));
    CHECK(rog::autostart::setEnabled(false));
    CHECK(!rog::autostart::enabled());
    CHECK(!fs::exists(entry));

    std::error_code ec;
    fs::remove_all(config, ec);
    return checkResult("tst_autostart");
}
