#include "monitor/Monitor.h"

#include "monitor/Edid.h"

#include <windows.h>

#include <cfgmgr32.h>
#include <lowlevelmonitorconfigurationapi.h>
#include <physicalmonitorenumerationapi.h>

#include <cstdlib>
#include <cwchar>
#include <string>
#include <vector>

// Windows: the monitor configuration API (dxva2) speaks DDC/CI itself --
// VCP features and the capabilities string by name -- to the physical
// monitors behind each display of the desktop.

namespace rog {

namespace {

constexpr int kTries = 4;
constexpr DWORD kRetryWaitMs = 120;

std::string utf8(const wchar_t* text)
{
    if (!text || !*text)
        return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(size > 0 ? size : 0), '\0');
    if (size > 0)
        WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), size, nullptr, nullptr);
    while (!out.empty() && out.back() == '\0')
        out.pop_back();
    return out;
}

class WinMonitor : public Monitor
{
public:
    WinMonitor(MonitorInfo info, HANDLE handle)
        : m_handle(handle)
    {
        m_info = std::move(info);
    }
    ~WinMonitor() override { DestroyPhysicalMonitor(m_handle); }

    std::optional<int> input() override
    {
        for (int attempt = 0; attempt < kTries; ++attempt) {
            if (attempt > 0)
                Sleep(kRetryWaitMs);
            DWORD current = 0;
            DWORD maximum = 0;
            if (GetVCPFeatureAndVCPFeatureReply(m_handle, ddc::kInputSource, nullptr, &current, &maximum)) {
                succeed();
                return static_cast<int>(current & 0xFF);
            }
        }
        fail(MonitorError::NoReply);
        return std::nullopt;
    }

    bool setInput(int code) override
    {
        for (int attempt = 0; attempt < kTries; ++attempt) {
            if (attempt > 0)
                Sleep(kRetryWaitMs);
            if (SetVCPFeature(m_handle, ddc::kInputSource, static_cast<DWORD>(code))) {
                succeed();
                return true;
            }
        }
        fail(MonitorError::NoReply);
        return false;
    }

    std::optional<ddc::VcpValue> brightness() override
    {
        for (int attempt = 0; attempt < kTries; ++attempt) {
            if (attempt > 0)
                Sleep(kRetryWaitMs);
            DWORD current = 0;
            DWORD maximum = 0;
            if (GetVCPFeatureAndVCPFeatureReply(m_handle, ddc::kBrightness, nullptr, &current, &maximum)) {
                succeed();
                return ddc::VcpValue { static_cast<uint16_t>(maximum), static_cast<uint16_t>(current) };
            }
        }
        fail(MonitorError::NoReply);
        return std::nullopt;
    }

    bool setBrightness(int value) override
    {
        for (int attempt = 0; attempt < kTries; ++attempt) {
            if (attempt > 0)
                Sleep(kRetryWaitMs);
            if (SetVCPFeature(m_handle, ddc::kBrightness, static_cast<DWORD>(value))) {
                succeed();
                return true;
            }
        }
        fail(MonitorError::NoReply);
        return false;
    }

    bool setPowerMode(int mode) override
    {
        for (int attempt = 0; attempt < kTries; ++attempt) {
            if (attempt > 0)
                Sleep(kRetryWaitMs);
            if (SetVCPFeature(m_handle, ddc::kPowerMode, static_cast<DWORD>(mode))) {
                succeed();
                return true;
            }
        }
        fail(MonitorError::NoReply);
        return false;
    }

    std::string capabilities() override
    {
        for (int attempt = 0; attempt < kTries; ++attempt) {
            if (attempt > 0)
                Sleep(kRetryWaitMs);
            DWORD length = 0;
            if (!GetCapabilitiesStringLength(m_handle, &length) || length == 0)
                continue;
            std::string text(length, '\0');
            if (!CapabilitiesRequestAndCapabilitiesReply(m_handle, text.data(), length))
                continue;
            while (!text.empty() && text.back() == '\0')
                text.pop_back();
            succeed();
            return text;
        }
        fail(MonitorError::NoReply);
        return {};
    }

private:
    HANDLE m_handle;
};

// The monitor devices of a display that show the desktop, in order: the
// ones GetPhysicalMonitorsFromHMONITOR hands out. Windows lists others
// under the same display too, attached and not active -- on a laptop, its
// own panel ahead of the external monitor, with the lid shut -- which
// would pair up with the wrong physical monitor by index.
//
// Each by its device interface path,
// "\\?\DISPLAY#AUSAA1D#5&251a237c&0&UID4352#{e6f07b5f-...}".
std::vector<std::wstring> activeMonitorDevices(const wchar_t* display)
{
    std::vector<std::wstring> paths;
    for (DWORD i = 0;; ++i) {
        DISPLAY_DEVICEW device {};
        device.cb = sizeof device;
        if (!EnumDisplayDevicesW(display, i, &device, EDD_GET_DEVICE_INTERFACE_NAME))
            break;
        if (device.StateFlags & DISPLAY_DEVICE_ACTIVE)
            paths.emplace_back(device.DeviceID);
    }
    return paths;
}

