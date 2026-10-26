#pragma once

// Centralized PNG encoder - парный к PngDecode.h. Кодирует RGBA8 (или
// N-канальный) top-down буфер в PNG-байты (in-memory). Invariant как у
// декодера: вход в **engine top-down convention** (row 0 = TOP), stb пишет
// row 0 первой строкой PNG (PNG-natural), поэтому никакого flip'а не нужно.
//
// Header умышленно НЕ include'ит "stb_image_write.h": его
// STB_IMAGE_WRITE_IMPLEMENTATION разворачивается ровно в одном TU
// (src/ThirdParty/stb_image_write.cpp), как у stb_image. Forward-declare'им
// только нужную функцию. Любой TU, зовущий EncodePng, линкуется с этим
// символом через engine-библиотеку.
//
// thread-safe: НЕ трогаем global stbi_flip_vertically_on_write.

#include <cstddef>
#include <cstdint>
#include <vector>

// stb_image_write forward declaration (см. stb_image_write.h).
extern "C" {
    typedef void fire2d_stbi_write_func(void* context, void* data, int size);
    int stbi_write_png_to_func(fire2d_stbi_write_func* func, void* context,
                               int w, int h, int comp, const void* data,
                               int stride_in_bytes);
}

namespace Fire2D::IO {

// Кодирует top-down пиксель-буфер в PNG. channels: 4=RGBA, 3=RGB, 1=grey.
// Возвращает PNG-байты; пустой vector при ошибке/невалидных аргументах.
inline std::vector<uint8_t> EncodePng(const void* pixels, uint32_t width,
                                      uint32_t height, uint32_t channels = 4) noexcept {
    std::vector<uint8_t> out;
    if (!pixels || width == 0 || height == 0 || channels == 0 || channels > 4)
        return out;
    // Не-capturing лямбда → конвертируется в function pointer нужной сигнатуры.
    auto append = [](void* ctx, void* data, int size) {
        auto* v = static_cast<std::vector<uint8_t>*>(ctx);
        const auto* p = static_cast<const uint8_t*>(data);
        v->insert(v->end(), p, p + size);
    };
    const int stride = static_cast<int>(width) * static_cast<int>(channels);
    stbi_write_png_to_func(append, &out, static_cast<int>(width),
                           static_cast<int>(height), static_cast<int>(channels),
                           pixels, stride);
    return out;
}

} // namespace Fire2D::IO
