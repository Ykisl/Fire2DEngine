#pragma once

#include "Fire2D/IO/Texture/Layout/TextureFlags.h"
#include "Fire2D/IO/Texture/Layout/TextureHeader.h"
#include "Fire2D/IO/Texture/TextureData.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

// Запечённый текстурный ассет (.ftex) <-> IO::TextureData. Единственное место,
// которое знает раскладку файла: движок читает, тулы-импортёры (Fire2DTexc,
// Fire2DAtlasc, Fire2DSpritec) пишут. Только заголовки - тулы без движка.
//
//   std::vector<uint8_t> bytes = ...;                       // файл целиком
//   IO::TextureData data;
//   if (!IO::ReadTextureData(std::move(bytes), data, &error)) ...   // без копии уровней
//   std::vector<uint8_t> file = IO::WriteTextureData(data);
//
// Раскладка: TextureHeader (28 байт, Layout/) + уровни подряд, mip 0 первым.
// Версия 2 - BC7 / BC6H / RGBA16F; версия 1 читается как есть.

namespace Fire2D::IO {

inline constexpr char     kTextureBinaryMagic[4] = { 'F', '2', 'D', 'T' };
inline constexpr uint16_t kTextureBinaryVersion  = 2;

// Байты начинаются с магии запечённой текстуры.
inline bool IsSerializedTexture(const void* data, std::size_t size) {
    return data && size >= sizeof(TextureHeader) && std::memcmp(data, kTextureBinaryMagic, 4) == 0;
}

namespace detail {

// Заголовок -> поля TextureData (без уровней); проверка формата и размеров.
inline bool ReadTextureHeader(const void* data, std::size_t size, TextureData& out, std::string* error) {
    auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    if (!IsSerializedTexture(data, size)) return fail("not a cooked texture (no F2DT header)");
    TextureHeader h;
    std::memcpy(&h, data, sizeof(h));
    if (h.version == 0 || h.version > kTextureBinaryVersion)
        return fail("texture version is newer than the engine - re-cook the asset or update the engine");
    if (!IsKnownTextureFormat(h.format)) return fail("unknown texture format (cooked by a newer engine?)");
    if (sizeof(h) + std::size_t(h.dataSize) > size) return fail("texture data is truncated");
    const auto has = [&](TextureFlags f) { return (h.flags & static_cast<uint16_t>(f)) != 0; };
    out = TextureData{};
    out.width         = h.width;
    out.height        = h.height;
    out.format        = h.format;
    out.mipCount      = h.mipCount;
    out.srgb          = has(TextureFlags::SRgb);
    out.premultiplied = has(TextureFlags::PremulAlpha);
    out.rowsBottomUp  = has(TextureFlags::RowsBottomUp);
    out.filter        = ExtractFilter(h.flags);
    // Уровней не больше полной цепочки, и все умещаются в dataSize.
    if (h.width == 0 || h.height == 0 || h.mipCount == 0 || h.mipCount > out.MaxMipCount())
        return fail("texture header is inconsistent (size / mip count)");
    uint64_t total = 0;
    for (uint32_t i = 0; i < out.mipCount; ++i) total += out.LevelBytes(i);
    if (total > h.dataSize) return fail("texture header is inconsistent (data size)");
    return true;
}

} // namespace detail

// Чтение с копией уровней (байты остаются у вызывающего).
inline bool ReadTextureData(const void* data, std::size_t size, TextureData& out, std::string* error = nullptr) {
    if (!detail::ReadTextureHeader(data, size, out, error)) return false;
    const auto* levels = static_cast<const uint8_t*>(data) + sizeof(TextureHeader);
    std::size_t total = 0;
    for (uint32_t i = 0; i < out.mipCount; ++i) total += out.LevelBytes(i);
    out.storage.assign(levels, levels + total);
    out.dataOffset = 0;
    if (!out.IsValid()) {
        if (error) *error = "texture levels do not match the header";
        return false;
    }
    return true;
}

// Чтение с передачей буфера файла: уровни остаются на месте (без копии).
inline bool ReadTextureData(std::vector<uint8_t>&& bytes, TextureData& out, std::string* error = nullptr) {
    if (!detail::ReadTextureHeader(bytes.data(), bytes.size(), out, error)) return false;
    out.storage    = std::move(bytes);
    out.dataOffset = sizeof(TextureHeader);
    if (!out.IsValid()) {
        if (error) *error = "texture levels do not match the header";
        return false;
    }
    return true;
}

// Запись (данные IsValid); пустой вектор - данные битые.
inline std::vector<uint8_t> WriteTextureData(const TextureData& data) {
    if (!data.IsValid()) return {};
    uint64_t total = 0;
    for (uint32_t i = 0; i < data.mipCount; ++i) total += data.LevelBytes(i);
    TextureHeader h{};
    std::memcpy(h.magic, kTextureBinaryMagic, 4);
    h.version  = kTextureBinaryVersion;
    h.flags    = EncodeFilter(data.filter);
    if (data.srgb)          h.flags |= static_cast<uint16_t>(TextureFlags::SRgb);
    if (data.premultiplied) h.flags |= static_cast<uint16_t>(TextureFlags::PremulAlpha);
    if (data.rowsBottomUp)  h.flags |= static_cast<uint16_t>(TextureFlags::RowsBottomUp);
    h.width    = data.width;
    h.height   = data.height;
    h.format   = data.format;
    h.mipCount = static_cast<uint16_t>(data.mipCount);
    h.dataSize = static_cast<uint32_t>(total);
    std::vector<uint8_t> out(sizeof(h) + total);
    std::memcpy(out.data(), &h, sizeof(h));
    std::memcpy(out.data() + sizeof(h), data.storage.data() + data.dataOffset, total);
    return out;
}

} // namespace Fire2D::IO
