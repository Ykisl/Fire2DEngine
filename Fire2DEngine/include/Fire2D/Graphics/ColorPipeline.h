#pragma once

#include "Fire2D/Graphics/Color.h"

#include <atomic>

namespace Fire2D::Graphics {

// Глобальный переключатель linear color-пайплайна. Default OFF = текущее
// gamma/sRGB-space композитинг (поведение байт-в-байт как было).
//
// Когда ON, ОДИН этот флаг гейтит все три ноги (включать только как единое
// целое, иначе цвет ломается видимо):
//   (a) color-текстуры с флагом IO::TextureFlags::SRgb грузятся как
//       RGBA8_SRGB (GPU линеаризует на сэмпле);
//   (b) author-цвета (vertex color, uniform tint, camera backgroundColor) линеаризуются
//       на CPU-границе записи в GPU через Fire2D::SrgbToLinear;
//   (c) present-pass sRGB-кодирует финальный backbuffer (OETF в шейдере на
//       GLES3/WebGL2; см. IRenderDevice::BackbufferIsSrgbEncoded()).
//
// Header-only: static-состояние в function-local static (одна копия на все
// TU по правилу inline-функций) - не требует .cpp и правок CMake.
class ColorPipeline {
public:
    // atomic: DecodeFromMemory читает это с worker-thread'а async-preload'а,
    // а SetLinearEnabled может вызываться с main-thread'а в runtime - иначе
    // data race (UB/TSan). relaxed достаточно: флаг ни от чего не зависит,
    // worst-case worker увидит stale-значение на одну текстуру.
    static bool LinearEnabled()           { return State().load(std::memory_order_relaxed); }
    static void SetLinearEnabled(bool on) { State().store(on, std::memory_order_relaxed); }

    // Конвертит author-цвет (sRGB-valued) в render-space НА ГРАНИЦЕ записи в
    // GPU: linear при включённом пайплайне, иначе без изменений. Alpha не
    // трогается. Вызывать РОВНО в точке записи цвета в вершину/uniform - ОДИН
    // раз на цвет (НЕ в источниках выше по потоку: SpriteRenderer/particles/
    // tilemap/scene все стекаются в SpriteBatch::Draw, который и есть граница).
    static Color ToRender(const Color& c) {
        return LinearEnabled() ? SrgbToLinear(c) : c;
    }

private:
    static std::atomic<bool>& State() { static std::atomic<bool> s{ false }; return s; }
};

} // namespace Fire2D::Graphics
