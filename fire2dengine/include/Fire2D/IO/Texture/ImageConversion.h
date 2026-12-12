#pragma once

#include "Fire2D/IO/Image/PngDecode.h"
#include "Fire2D/IO/Texture/Codec/Radiance.h"
#include "Fire2D/IO/Texture/TextureData.h"
#include "Fire2D/IO/Texture/TextureSerialization.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Картинка (PNG / JPG / TGA / BMP / GIF через stb_image) -> IO::TextureData: RGBA8,
// один уровень, строки сверху вниз (Unity ImageConversion.LoadImage). Для разработки
// (сырые картинки с диска, папка-оверлей), вшитых в модель картинок и скачанных во
// время игры. Запечённые ассеты - IO::ReadTextureData; оба случая сразу -
// ReadTextureOrImage. Нужна реализация stb_image в программе (у движка есть).

namespace Fire2D::IO {

// srgb - пометить цвет как sRGB (картинка-цвет под linear-пайплайном).
inline bool DecodeImage(const void* bytes, std::size_t size, TextureData& out,
                        std::string* error = nullptr, bool srgb = false) {
    if (IsRadiance(bytes,size)) return DecodeRadiance(bytes,size,out,error);
    DecodedImage img = DecodePng(bytes, size);
    if (!img.ok()) {
        if (error) *error = std::string("cannot decode image: ") + (img.error ? img.error : "unknown format");
        return false;
    }
    out = TextureData{};
    out.width    = img.width;
    out.height   = img.height;
    out.format   = TextureFormat::RGBA8;
    out.srgb     = srgb;
    out.storage  = std::move(img.rgba);
    out.mipCount = 1;
    return true;
}

// Байты из ассетов: запечённая текстура или картинка (по магии).
inline bool ReadTextureOrImage(std::vector<uint8_t>&& bytes, TextureData& out, std::string* error = nullptr) {
    if (IsSerializedTexture(bytes.data(), bytes.size())) return ReadTextureData(std::move(bytes), out, error);
    return DecodeImage(bytes.data(), bytes.size(), out, error);
}

inline bool ReadTextureOrImage(const void* data, std::size_t size, TextureData& out, std::string* error = nullptr) {
    if (IsSerializedTexture(data, size)) return ReadTextureData(data, size, out, error);
    return DecodeImage(data, size, out, error);
}

} // namespace Fire2D::IO
