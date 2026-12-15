#include "monitor/Ddc.h"

#include <algorithm>
#include <chrono>
#include <initializer_list>
#include <thread>

namespace rog::ddc {

namespace {

// The display's address as a write (0x37 << 1): what the checksum of a
// message to it starts from, and what its replies name as their source.
constexpr uint8_t kDisplayWrite = 0x6E;
// What the checksum of a reply starts from: the host's address as the
// standard has it there, 0x50.
constexpr uint8_t kReplySeed = 0x50;

constexpr uint8_t kOpVcpRequest = 0x01;
constexpr uint8_t kOpVcpReply = 0x02;
constexpr uint8_t kOpVcpSet = 0x03;
constexpr uint8_t kOpCapabilitiesRequest = 0xF3;
constexpr uint8_t kOpCapabilitiesReply = 0xE3;

// A VCP reply: its length byte, eight bytes, its checksum, after the source.
constexpr size_t kVcpReplySize = 11;
// A capabilities reply holds up to 32 characters after its opcode and
// offset.
constexpr size_t kCapabilitiesReplySize = 2 + 3 + 32 + 1;

// The standard's waits: 40 ms before a VCP reply is read, 50 ms after a set
// and before a capabilities reply. Longer after a try that failed.
constexpr auto kReplyWait = std::chrono::milliseconds(50);
constexpr auto kRetryWait = std::chrono::milliseconds(120);
constexpr int kTries = 4;
// A string longer than this is a display repeating itself.
constexpr size_t kCapabilitiesLimit = 16 * 1024;

// A message to the display: the host's address, the payload's length, the
// payload, and the checksum over all of it and the display's address.
std::vector<uint8_t> frame(std::initializer_list<uint8_t> payload)
{
    std::vector<uint8_t> out(payload.size() + 3);
    out[0] = kHostAddress;
    out[1] = static_cast<uint8_t>(0x80 | payload.size());
    std::copy(payload.begin(), payload.end(), out.begin() + 2);
    uint8_t sum = kDisplayWrite;
    for (size_t i = 0; i + 1 < out.size(); ++i)
        sum ^= out[i];
    out.back() = sum;
    return out;
}

// A reply's payload -- what lies between its length byte and its checksum --
// where the reply is whole: from the display, as long as it says, its
// checksum right. Empty for the null message a busy display sends.
struct Payload {
    const uint8_t* data = nullptr;
    size_t size = 0;
};

std::optional<Payload> payloadOf(const uint8_t* data, size_t size)
{
    if (!data || size < 3 || data[0] != kDisplayWrite || !(data[1] & 0x80))
        return std::nullopt;
    const size_t length = data[1] & 0x7F;
    if (2 + length + 1 > size)
        return std::nullopt;
    uint8_t sum = kReplySeed;
    for (size_t i = 0; i < 2 + length; ++i)
        sum ^= data[i];
    if (sum != data[2 + length])
        return std::nullopt;
    return Payload { data + 2, length };
}

void wait(std::chrono::milliseconds time)
{
    std::this_thread::sleep_for(time);
}

} // namespace

std::vector<uint8_t> vcpGetRequest(uint8_t feature)
{
    return frame({ kOpVcpRequest, feature });
}

std::vector<uint8_t> vcpSetRequest(uint8_t feature, uint16_t value)
{
    return frame({ kOpVcpSet, feature, static_cast<uint8_t>(value >> 8), static_cast<uint8_t>(value & 0xFF) });
}

std::vector<uint8_t> capabilitiesRequest(uint16_t offset)
{
    return frame({ kOpCapabilitiesRequest, static_cast<uint8_t>(offset >> 8), static_cast<uint8_t>(offset & 0xFF) });
}

std::optional<VcpValue> parseVcpReply(const uint8_t* data, size_t size, uint8_t feature)
{
    const std::optional<Payload> payload = payloadOf(data, size);
    // Opcode, result (0: the display has the feature), the feature, its
    // type, then the maximum and the present value, high byte first.
    if (!payload || payload->size != 8 || payload->data[0] != kOpVcpReply || payload->data[1] != 0
        || payload->data[2] != feature) {
        return std::nullopt;
    }
    const uint8_t* p = payload->data;
    return VcpValue { static_cast<uint16_t>((p[4] << 8) | p[5]), static_cast<uint16_t>((p[6] << 8) | p[7]) };
}

std::optional<CapabilitiesFragment> parseCapabilitiesReply(const uint8_t* data, size_t size)
{
    const std::optional<Payload> payload = payloadOf(data, size);
    if (!payload || payload->size < 3 || payload->data[0] != kOpCapabilitiesReply)
        return std::nullopt;
    const uint8_t* p = payload->data;
    CapabilitiesFragment fragment;
    fragment.offset = static_cast<uint16_t>((p[1] << 8) | p[2]);
    fragment.text.assign(reinterpret_cast<const char*>(p + 3), payload->size - 3);
    return fragment;
}

std::optional<VcpValue> getVcp(Bus& bus, uint8_t feature)
{
    const std::vector<uint8_t> request = vcpGetRequest(feature);
    for (int attempt = 0; attempt < kTries; ++attempt) {
        if (attempt > 0)
            wait(kRetryWait);
        if (!bus.write(request.data(), request.size()))
            continue;
        wait(kReplyWait);
        uint8_t reply[kVcpReplySize] = {};
        if (!bus.read(reply, sizeof reply))
            continue;
        if (const std::optional<VcpValue> value = parseVcpReply(reply, sizeof reply, feature))
            return value;
    }
    return std::nullopt;
}

bool setVcp(Bus& bus, uint8_t feature, uint16_t value)
{
    const std::vector<uint8_t> request = vcpSetRequest(feature, value);
    for (int attempt = 0; attempt < kTries; ++attempt) {
        if (attempt > 0)
            wait(kRetryWait);
        if (bus.write(request.data(), request.size())) {
            wait(kReplyWait);
            return true;
        }
    }
    return false;
}

std::string readCapabilities(Bus& bus)
{
    std::string text;
    while (text.size() < kCapabilitiesLimit) {
        const std::vector<uint8_t> request = capabilitiesRequest(static_cast<uint16_t>(text.size()));
        std::optional<CapabilitiesFragment> fragment;
        for (int attempt = 0; attempt < kTries && !fragment; ++attempt) {
            if (attempt > 0)
                wait(kRetryWait);
            if (!bus.write(request.data(), request.size()))
                continue;
            wait(kReplyWait);
            uint8_t reply[kCapabilitiesReplySize] = {};
            if (!bus.read(reply, sizeof reply))
                continue;
            fragment = parseCapabilitiesReply(reply, sizeof reply);
            // One for another offset is the answer to a question not asked.
            if (fragment && fragment->offset != text.size())
                fragment.reset();
        }
        if (!fragment)
            return {};
        // An empty fragment ends the string.
        if (fragment->text.empty())
            break;
        text += fragment->text;
    }
    // Some displays pad the last fragment with NULs.
    while (!text.empty() && text.back() == '\0')
        text.pop_back();
    return text;
}

} // namespace rog::ddc
