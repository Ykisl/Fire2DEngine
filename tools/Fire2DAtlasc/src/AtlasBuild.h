#pragma once

// Сборка атласа из .spriteatlas в память: разбор декларации, картинки,
// нарезка (rect / grid), упаковка. Общая для Fire2DAtlasc (пишет .fsa + .ftex)
// и Fire2DFontc (atlas { } в .font берёт прямоугольники спрайтов и пиксели атласа,
// собранного той же функцией, - координаты всегда совпадают с настоящим атласом).

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D::Atlasc {

enum class AtlasFilter { Default, Nearest, Linear };

// Спрайт в текстуре атласа: пиксели, (0,0) - левый верхний угол.
struct AtlasPlacement {
    int         x = 0, y = 0, w = 0, h = 0;
    std::string name;
    float       pivotX = 0.5f, pivotY = 0.5f;
};

struct AtlasResult {
    int                         width = 0, height = 0;
    std::vector<uint8_t>        pixels;              // RGBA8 top-down, width*height*4
    std::vector<AtlasPlacement> placements;
    bool                        asIs    = false;     // image без перепаковки: текстура = картинка
    bool                        insetUv = true;
    AtlasFilter                 filter  = AtlasFilter::Default;
    std::vector<std::filesystem::path> deps;         // прочитанные картинки и папки source

    const AtlasPlacement* Find(std::string_view name) const;
};

// false - ошибка, err заполнен (без имени файла - его добавляет вызывающий).
bool BuildAtlas(const std::filesystem::path& declPath, AtlasResult& out, std::string& err);

// .ftex (F2DT, RGBA8, без мипов; filter запекается во флаги) и .fsa (F2DA).
std::vector<uint8_t> SerializeTextureBlob(const AtlasResult& atlas);
std::vector<uint8_t> SerializeFsaBlob(const AtlasResult& atlas, const std::string& textureUri);

} // namespace Fire2D::Atlasc
