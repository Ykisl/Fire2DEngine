#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace Fire2D::IO {

// Mount-источник для VFS. Сейчас единственная реализация — FresMount,
// но интерфейс готов под будущие (DirMount для dev-overlay, RemoteMount
// для downloadable assets и т.п.).
class FIRE2D_EXPORT IMount {
public:
    virtual ~IMount() = default;

    // Прочитать ассет по логическому пути ("Sprites/Player.png" — без
    // "fres://" префикса; парсинг URL делает FileSystem). Возвращает
    // false если path не найден или CRC проверка не прошла.
    // out заполняется RAW (decompressed) байтами.
    virtual bool ReadAsset(std::string_view path, std::vector<uint8_t>& out) = 0;

    virtual bool Exists(std::string_view path) const = 0;
};

} // namespace Fire2D::IO
