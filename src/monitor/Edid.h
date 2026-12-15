#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

// What a display says of itself in its EDID, as far as the tool reads it.
namespace rog {

struct Edid {
    // The maker's three-letter PNP ID: "AUS" for ASUS.
    std::string manufacturer;
    uint16_t product = 0;
    uint32_t serialNumber = 0;
    // The display's name descriptor ("XG27AQDMGR"), and its serial as text;
    // either may be empty.
    std::string name;
    std::string serial;
};

// From the EDID's base block, the first 128 bytes; nothing for less, or for
// bytes that do not start as an EDID does.
std::optional<Edid> parseEdid(const uint8_t* data, size_t size);

// The maker a PNP ID stands for where the tool knows it -- "ASUS" for "AUS"
// -- and the ID itself where not.
std::string manufacturerName(const std::string& pnpId);

} // namespace rog
