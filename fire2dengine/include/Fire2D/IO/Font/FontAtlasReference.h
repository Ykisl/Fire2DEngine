#pragma once

#include <cstdint>
#include <string>

namespace Fire2D::IO {

// Заимствованная страница шрифта: атлас спрайтов, глифы которого рисуются его же
// текстурой (пиксели в шрифт не копируются). Путь - от папки шрифта, без
// расширения ("HudSprites", "../Sprites/Hud"); width x height - текстура атласа,
// под которую посчитаны UV глифов.
struct FontAtlasReference {
    std::string path;
    uint32_t    width  = 0;
    uint32_t    height = 0;
};

} // namespace Fire2D::IO
