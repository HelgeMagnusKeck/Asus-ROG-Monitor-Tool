// Starting with the session, as Windows has it: the value under
// HKCU\Software\Microsoft\Windows\CurrentVersion\Run written and taken away
// again -- under a key of the test's own, which stands in for
// HKEY_CURRENT_USER in this process (RegOverridePredefKey), the account's
// own Run key not being the test's to touch.

#include "Check.h"
#include "app/Autostart.h"

#include <windows.h>

#include <cstdio>
#include <optional>
#include <string>

namespace {

constexpr const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
// The name setup.iss takes away at uninstall: the two go together.
constexpr const wchar_t* kValue = L"ROG Monitor Tool";

std::optional<std::wstring> runValue()
{
    DWORD size = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kValue, RRF_RT_REG_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS)
        return std::nullopt;
    std::wstring text(size / sizeof(wchar_t), L'\0');
    if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kValue, RRF_RT_REG_SZ, nullptr, text.data(), &size) != ERROR_SUCCESS)
        return std::nullopt;
    text.resize(size / sizeof(wchar_t));
    while (!text.empty() && text.back() == L'\0')
        text.pop_back();
    return text;
}

std::wstring executablePath()
{
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return path;
}

} // namespace

int main()
{
    // The account's own value, as it is before: the same after.
    const std::optional<std::wstring> before = runValue();

    const std::wstring scratch = L"Software\\RogMonitorToolTest-" + std::to_wstring(GetCurrentProcessId());
    HKEY root = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, scratch.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &root, nullptr)
        != ERROR_SUCCESS) {
        std::fprintf(stderr, "tst_autostart: no key of its own under HKEY_CURRENT_USER\n");
        return 1;
    }
    if (RegOverridePredefKey(HKEY_CURRENT_USER, root) != ERROR_SUCCESS) {
        std::fprintf(stderr, "tst_autostart: HKEY_CURRENT_USER could not be stood in for\n");
        RegCloseKey(root);
        RegDeleteTreeW(HKEY_CURRENT_USER, scratch.c_str());
        RegDeleteKeyW(HKEY_CURRENT_USER, scratch.c_str());
        return 1;
    }

    CHECK(!rog::autostart::enabled());
    // Taking away what is not there is no failure.
    CHECK(rog::autostart::setEnabled(false));

    CHECK(rog::autostart::setEnabled(true));
    CHECK(rog::autostart::enabled());
    // The executable running now, quoted, and started as its icon alone.
    const std::optional<std::wstring> written = runValue();
    CHECK(written.has_value());
    CHECK(written.value_or(L"") == L"\"" + executablePath() + L"\" --background");

    // Written again over itself, then gone.
    CHECK(rog::autostart::setEnabled(true));
    CHECK(rog::autostart::setEnabled(false));
    CHECK(!rog::autostart::enabled());
    CHECK(!runValue().has_value());

    RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
    RegCloseKey(root);
    RegDeleteTreeW(HKEY_CURRENT_USER, scratch.c_str());
    RegDeleteKeyW(HKEY_CURRENT_USER, scratch.c_str());

    CHECK(runValue() == before);
    return checkResult("tst_autostart");
}
