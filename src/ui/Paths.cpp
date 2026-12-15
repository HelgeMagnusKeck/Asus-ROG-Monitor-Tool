#include "ui/Paths.h"

#include <cstdlib>
#include <system_error>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <pwd.h>
#include <unistd.h>
#include <vector>
#else
#include <pwd.h>
#include <unistd.h>
#endif

namespace rog::ui::paths {

namespace fs = std::filesystem;

namespace {

std::string fromFsPath(const fs::path& path)
{
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

} // namespace

fs::path toFsPath(const std::string& utf8)
{
    return fs::path(std::u8string(utf8.begin(), utf8.end()));
}

std::string home()
{
#if defined(_WIN32)
    if (const wchar_t* profile = _wgetenv(L"USERPROFILE"); profile && *profile)
        return fromFsPath(fs::path(profile));
    return {};
#else
    if (const char* env = std::getenv("HOME"); env && *env)
        return env;
    if (const passwd* pw = getpwuid(getuid()); pw && pw->pw_dir)
        return pw->pw_dir;
    return {};
#endif
}

std::string executablePath()
{
#if defined(_WIN32)
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0)
            return {};
        if (length < buffer.size()) {
            buffer.resize(length);
            return fromFsPath(fs::path(buffer));
        }
        buffer.resize(buffer.size() * 2);
    }
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> buffer(size + 1, '\0');
    if (_NSGetExecutablePath(buffer.data(), &size) != 0)
        return {};
    std::error_code ec;
    const fs::path resolved = fs::weakly_canonical(fs::path(buffer.data()), ec);
    return ec ? std::string(buffer.data()) : resolved.string();
#else
    std::error_code ec;
    const fs::path self = fs::read_symlink("/proc/self/exe", ec);
    return ec ? std::string() : self.string();
#endif
}

std::string parentDir(const std::string& path)
{
    return fromFsPath(toFsPath(path).parent_path());
}

bool isFile(const std::string& path)
{
    std::error_code ec;
    return fs::is_regular_file(toFsPath(path), ec);
}

} // namespace rog::ui::paths
