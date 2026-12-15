#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// DDC/CI: the monitor's control channel on the video cable, an I2C device at
// address 0x37 that answers VESA MCCS commands. Nothing here knows a
// platform; each one supplies a Bus.
namespace rog::ddc {

inline constexpr uint8_t kI2cAddress = 0x37;
// The host's address, which every message to the display starts with.
inline constexpr uint8_t kHostAddress = 0x51;
// VCP feature 0x60: which input the display shows.
inline constexpr uint8_t kInputSource = 0x60;
// VCP feature 0x10: the backlight's brightness, 0 up to the display's
// maximum (100 on most).
inline constexpr uint8_t kBrightness = 0x10;
// VCP feature 0xD6: the display's power mode -- 0x01 on, 0x05 off as its own
// button turns it off (the ROG monitors list these two: D6(01 05)). Off, its
// button turns it on again: 0x01 sent to it is taken and not acted on.
inline constexpr uint8_t kPowerMode = 0xD6;
inline constexpr uint16_t kPowerOn = 0x01;
inline constexpr uint16_t kPowerOff = 0x05;

// How bytes reach the display and come back: the platform's I2C.
class Bus
{
public:
    virtual ~Bus() = default;
    // One I2C write to 0x37: `data` starts with the host's address byte and
    // ends with the checksum, as the builders below make it.
    virtual bool write(const uint8_t* data, size_t size) = 0;
    // One I2C read from 0x37 of `size` bytes, the first of them the
    // display's own address byte (0x6E).
    virtual bool read(uint8_t* data, size_t size) = 0;
};

// ---- messages to the display ----
std::vector<uint8_t> vcpGetRequest(uint8_t feature);
std::vector<uint8_t> vcpSetRequest(uint8_t feature, uint16_t value);
std::vector<uint8_t> capabilitiesRequest(uint16_t offset);

// ---- its replies ----
struct VcpValue {
    uint16_t maximum = 0;
    uint16_t current = 0;
};
// The reply to a VCP get for `feature`; nothing for a reply that is not
// whole, not for that feature, or says the display does not have it.
std::optional<VcpValue> parseVcpReply(const uint8_t* data, size_t size, uint8_t feature);

struct CapabilitiesFragment {
    uint16_t offset = 0;
    std::string text;
};
std::optional<CapabilitiesFragment> parseCapabilitiesReply(const uint8_t* data, size_t size);

// ---- whole exchanges ----
// With the waits the standard asks for between a request and its reply, and
// a few tries: a display busy with something else answers with nothing.
std::optional<VcpValue> getVcp(Bus& bus, uint8_t feature);
bool setVcp(Bus& bus, uint8_t feature, uint16_t value);
// The capabilities string, read fragment by fragment; empty where the
// display does not give it whole. Takes a second or two.
std::string readCapabilities(Bus& bus);

} // namespace rog::ddc
