#pragma once

#include "Fire2D/IO/Texture/TextureFilterChoice.h"
#include "Fire2D/IO/Texture/TextureFormat.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

// Текстура на CPU - то, что хранит текстурный ассет, без устройства (Unity: данные
// Texture2D - GetPixelData / LoadRawTextureData). Её читает IO::ReadTextureData
// (запечённый ассет), IO::DecodeImage (PNG/JPG/...) или собирает код; из неё
// создаётся Graphics::Texture::Create. Строится на любом потоке.
//
//   IO::TextureData d;
//   d.width = 256; d.height = 256; d.format = IO::TextureFormat::RGBA8;
//   d.AddLevel(pixels);                         // mip 0, строки сверху вниз
//   auto tex = Graphics::Texture::Create(d);

namespace Fire2D::IO {

struct TextureData {
    uint32_t            width  = 0;
    uint32_t            height = 0;
    TextureFormat       format = TextureFormat::Unknown;
    bool                srgb          = false;   // цвет в sRGB (RGBA8 / BC7): GPU линеаризует на сэмпле
    bool                premultiplied = false;   // RGB уже умножен на альфу
    // Строки снизу вверх. Пиксели движка - всегда сверху вниз; флаг ставит только
    // кук блочно-сжатых уровней под бэкенд с началом снизу (GL / WebGL): блоки
    // нельзя перевернуть на заливке.
    bool                rowsBottomUp  = false;
    TextureFilterChoice filter        = TextureFilterChoice::Default;   // запечённый фильтр

    // Уровни подряд, mip 0 первым, начиная с dataOffset. ReadTextureData забирает
    // буфер файла без копии - уровни лежат за заголовком.
    std::vector<uint8_t> storage;
    std::size_t          dataOffset = 0;
    uint32_t             mipCount   = 0;

    uint32_t    LevelWidth (uint32_t level) const { return std::max(width  >> level, 1u); }
    uint32_t    LevelHeight(uint32_t level) const { return std::max(height >> level, 1u); }
    std::size_t LevelBytes (uint32_t level) const {
        return std::size_t(TextureLevelBytes(format, LevelWidth(level), LevelHeight(level)));
    }

    // Байты уровня (уровень < mipCount, данные IsValid).
    std::span<const uint8_t> Level(uint32_t level) const {
        std::size_t offset = dataOffset;
        for (uint32_t i = 0; i < level; ++i) offset += LevelBytes(i);
        return { storage.data() + offset, LevelBytes(level) };
    }

    // Уровней в полной цепочке: до 1x1 (4x2 -> 4x2, 2x1, 1x1).
    uint32_t MaxMipCount() const {
        uint32_t n = 1;
        for (uint32_t s = std::max(width, height); s > 1; s >>= 1) ++n;
        return n;
    }

    // Дописать следующий уровень; false - цепочка полна или не тот размер
    // (нужно LevelBytes(mipCount)).
    bool AddLevel(std::span<const uint8_t> bytes) {
        if (mipCount >= MaxMipCount() || bytes.size() != LevelBytes(mipCount)) return false;
        storage.insert(storage.end(), bytes.begin(), bytes.end());
        ++mipCount;
        return true;
    }

    // Размеры и формат известны, уровней не больше полной цепочки, байтов хватает.
    bool IsValid() const {
        if (width == 0 || height == 0 || mipCount == 0 || !IsKnownTextureFormat(format)) return false;
        if (mipCount > MaxMipCount() || dataOffset > storage.size()) return false;
        uint64_t total = 0;
        for (uint32_t i = 0; i < mipCount; ++i) total += LevelBytes(i);
        return total <= storage.size() - dataOffset;
    }
};

} // namespace Fire2D::IO
