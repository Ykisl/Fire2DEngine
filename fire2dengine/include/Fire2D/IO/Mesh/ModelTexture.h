#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Fire2D::IO {

// Текстура материала модели: встроенная картинка (bytes - PNG/JPG как есть,
// path - метка для логов) или ссылка на соседний ассет (bytes пусто, path -
// путь от папки модели с расширением исходника: "../Textures/Ship.png").
struct ModelTexture {
    std::string          path;
    std::vector<uint8_t> bytes;

    bool IsEmbedded() const { return !bytes.empty(); }
};

} // namespace Fire2D::IO
