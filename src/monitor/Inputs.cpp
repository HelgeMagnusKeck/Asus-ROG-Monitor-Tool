#include "monitor/Inputs.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace rog::inputs {

namespace {

struct Kind {
    const char* tag;
    const char* name;
};

struct Known {
    int code;
    Kind kind;
    int number;
};

constexpr Kind kVga { "VGA", "VGA" };
constexpr Kind kDvi { "DVI", "DVI" };
constexpr Kind kComposite { "CVBS", "Composite" };
constexpr Kind kSVideo { "S-V", "S-Video" };
constexpr Kind kTuner { "TV", "Tuner" };
constexpr Kind kComponent { "YPbPr", "Component" };
constexpr Kind kDisplayPort { "DP", "DisplayPort" };
constexpr Kind kHdmi { "HDMI", "HDMI" };

// MCCS 2.2, feature 0x60.
constexpr Known kInputs[] = {
    { 0x01, kVga, 1 },         { 0x02, kVga, 2 },       { 0x03, kDvi, 1 },       { 0x04, kDvi, 2 },
    { 0x05, kComposite, 1 },   { 0x06, kComposite, 2 }, { 0x07, kSVideo, 1 },    { 0x08, kSVideo, 2 },
    { 0x09, kTuner, 1 },       { 0x0A, kTuner, 2 },     { 0x0B, kTuner, 3 },     { 0x0C, kComponent, 1 },
    { 0x0D, kComponent, 2 },   { 0x0E, kComponent, 3 }, { 0x0F, kDisplayPort, 1 }, { 0x10, kDisplayPort, 2 },
    { 0x11, kHdmi, 1 },        { 0x12, kHdmi, 2 },
};

const Known* find(int code)
{
    for (const Known& input : kInputs)
        if (input.code == code)
            return &input;
    return nullptr;
}

std::string hex(int code)
{
    char text[8];
    std::snprintf(text, sizeof text, "%02X", code & 0xFFFF);
    return text;
}

} // namespace

std::vector<int> fallback()
{
    return { 0x0F, 0x11, 0x12 };
}

std::string tag(int code)
{
    const Known* input = find(code);
    return input ? input->kind.tag : "IN";
}

std::string label(int code, const std::vector<int>& all)
{
    const Known* input = find(code);
    if (!input)
        return "Input " + hex(code);
    const auto sameKind = [input](int other) {
        const Known* o = find(other);
        return o && std::string_view(o->kind.name) == input->kind.name;
    };
    const bool alone = std::count_if(all.begin(), all.end(), sameKind) <= 1;
    return alone ? std::string(input->kind.name) : std::string(input->kind.name) + " " + std::to_string(input->number);
}

int parse(const std::string& word)
{
    std::string w;
    for (const char c : word)
        if (c != '-' && c != '_' && c != ' ')
            w.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    if (w.empty())
        return -1;

    // A number: 0x11, 17.
    if (std::isdigit(static_cast<unsigned char>(w[0]))) {
        char* end = nullptr;
        const long value = std::strtol(w.c_str(), &end, 0);
        return end && *end == '\0' && value > 0 && value <= 0xFF ? static_cast<int>(value) : -1;
    }

    // A kind and, where it has more than one, which: "hdmi2"; "dp" is the
    // first.
    size_t digits = w.size();
    while (digits > 0 && std::isdigit(static_cast<unsigned char>(w[digits - 1])))
        --digits;
    const std::string kind = w.substr(0, digits);
    const int number = digits < w.size() ? std::atoi(w.c_str() + digits) : 1;
    for (const Known& input : kInputs) {
        std::string tagName, fullName;
        for (const char* c = input.kind.tag; *c; ++c)
            if (*c != '-')
                tagName.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*c))));
        for (const char* c = input.kind.name; *c; ++c)
            if (*c != '-')
                fullName.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*c))));
        if ((kind == tagName || kind == fullName) && number == input.number)
            return input.code;
    }
    return -1;
}

} // namespace rog::inputs
