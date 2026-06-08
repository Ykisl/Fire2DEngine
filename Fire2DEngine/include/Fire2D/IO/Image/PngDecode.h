#pragma once

// Centralized PNG/JPG/TGA/BMP decoder — единственный legal путь декодить
// raster image в Fire2D (как в runtime, так и в asset-tools). Invariant:
// возвращаемый RGBA8 буфер в **image-natural top-down convention**
// (row 0 = TOP of image, как мы видим PNG глазами).
//
// Convention движка: ВСЁ engine-space pixel data (decode result, .texture
// blobs, procedural buffers, font glyph atlases) — top-down. RHI слой
// (`GLES3Device::CreateTexture` и future Vulkan/D3D/Metal) сам адаптирует
// под native UV-convention своего API:
//   - OpenGL/GLES: flip rows на upload (GL native = bottom-up).
//   - Vulkan/D3D/Metal: upload as-is (native = top-down) + negative
//     viewport Y / projection Y flip для quad-space Y-up.
//
// Польза этой конвенции:
//   - Тулзы и runtime говорят на одном языке (раньше Atlasc bypass'ил
//     flip и атлас выходил перевёрнутый).
//   - Procedural-pixels пишутся "как читаются" — row 0 это верх.
//   - В будущем Vulkan/D3D backend не делает per-texture flip (по умолч.
//     их native convention уже совпадает с нашей).
//
// thread-safe: НЕ использует global stbi_set_flip_vertically_on_load.
//
// Header умышленно НЕ includ'ит "stb_image.h" — stb_image.h имеет
// STB_IMAGE_IMPLEMENTATION block ВНЕ include-guard'а, поэтому два include'а
// в одном TU с STB_IMAGE_IMPLEMENTATION ломают сборку. Forward-declare'им
// что нужно. Каждый TU, который зовёт DecodePng, должен иметь линковую
// resolution stbi-символов (через stb_image.cpp в engine, либо через
// STB_IMAGE_IMPLEMENTATION в .cpp tool'а).

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

// stb_image forward declarations (см. stb_image.h).
extern "C" {
    unsigned char* stbi_load_from_memory(unsigned char const* buffer, int len,
                                          int* x, int* y, int* channels_in_file,
                                          int desired_channels);
    void           stbi_image_free(void* retval_from_stbi_load);
    const char*    stbi_failure_reason(void);
}

namespace Fire2D::IO {

struct DecodedImage {
    uint32_t              width    = 0;
    uint32_t              height   = 0;
    std::vector<uint8_t>  rgba;     // row 0 = TOP of image (image-natural top-down)
    const char*           error    = nullptr;  // stbi_failure_reason() при ошибке

    bool ok() const noexcept { return !rgba.empty(); }
};

// Декодит PNG/JPG/TGA/BMP в RGBA8 top-down (image-natural). НЕ делает flip.
// stbi по умолчанию выдаёт top-down — pass-through copy в std::vector.
inline DecodedImage DecodePng(const void* bytes, std::size_t size) noexcept {
    DecodedImage out;
    int w = 0, h = 0, channels = 0;
    unsigned char* raw = stbi_load_from_memory(
        reinterpret_cast<const unsigned char*>(bytes),
        static_cast<int>(size),
        &w, &h, &channels, /*desired*/ 4);
    if (!raw) {
        out.error = stbi_failure_reason();
        return out;
    }
    out.width  = static_cast<uint32_t>(w);
    out.height = static_cast<uint32_t>(h);
    const std::size_t bytesCount = static_cast<std::size_t>(w) * h * 4;
    out.rgba.assign(raw, raw + bytesCount);
    stbi_image_free(raw);
    return out;
}

// In-place flip pixel rows вертикально. Helper для редких случаев когда
// procedural-pixels сгенерированы bottom-up и нужно привести к engine
// top-down convention. Большинство процедурного кода уже пишет top-down
// (естественный цикл `for y in 0..h` соответствует "сверху вниз").
inline void FlipPixelsY(uint8_t* pixels, uint32_t w, uint32_t h, uint32_t channels) noexcept {
    if (!pixels || h < 2) return;
    const std::size_t rowBytes = static_cast<std::size_t>(w) * channels;
    std::vector<uint8_t> tmp(rowBytes);
    for (uint32_t y = 0; y < h / 2; ++y) {
        const uint32_t other = h - 1 - y;
        std::memcpy(tmp.data(),                pixels + y * rowBytes,     rowBytes);
        std::memcpy(pixels + y * rowBytes,     pixels + other * rowBytes, rowBytes);
        std::memcpy(pixels + other * rowBytes, tmp.data(),                rowBytes);
    }
}

} // namespace Fire2D::IO
