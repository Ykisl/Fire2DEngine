#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace Fire2D::Graphics {

class Texture;

// Результат синхронного CPU-readback'а GPU-цвета (RenderTexture::ReadPixels /
// Application::CaptureBackbuffer). Пиксели - RGBA8, **top-down** (row 0 = TOP,
// engine-convention, PNG-natural). Для 8-битного color RT байты готовы к
// IO::EncodePng без доп. обработки. Аналог Unity: RGBA8-буфер от
// Texture2D.GetPixels, нормализованный по ориентации.
struct FIRE2D_EXPORT PixelReadback {
    uint32_t             width  = 0;
    uint32_t             height = 0;
    std::vector<uint8_t> pixels;        // width*height*4, RGBA8, top-down
    bool                 ok = false;

    // Перезалить буфер как обычную sampling-текстуру (напр. «заморозить» кадр,
    // показать снимок в UI). Возвращает null если !ok или нет активного device.
    std::shared_ptr<Texture> ToTexture() const;
};

} // namespace Fire2D::Graphics
