#include "monitor/Monitor.h"

#include "monitor/Edid.h"

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>

#include <unistd.h>

// macOS, on Apple silicon: the display coprocessor's AV service of each
// external display (DCPAVServiceProxy in the I/O registry) takes I2C to the
// display. Its calls are IOKit's, exported and not declared in any header --
// what MonitorControl, BetterDisplay and m1ddc all go through.
//
// A Mac with an Intel processor has no such service, and none is found
// there: its IOFramebuffer I2C is not written here.

#if defined(__arm64__)

extern "C" {
typedef CFTypeRef IOAVServiceRef;
IOAVServiceRef IOAVServiceCreateWithService(CFAllocatorRef allocator, io_service_t service);
IOReturn IOAVServiceCopyEDID(IOAVServiceRef service, CFDataRef* edid);
IOReturn IOAVServiceReadI2C(IOAVServiceRef service, uint32_t chipAddress, uint32_t offset, void* outputBuffer,
                            uint32_t outputBufferSize);
IOReturn IOAVServiceWriteI2C(IOAVServiceRef service, uint32_t chipAddress, uint32_t dataAddress, void* inputBuffer,
                             uint32_t inputBufferSize);
}

namespace rog {

namespace {

class AvServiceBus : public ddc::Bus
{
public:
    explicit AvServiceBus(IOAVServiceRef service) : m_service(service) {}
    ~AvServiceBus() override { CFRelease(m_service); }

    bool write(const uint8_t* data, size_t size) override
    {
        // The first byte -- the host's address -- is the call's "data
        // address"; the rest follows it on the wire.
        if (size < 2)
            return false;
        std::vector<uint8_t> rest(data + 1, data + size);
        // Twice, a moment apart, as MonitorControl sends everything: the
        // coprocessor drops a message now and then, and each of DDC/CI's
        // says the same thing said twice.
        bool sent = false;
        for (int i = 0; i < 2; ++i) {
            usleep(10000);
            sent = IOAVServiceWriteI2C(m_service, ddc::kI2cAddress, data[0], rest.data(), static_cast<uint32_t>(rest.size()))
                       == kIOReturnSuccess
                   || sent;
        }
        return sent;
    }

    bool read(uint8_t* data, size_t size) override
    {
        return IOAVServiceReadI2C(m_service, ddc::kI2cAddress, 0, data, static_cast<uint32_t>(size)) == kIOReturnSuccess;
    }

private:
    IOAVServiceRef m_service;
};

class MacMonitor : public DdcMonitor
{
public:
    MacMonitor(MonitorInfo info, IOAVServiceRef service)
        : m_bus(service)
    {
        m_info = std::move(info);
    }

protected:
    ddc::Bus* bus() override { return &m_bus; }

private:
    AvServiceBus m_bus;
};

bool isExternal(io_service_t service)
{
    const CFTypeRef location = IORegistryEntryCreateCFProperty(service, CFSTR("Location"), kCFAllocatorDefault, 0);
    if (!location)
        return false;
    const bool external = CFGetTypeID(location) == CFStringGetTypeID()
                       && CFStringCompare(static_cast<CFStringRef>(location), CFSTR("External"), 0) == kCFCompareEqualTo;
    CFRelease(location);
    return external;
}

} // namespace

std::vector<std::unique_ptr<Monitor>> enumerateMonitors()
{
    std::vector<std::unique_ptr<Monitor>> monitors;
    io_iterator_t services = 0;
    if (IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceNameMatching("DCPAVServiceProxy"), &services)
        != KERN_SUCCESS) {
        return monitors;
    }
    for (io_service_t service = 0; (service = IOIteratorNext(services)) != 0; IOObjectRelease(service)) {
        if (!isExternal(service))
            continue;
        const IOAVServiceRef av = IOAVServiceCreateWithService(kCFAllocatorDefault, service);
        if (!av)
            continue;
        MonitorInfo info;
        info.connection = "External " + std::to_string(monitors.size() + 1);
        CFDataRef edidData = nullptr;
        if (IOAVServiceCopyEDID(av, &edidData) == kIOReturnSuccess && edidData) {
            const std::optional<Edid> edid =
                parseEdid(CFDataGetBytePtr(edidData), static_cast<size_t>(CFDataGetLength(edidData)));
            if (edid) {
                info.name = edid->name;
                info.manufacturer = edid->manufacturer;
                info.product = edid->product;
                info.serial = edid->serial;
            }
        }
        if (edidData)
            CFRelease(edidData);
        // The monitor keeps the service, and lets it go with itself.
        monitors.push_back(std::make_unique<MacMonitor>(std::move(info), av));
    }
    IOObjectRelease(services);
    return monitors;
}

} // namespace rog

#else

namespace rog {

std::vector<std::unique_ptr<Monitor>> enumerateMonitors()
{
    return {};
}

} // namespace rog

#endif
