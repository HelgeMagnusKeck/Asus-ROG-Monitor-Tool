#pragma once

#include <algorithm>
#include <cstdint>

namespace rog::ui {

// An 8-bit RGBA colour, not premultiplied.
struct Color {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 255;

    constexpr Color() = default;
    constexpr Color(int red, int green, int blue, int alpha = 255)
        : r(clamp(red))
        , g(clamp(green))
        , b(clamp(blue))
        , a(clamp(alpha))
    {
    }

    static constexpr Color white() { return Color(255, 255, 255); }

    // As Dear ImGui packs it (IM_COL32: A in the high byte, R in the low).
    constexpr uint32_t toImU32() const
    {
        return static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) | (static_cast<uint32_t>(b) << 16)
            | (static_cast<uint32_t>(a) << 24);
    }

private:
    static constexpr uint8_t clamp(int v) { return static_cast<uint8_t>(std::clamp(v, 0, 255)); }
};

} // namespace rog::ui
