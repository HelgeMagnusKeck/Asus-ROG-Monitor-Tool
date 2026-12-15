#pragma once

// Whether the application starts with the session, as each system has it:
// - Linux: a desktop entry in ~/.config/autostart
// - macOS: a launch agent in ~/Library/LaunchAgents
// - Windows: a value under HKCU\...\CurrentVersion\Run
// Each names the executable running now, and starts it with
// kBackgroundArgument: as its tray icon alone, the popup not opened.
namespace rog::autostart {

inline constexpr const char* kBackgroundArgument = "--background";

bool enabled();
// False where the entry could not be written, or taken away.
bool setEnabled(bool enabled);

} // namespace rog::autostart
