#pragma once

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Заголовок .fico (Fire2D Icon) - плотный рантайм-блоб для window-иконки
// (glfwSetWindowIcon). После заголовка идёт IconImageEntry[count], затем
// конкатенированные top-down RGBA8 пиксель-блобы (адресуются по dataOffset
// от начала .fico). НЕ путать с платформенными .ico/.icns - те пёкутся
// отдельно для exe-файла / app-бандла.
struct IconHeader {
    char     magic[4];   // 'F2DI'
    uint16_t version;    // == kIconBinaryVersion
    uint16_t count;      // число размеров (напр. 16/32/48)
    uint32_t reserved;
};
static_assert(sizeof(IconHeader) == 12, "IconHeader layout");

#pragma pack(pop)

inline constexpr char     kIconBinaryMagic[4] = { 'F', '2', 'D', 'I' };
inline constexpr uint16_t kIconBinaryVersion  = 1;

} // namespace Fire2D::IO
