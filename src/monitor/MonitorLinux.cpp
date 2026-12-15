#include "monitor/Monitor.h"

#include "monitor/Edid.h"

#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

// Linux: the display's I2C is a device of its own, /dev/i2c-N, which sysfs
// ties to the connector the display is plugged into. On DisplayPort DDC/CI
// travels over the AUX channel, the connector's own i2c-N; its "ddc" link
// points at a bus the monitor does not answer on. HDMI has only the link.
//
// /dev/i2c-N is root's on a stock system: packaging/linux's udev rule hands
// the display adapters' buses to whoever sits at the machine
// (publish/Linux/install.sh installs it).

namespace rog {

namespace {

namespace fs = std::filesystem;

constexpr const char* kConnectors = "/sys/class/drm";
constexpr const char* kI2cDevices = "/sys/bus/i2c/devices";
// Where a display keeps its EDID, on the same bus.
constexpr uint8_t kEdidAddress = 0x50;
constexpr size_t kEdidBlock = 128;

std::string readText(const fs::path& path)
{
    std::ifstream in(path);
    std::string text;
    std::getline(in, text);
    return text;
}

std::vector<uint8_t> readBytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// "i2c-13" -> 13; -1 for any other name.
int busNumber(const std::string& name)
{
    if (name.rfind("i2c-", 0) != 0 || name.size() == 4)
        return -1;
    char* end = nullptr;
    const long number = std::strtol(name.c_str() + 4, &end, 10);
    return end && *end == '\0' ? static_cast<int>(number) : -1;
}

std::string devicePath(int bus)
{
    return "/dev/i2c-" + std::to_string(bus);
}

class I2cDevice : public ddc::Bus
{
public:
    // The bus opened for the chip at `address`; null, with errno in `error`,
    // where it will not open.
    static std::unique_ptr<I2cDevice> open(int bus, uint8_t address, int* error)
    {
        const int fd = ::open(devicePath(bus).c_str(), O_RDWR | O_CLOEXEC);
        if (fd < 0) {
            *error = errno;
            return nullptr;
        }
        // Taken by a kernel driver of its own: asked for all the same, as
        // ddcutil does.
        if (::ioctl(fd, I2C_SLAVE, static_cast<unsigned long>(address)) < 0
            && (errno != EBUSY || ::ioctl(fd, I2C_SLAVE_FORCE, static_cast<unsigned long>(address)) < 0)) {
            *error = errno;
            ::close(fd);
            return nullptr;
        }
        return std::unique_ptr<I2cDevice>(new I2cDevice(fd));
    }

    ~I2cDevice() override { ::close(m_fd); }

    bool write(const uint8_t* data, size_t size) override
    {
        return ::write(m_fd, data, size) == static_cast<ssize_t>(size);
    }

