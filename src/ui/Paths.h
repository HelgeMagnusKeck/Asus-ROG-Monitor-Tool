#pragma once

#include <filesystem>
#include <string>

// File system helpers. Paths are UTF-8 strings throughout.
namespace rog::ui::paths {

// The user's home folder; empty where it cannot be found.
std::string home();
// The running executable, absolute.
std::string executablePath();
// The folder `path` is in.
std::string parentDir(const std::string& path);
bool isFile(const std::string& path);
// A UTF-8 path as std::filesystem takes it (wide on Windows).
std::filesystem::path toFsPath(const std::string& utf8);

} // namespace rog::ui::paths
