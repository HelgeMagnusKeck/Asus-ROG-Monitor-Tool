# Third-party notices

ROG Monitor Tool uses the following third-party components. The core library
(`src/monitor`) and `rog-monitor-cli` use none of them; they are only used by
the tray app.

## Downloaded at build time

These are fetched by CMake (FetchContent) on the first configure. They are not
stored in this repository. Their full license texts come with their sources.

| Component | Version | License | Upstream |
|-----------|---------|---------|----------|
| GLFW | 3.5.1 | zlib/libpng License | https://github.com/glfw/glfw |
| Dear ImGui | 1.93.1 | MIT License | https://github.com/ocornut/imgui |
| nanosvg | commit 239e102 | zlib License | https://github.com/memononen/nanosvg |
| nlohmann/json | 3.12.0 | MIT License | https://github.com/nlohmann/json |

## Bundled in this repository

| Component | Version | License | Upstream | Location |
|-----------|---------|---------|----------|----------|
| Inter font | 4.1 | SIL Open Font License 1.1 | https://github.com/rsms/inter | `resources/fonts/` (license: `resources/fonts/OFL.txt`) |
| ROG mark (Simple Icons) | | CC0 1.0 Universal | https://github.com/simple-icons/simple-icons | `resources/icons/rog.svg` (see `resources/icons/SOURCE.txt`) |

The ROG mark is released under CC0 by Simple Icons, but "ROG", "Republic of
Gamers" and the ROG mark remain trademarks of ASUSTeK Computer Inc. This
project is not affiliated with or endorsed by ASUS.

## Distributing binaries

GLFW, Dear ImGui, nanosvg, nlohmann/json and the Inter font are compiled or
embedded into the app. Anyone distributing binaries of ROG Monitor Tool should
ship this file together with the license texts of these components (the MIT and
zlib notices from their sources, and `resources/fonts/OFL.txt`).