// The device instance behind an interface path: "DISPLAY\AUSAA1D\5&...".
std::wstring instanceId(const std::wstring& interfacePath)
{
    std::wstring id = interfacePath;
    if (id.rfind(L"\\\\?\\", 0) == 0)
        id.erase(0, 4);
    // The interface class's GUID, last.
    if (const size_t guid = id.rfind(L"#{"); guid != std::wstring::npos)
        id.erase(guid);
    for (wchar_t& c : id)
        if (c == L'#')
            c = L'\\';
    return id;
}

// The EDID Windows keeps of a monitor, in its device's hardware key.
std::optional<Edid> readEdid(const std::wstring& instance)
{
    DEVINST node = 0;
    if (CM_Locate_DevNodeW(&node, const_cast<wchar_t*>(instance.c_str()), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS)
        return std::nullopt;
    HKEY key = nullptr;
    if (CM_Open_DevNode_Key(node, KEY_READ, 0, RegDisposition_OpenExisting, &key, CM_REGISTRY_HARDWARE) != CR_SUCCESS)
        return std::nullopt;
    std::vector<uint8_t> bytes(256);
    DWORD size = static_cast<DWORD>(bytes.size());
    DWORD type = 0;
    LSTATUS status = RegQueryValueExW(key, L"EDID", nullptr, &type, bytes.data(), &size);
    if (status == ERROR_MORE_DATA) {
        bytes.resize(size);
        status = RegQueryValueExW(key, L"EDID", nullptr, &type, bytes.data(), &size);
    }
    RegCloseKey(key);
    if (status != ERROR_SUCCESS || type != REG_BINARY)
        return std::nullopt;
    return parseEdid(bytes.data(), size);
}

// The monitor's EDID, as Windows keeps it; the maker's PNP ID and the
// product code from its hardware ID ("DISPLAY\AUSAA1D\...") where Windows
// keeps none.
void identify(const std::wstring& interfacePath, MonitorInfo* info)
{
    const std::wstring instance = instanceId(interfacePath);
    if (const std::optional<Edid> edid = readEdid(instance)) {
        info->name = edid->name;
        info->manufacturer = edid->manufacturer;
        info->product = edid->product;
        info->serial = edid->serial;
        return;
    }
    const size_t start = instance.find(L'\\');
    if (start == std::wstring::npos || instance.size() < start + 8)
        return;
    const wchar_t* id = instance.c_str() + start + 1;
    for (int i = 0; i < 3; ++i)
        info->manufacturer.push_back(static_cast<char>(id[i]));
    const wchar_t product[5] = { id[3], id[4], id[5], id[6], 0 };
    info->product = static_cast<uint16_t>(std::wcstoul(product, nullptr, 16));
}

BOOL CALLBACK onDisplay(HMONITOR display, HDC, LPRECT, LPARAM user)
{
    auto* monitors = reinterpret_cast<std::vector<std::unique_ptr<Monitor>>*>(user);
    MONITORINFOEXW desktop {};
    desktop.cbSize = sizeof desktop;
    if (!GetMonitorInfoW(display, &desktop))
        return TRUE;
    DWORD count = 0;
    if (!GetNumberOfPhysicalMonitorsFromHMONITOR(display, &count) || count == 0)
        return TRUE;
    std::vector<PHYSICAL_MONITOR> physical(count);
    if (!GetPhysicalMonitorsFromHMONITOR(display, count, physical.data()))
        return TRUE;
    const std::vector<std::wstring> devices = activeMonitorDevices(desktop.szDevice);
    for (DWORD i = 0; i < count; ++i) {
        MonitorInfo info;
        info.connection = utf8(desktop.szDevice);
        if (i < devices.size())
            identify(devices[i], &info);
        monitors->push_back(std::make_unique<WinMonitor>(std::move(info), physical[i].hPhysicalMonitor));
    }
    return TRUE;
}

} // namespace

std::vector<std::unique_ptr<Monitor>> enumerateMonitors()
{
    std::vector<std::unique_ptr<Monitor>> monitors;
    EnumDisplayMonitors(nullptr, nullptr, onDisplay, reinterpret_cast<LPARAM>(&monitors));
    return monitors;
}

} // namespace rog
