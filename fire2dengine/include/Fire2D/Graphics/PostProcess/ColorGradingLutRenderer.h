#pragma once

#include "Fire2D/Fire2DExport.h"

#include <array>
#include <cstdint>
#include <memory>

namespace Fire2D::Graphics {

class Material;
class RenderTexture;
class Texture;
class VolumeStack;

// LUT цветокоррекции кадра (Unity URP LutBuilderHdr): override'ы объёмов
// ColorAdjustments (цветовой фильтр, контраст, насыщенность) и Tonemapping
// запекаются встроенным шейдером ColorGradingLut в таблицу kSize^3 (2D-полоса
// kSize*kSize x kSize, вход - LogC); FinalPost берёт цвет из неё одной выборкой.
// Таблица перерисовывается только при смене настроек (32 тысячи пикселей).
// RGBA16F (тонмаппер None оставляет яркость > 1); без float-целей - RGBA8_SRGB
// (выход обрезается до 1, точность - перцептивная).
class FIRE2D_EXPORT ColorGradingLutRenderer {
public:
    static constexpr uint32_t kSize = 32;

    ColorGradingLutRenderer();
    ~ColorGradingLutRenderer();
    ColorGradingLutRenderer(const ColorGradingLutRenderer&)            = delete;
    ColorGradingLutRenderer& operator=(const ColorGradingLutRenderer&) = delete;

    // LUT для override'ов стека. null - цветокоррекция выключена (IsColorGradingActive)
    // или нет устройства.
    std::shared_ptr<Texture> Render(const VolumeStack& volumes);

    void Invalidate();   // отпустить таблицу (смена/потеря устройства)

private:
    std::shared_ptr<RenderTexture> m_Lut;
    std::shared_ptr<Material>      m_Material;
    std::array<float, 6>           m_Key{};   // настройки, по которым запечена таблица
    bool                           m_Valid = false;
};

} // namespace Fire2D::Graphics
