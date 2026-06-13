#pragma once

namespace Fire2D::Graphics {

// Глобальный переключатель linear color-пайплайна. Default OFF = текущее
// gamma/sRGB-space композитинг (поведение байт-в-байт как было).
//
// Когда ON, ОДИН этот флаг гейтит все три ноги (включать только как единое
// целое, иначе цвет ломается видимо):
//   (a) color-текстуры с флагом IO::TextureFlags::SRgb грузятся как
//       RGBA8_SRGB (GPU линеаризует на сэмпле);
//   (b) author-цвета (vertex color, uniform tint, clearColor) линеаризуются
//       на CPU-границе записи в GPU через Fire2D::SrgbToLinear;
//   (c) present-pass sRGB-кодирует финальный backbuffer (OETF в шейдере на
//       GLES3/WebGL2; см. IRenderDevice::BackbufferIsSrgbEncoded()).
//
// Header-only: static-состояние в function-local static (одна копия на все
// TU по правилу inline-функций) - не требует .cpp и правок CMake.
class ColorPipeline {
public:
    static bool LinearEnabled()          { return State(); }
    static void SetLinearEnabled(bool on) { State() = on; }

private:
    static bool& State() { static bool s = false; return s; }
};

} // namespace Fire2D::Graphics
