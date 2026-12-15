#include "ui/Font.h"

#include "ui/Resources.h"

#include "imgui.h"

#include <cmath>

namespace rog::ui {

namespace {

ImFont* g_faces[3] = { nullptr, nullptr, nullptr };

const char* fileFor(Font::Weight weight)
{
    switch (weight) {
    case Font::Weight::Bold:
        return "fonts/Inter-Bold.ttf";
    case Font::Weight::DemiBold:
        return "fonts/Inter-SemiBold.ttf";
    case Font::Weight::Normal:
    default:
        return "fonts/Inter-Regular.ttf";
    }
}

// UTF-8 sequence length of the character starting with `lead`.
size_t sequenceLength(unsigned char lead)
{
    return lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
}

} // namespace

void Font::load()
{
    if (!ImGui::GetCurrentContext())
        return;
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    for (const Weight weight : { Weight::Normal, Weight::DemiBold, Weight::Bold }) {
        const std::span<const unsigned char> data = resources::find(fileFor(weight));
        if (data.empty())
            continue;
        ImFontConfig config;
        // The bytes are the executable's: not the atlas's to free.
        config.FontDataOwnedByAtlas = false;
        config.OversampleH = 2;
        config.OversampleV = 1;
        g_faces[static_cast<int>(weight)] = atlas->AddFontFromMemoryTTF(
            const_cast<unsigned char*>(data.data()), static_cast<int>(data.size()), 0.0f, &config);
    }
}

ImFont* Font::face(Weight weight)
{
    return ImGui::GetCurrentContext() ? g_faces[static_cast<int>(weight)] : nullptr;
}

void Font::setDensity(float density)
{
    for (ImFont* face : g_faces)
        if (face)
            face->CurrentRasterizerDensity = density;
}

FontMetrics::FontMetrics(const Font& font)
    : m_font(font)
{
}

int FontMetrics::height() const
{
    return static_cast<int>(std::ceil(m_font.size * 1.2f));
}

float FontMetrics::horizontalAdvanceF(const std::string& text) const
{
    if (text.empty())
        return 0.0f;
    if (ImFont* face = Font::face(m_font.weight))
        return face->CalcTextSizeA(m_font.size, 1.0e9f, 0.0f, text.data(), text.data() + text.size()).x;
    // An estimate, for measuring without a window.
    size_t characters = 0;
    for (size_t at = 0; at < text.size(); at += sequenceLength(static_cast<unsigned char>(text[at])))
        ++characters;
    return static_cast<float>(characters) * m_font.size * 0.55f;
}

int FontMetrics::horizontalAdvance(const std::string& text) const
{
    return static_cast<int>(std::ceil(horizontalAdvanceF(text)));
}

std::string FontMetrics::elidedText(const std::string& text, int width) const
{
    if (horizontalAdvanceF(text) <= static_cast<float>(width))
        return text;
    static const std::string ellipsis = "\xE2\x80\xA6";
    const float room = static_cast<float>(width) - horizontalAdvanceF(ellipsis);
    std::string kept;
    for (size_t at = 0; at < text.size();) {
        const size_t length = std::min(sequenceLength(static_cast<unsigned char>(text[at])), text.size() - at);
        const std::string next = kept + text.substr(at, length);
        if (horizontalAdvanceF(next) > room)
            break;
        kept = next;
        at += length;
    }
    while (!kept.empty() && kept.back() == ' ')
        kept.pop_back();
    return kept + ellipsis;
}

std::vector<std::string> FontMetrics::wrappedLines(const std::string& text, int width) const
{
    std::vector<std::string> lines;
    std::string line;
    size_t at = 0;
    while (at < text.size()) {
        // The next word, with the spaces before it.
        size_t end = at;
        while (end < text.size() && text[end] == ' ')
            ++end;
        while (end < text.size() && text[end] != ' ')
            ++end;
        const std::string word = text.substr(at, end - at);
        const std::string candidate = line + word;
        if (line.empty() || horizontalAdvanceF(candidate) <= static_cast<float>(width)) {
            line = candidate;
        } else {
            lines.push_back(line);
            const size_t start = word.find_first_not_of(' ');
            line = start == std::string::npos ? std::string() : word.substr(start);
        }
        at = end;
    }
    if (!line.empty())
        lines.push_back(line);
    for (std::string& l : lines) {
        const size_t start = l.find_first_not_of(' ');
        l = start == std::string::npos ? std::string() : l.substr(start);
    }
    return lines;
}

} // namespace rog::ui
