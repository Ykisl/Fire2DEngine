#pragma once

#include "Fire2D/IO/Sprite/SpriteRect.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

// Атлас спрайтов на CPU - то, что хранит ассет атласа (Unity SpriteAtlas): путь
// общей текстуры + спрайты в ней. Её читает IO::ReadSpriteAtlasData и пишет
// импортёр (Fire2DAtlasc, IO::WriteSpriteAtlasData); Graphics::SpriteAtlas::Create
// строит из неё атлас с уже загруженной текстурой.

namespace Fire2D::IO {

struct SpriteAtlasData {
    // Текстура атласа - как записал импортёр (stem "<name>_atlas", без fres://;
    // Assets::LoadSpriteAtlas добавляет префикс сам).
    std::string             texturePath;
    std::vector<SpriteRect> sprites;

    // Путь есть, имена есть и не повторяются, строки влезают в поля файла.
    bool IsValid(std::string* error = nullptr) const {
        auto fail = [&](const std::string& why) {
            if (error) *error = why;
            return false;
        };
        if (texturePath.empty())           return fail("sprite atlas without a texture path");
        if (texturePath.size() > 0xFFFFu)  return fail("texture path is too long");
        std::vector<std::string> names;
        names.reserve(sprites.size());
        for (const auto& s : sprites) {
            if (s.name.empty())            return fail("sprite without a name");
            if (s.name.size() > 0xFFFFu)   return fail("sprite name is too long");
            names.push_back(s.name);
        }
        std::sort(names.begin(), names.end());
        const auto dup = std::adjacent_find(names.begin(), names.end());
        if (dup != names.end())            return fail("duplicate sprite \"" + *dup + "\"");
        return true;
    }
};

} // namespace Fire2D::IO