    bool read(uint8_t* data, size_t size) override { return ::read(m_fd, data, size) == static_cast<ssize_t>(size); }

private:
    explicit I2cDevice(int fd) : m_fd(fd) {}
    int m_fd;
};

// The bus sysfs ties to `connector`, or -1.
int connectorBus(const fs::path& connector)
{
    std::error_code ec;
    for (const fs::directory_entry& entry : fs::directory_iterator(connector, ec)) {
        const int bus = busNumber(entry.path().filename().string());
        if (bus >= 0 && entry.is_directory(ec))
            return bus;
    }
    const fs::path ddc = fs::canonical(connector / "ddc", ec);
    return ec ? -1 : busNumber(ddc.filename().string());
}

// Whether bus `bus` is a display adapter's: the PCI device above it is of
// the display class (0x03....). The mainboard's SMBus, with the memory's
// EEPROMs at the address an EDID has, is not, and is left alone.
bool onDisplayAdapter(int bus)
{
    std::error_code ec;
    fs::path device = fs::canonical(fs::path(kI2cDevices) / ("i2c-" + std::to_string(bus)), ec);
    for (; !ec && device.has_parent_path() && device != device.root_path(); device = device.parent_path()) {
        if (fs::exists(device / "class", ec))
            return readText(device / "class").rfind("0x03", 0) == 0;
    }
    return false;
}

// The bus a display with this EDID answers on, found by reading the EDID off
// each display adapter's bus that is no connector's (`taken`): where the
// driver ties no bus to its connectors, as NVIDIA's own does not. -1 for
// none; `denied` set where a bus would not open for want of permission.
int busByEdid(const std::vector<uint8_t>& edid, const std::vector<int>& taken, bool* denied)
{
    if (edid.size() < kEdidBlock)
        return -1;
    std::vector<int> buses;
    std::error_code ec;
    for (const fs::directory_entry& entry : fs::directory_iterator(kI2cDevices, ec)) {
        const int bus = busNumber(entry.path().filename().string());
        if (bus >= 0 && std::find(taken.begin(), taken.end(), bus) == taken.end())
            buses.push_back(bus);
    }
    std::sort(buses.begin(), buses.end());
    for (const int bus : buses) {
        if (!onDisplayAdapter(bus))
            continue;
        int error = 0;
        const std::unique_ptr<I2cDevice> device = I2cDevice::open(bus, kEdidAddress, &error);
        if (!device) {
            if (error == EACCES || error == EPERM)
                *denied = true;
            continue;
        }
        const uint8_t start = 0;
        uint8_t block[kEdidBlock] = {};
        if (device->write(&start, 1) && device->read(block, sizeof block)
            && std::equal(std::begin(block), std::end(block), edid.begin())) {
            return bus;
        }
    }
    return -1;
}

class LinuxMonitor : public DdcMonitor
{
public:
    LinuxMonitor(MonitorInfo info, int bus, std::vector<uint8_t> edid, std::vector<int> otherBuses)
        : m_bus(bus)
        , m_edid(std::move(edid))
        , m_otherBuses(std::move(otherBuses))
    {
        m_info = std::move(info);
    }

protected:
    ddc::Bus* bus() override
    {
        if (m_device)
            return m_device.get();
        if (m_bus < 0) {
            bool denied = false;
            m_bus = busByEdid(m_edid, m_otherBuses, &denied);
            if (m_bus < 0) {
                fail(denied ? MonitorError::NoAccess : MonitorError::NoBus, denied ? "/dev/i2c-*" : m_info.connection);
                return nullptr;
            }
        }
        int error = 0;
        m_device = I2cDevice::open(m_bus, ddc::kI2cAddress, &error);
        if (!m_device) {
            fail(error == EACCES || error == EPERM ? MonitorError::NoAccess : MonitorError::NoBus, devicePath(m_bus));
            return nullptr;
        }
        return m_device.get();
    }

private:
    int m_bus;
    std::vector<uint8_t> m_edid;
    std::vector<int> m_otherBuses;
    std::unique_ptr<I2cDevice> m_device;
};

// A laptop's own panel, and what is no display at all.
bool isInternal(const std::string& connection)
{
    for (const char* kind : { "eDP", "LVDS", "DSI", "Writeback", "Virtual" })
        if (connection.rfind(kind, 0) == 0)
            return true;
    return false;
}

} // namespace

std::vector<std::unique_ptr<Monitor>> enumerateMonitors()
{
    // Every connector: card1-DP-1, card1-HDMI-A-1 ...
    std::vector<fs::path> connectors;
    std::error_code ec;
    for (const fs::directory_entry& entry : fs::directory_iterator(kConnectors, ec)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("card", 0) == 0 && name.find('-') != std::string::npos)
            connectors.push_back(entry.path());
    }
    std::sort(connectors.begin(), connectors.end());

    // The buses the connectors have between them: none of them is looked at
    // for a display whose own connector names none.
    std::vector<int> connectorBuses;
    for (const fs::path& connector : connectors)
        if (const int bus = connectorBus(connector); bus >= 0)
            connectorBuses.push_back(bus);

    std::vector<std::unique_ptr<Monitor>> monitors;
    for (const fs::path& connector : connectors) {
        const std::string name = connector.filename().string();
        const std::string connection = name.substr(name.find('-') + 1);
        if (isInternal(connection) || readText(connector / "status") != "connected")
            continue;
        const std::vector<uint8_t> edidBytes = readBytes(connector / "edid");
        const std::optional<Edid> edid = parseEdid(edidBytes.data(), edidBytes.size());
        if (!edid)
            continue;
        MonitorInfo info;
        info.name = edid->name;
        info.manufacturer = edid->manufacturer;
        info.product = edid->product;
        info.serial = edid->serial;
        info.connection = connection;
        monitors.push_back(std::make_unique<LinuxMonitor>(std::move(info), connectorBus(connector), edidBytes, connectorBuses));
    }
    return monitors;
}

} // namespace rog
