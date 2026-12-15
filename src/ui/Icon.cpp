#include "ui/Icon.h"

#include "ui/Painter.h"
#include "ui/Resources.h"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <span>
#include <tuple>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#define NANOSVG_IMPLEMENTATION
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvg.h"
#include "nanosvgrast.h"

namespace rog::ui {

namespace {

struct Parsed {
    NSVGimage* image = nullptr;
    ~Parsed()
    {
        if (image)
            nsvgDelete(image);
    }
};

// Each SVG, parsed once.
NSVGimage* imageFor(const std::string& name)
{
    static std::map<std::string, std::unique_ptr<Parsed>> parsed;
    auto& entry = parsed[name];
    if (!entry) {
        entry = std::make_unique<Parsed>();
        const std::span<const unsigned char> data = resources::find(name);
        if (!data.empty()) {
            // nanosvg parses in place, and wants the text terminated.
            std::vector<char> text(data.begin(), data.end());
            text.push_back('\0');
            entry->image = nsvgParse(text.data(), "px", 96.0f);
        }
    }
    return entry->image;
}

// Rasterized as white coverage into a rectangle of the font atlas, once a
// pixel size. The atlas keeps the rectangle's pixels as it grows; the
// rectangle's place in it is looked up again at each paint.
ImFontAtlasRectId rasterized(const std::string& name, int width, int height)
{
    static std::map<std::tuple<std::string, int, int>, ImFontAtlasRectId> cache;
    const auto key = std::make_tuple(name, width, height);
    if (const auto it = cache.find(key); it != cache.end())
        return it->second;

    ImFontAtlasRectId id = ImFontAtlasRectId_Invalid;
    NSVGimage* image = imageFor(name);
    if (image && image->width > 0 && image->height > 0) {
        std::vector<unsigned char> rgba(static_cast<size_t>(width) * height * 4, 0);
        NSVGrasterizer* rasterizer = nsvgCreateRasterizer();
        // Fitted into the rectangle, centred, its proportions kept.
        const float scale = std::min(width / image->width, height / image->height);
        const float dx = (width - image->width * scale) / 2.0f;
        const float dy = (height - image->height * scale) / 2.0f;
        nsvgRasterize(rasterizer, image, dx, dy, scale, rgba.data(), width, height, width * 4);
        nsvgDeleteRasterizer(rasterizer);

        ImFontAtlas* atlas = ImGui::GetIO().Fonts;
        ImFontAtlasRect r;
        id = atlas->AddCustomRect(width, height, &r);
        if (id != ImFontAtlasRectId_Invalid) {
            ImTextureData* tex = atlas->TexData;
            for (int y = 0; y < height; ++y) {
                for (int x = 0; x < width; ++x) {
                    const unsigned char alpha = rgba[(static_cast<size_t>(y) * width + x) * 4 + 3];
                    auto* out = static_cast<unsigned char*>(tex->GetPixelsAt(r.x + x, r.y + y));
                    if (tex->Format == ImTextureFormat_Alpha8) {
                        out[0] = alpha;
                    } else {
                        out[0] = out[1] = out[2] = 255;
                        out[3] = alpha;
                    }
                }
            }
        }
    }
    cache[key] = id;
    return id;
}

} // namespace

void paintSvgIcon(Painter& painter, const RectF& rect, const std::string& name, const Color& color)
{
    if (!ImGui::GetCurrentContext() || rect.width <= 0.0f || rect.height <= 0.0f)
        return;
    const float density = std::max(1.0f, ImGui::GetIO().DisplayFramebufferScale.x);
    const int width = static_cast<int>(std::lround(rect.width * density));
    const int height = static_cast<int>(std::lround(rect.height * density));
    const ImFontAtlasRectId id = rasterized(name, width, height);
    ImFontAtlasRect r;
    if (id == ImFontAtlasRectId_Invalid || !ImGui::GetIO().Fonts->GetCustomRect(id, &r))
        return;
    painter.drawAtlasImage(rect, PointF(r.uv0.x, r.uv0.y), PointF(r.uv1.x, r.uv1.y), color);
}

} // namespace rog::ui
