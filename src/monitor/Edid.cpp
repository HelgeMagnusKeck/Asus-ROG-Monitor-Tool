#include "monitor/Edid.h"

#include <cstring>
#include <initializer_list>

namespace rog {

namespace {

constexpr size_t kBaseBlock = 128;
constexpr uint8_t kHeader[8] = { 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00 };
// The four 18-byte descriptors of the base block.
constexpr size_t kDescriptors[] = { 54, 72, 90, 108 };
constexpr uint8_t kTagSerial = 0xFF;
constexpr uint8_t kTagName = 0xFC;

// A descriptor's text: up to 13 characters, ended by a line feed and padded
// with spaces.
std::string descriptorText(const uint8_t* descriptor)
{
    std::string text;
    for (size_t i = 5; i < 18; ++i) {
        const char c = static_cast<char>(descriptor[i]);
        if (c == '\n' || c == '\0')
            break;
        text.push_back(c);
    }
    while (!text.empty() && text.back() == ' ')
        text.pop_back();
    return text;
}

} // namespace

std::optional<Edid> parseEdid(const uint8_t* data, size_t size)
{
    if (!data || size < kBaseBlock || std::memcmp(data, kHeader, sizeof kHeader) != 0)
        return std::nullopt;

    Edid edid;
    // Three letters of five bits each, 1 for A, high byte first.
    const unsigned id = (static_cast<unsigned>(data[8]) << 8) | data[9];
    for (const int shift : { 10, 5, 0 }) {
        const unsigned letter = (id >> shift) & 0x1F;
        edid.manufacturer.push_back(letter >= 1 && letter <= 26 ? static_cast<char>('A' + letter - 1) : '?');
    }
    edid.product = static_cast<uint16_t>(data[10] | (data[11] << 8));
    edid.serialNumber = static_cast<uint32_t>(data[12]) | (static_cast<uint32_t>(data[13]) << 8)
                      | (static_cast<uint32_t>(data[14]) << 16) | (static_cast<uint32_t>(data[15]) << 24);

    for (const size_t at : kDescriptors) {
        const uint8_t* d = data + at;
        // A display descriptor starts with three zero bytes; anything else
        // there is a timing.
        if (d[0] != 0 || d[1] != 0 || d[2] != 0)
            continue;
        if (d[3] == kTagName)
            edid.name = descriptorText(d);
        else if (d[3] == kTagSerial)
            edid.serial = descriptorText(d);
    }
    return edid;
}

std::string manufacturerName(const std::string& pnpId)
{
    static const struct {
        const char* id;
        const char* name;
    } kMakers[] = {
        { "AUS", "ASUS" },     { "ACI", "ASUS" },    { "ACR", "Acer" },     { "AOC", "AOC" },
        { "APP", "Apple" },    { "BNQ", "BenQ" },    { "DEL", "Dell" },     { "EIZ", "EIZO" },
        { "GBT", "Gigabyte" }, { "GSM", "LG" },      { "HPN", "HP" },       { "HWP", "HP" },
        { "IVM", "iiyama" },   { "LEN", "Lenovo" },  { "MSI", "MSI" },      { "NEC", "NEC" },
        { "PHL", "Philips" },  { "SAM", "Samsung" }, { "SNY", "Sony" },     { "VSC", "ViewSonic" },
    };
    for (const auto& maker : kMakers)
        if (pnpId == maker.id)
            return maker.name;
    return pnpId;
}

} // namespace rog
