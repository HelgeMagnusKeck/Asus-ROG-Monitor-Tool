#pragma once

#include <span>
#include <string_view>

// Files compiled into the executable (cmake/EmbedFiles.cmake), by their
// path under resources/: "fonts/Inter-Bold.ttf", "icons/rog.svg".
namespace rog::ui::resources {

// Empty where there is no such file.
std::span<const unsigned char> find(std::string_view name);

} // namespace rog::ui::resources
