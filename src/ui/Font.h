#pragma once

#include <string>
#include <vector>

struct ImFont;

namespace rog::ui {

// A face and a size, in logical pixels. The faces are Inter's, compiled
// into the executable (resources/fonts); Font::load() puts them into the
// Dear ImGui atlas once a context exists.
struct Font {
    enum class Weight {
        Normal,
        DemiBold,
        Bold,
    };

    float size = 12.0f;
    Weight weight = Weight::Normal;

    Font() = default;
    Font(float pointSize, Weight w = Weight::Normal) : size(pointSize), weight(w) {}

    // Into the current ImGui context's atlas. Once, before the first frame.
    static void load();
    // The face for `weight`; null before load() or without a context.
    static ImFont* face(Weight weight);
    // Device pixels per logical pixel: glyphs are rasterized at that
    // density. Set by the window before each frame.
    static void setDensity(float density);
};

// Measures text in a font. Without fonts loaded (tests: no window), an
// estimate from the size.
class FontMetrics
{
public:
    explicit FontMetrics(const Font& font);

    int height() const;
    float horizontalAdvanceF(const std::string& text) const;
    int horizontalAdvance(const std::string& text) const;
    // `text` cut to `width`, with an ellipsis where it was cut.
    std::string elidedText(const std::string& text, int width) const;
    // `text` broken into lines no wider than `width`, at spaces where it can
    // be.
    std::vector<std::string> wrappedLines(const std::string& text, int width) const;

private:
    Font m_font;
};

} // namespace rog::ui
