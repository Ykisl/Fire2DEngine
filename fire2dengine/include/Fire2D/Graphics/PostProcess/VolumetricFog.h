#pragma once

#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/Volume/VolumeComponent.h"
#include "Fire2D/Math/Vec3.h"

namespace Fire2D::Graphics {

// Объёмный туман - override объёма (Unity HDRP Fog + Volumetric Fog): рисует
// экранная камера (VolumetricFogRenderer) первым эффектом пост-обработки,
// HDR-кадр до bloom. enabled false (дефолт) - тумана нет.
//
// Плотность - коэффициент ослабления, 1/м: свет теряет долю 1 - exp(-density *
// путь). Слой у земли: density на baseHeight и ниже, выше спадает в e раз
// каждые heightFalloff метров; верх слоя волнистый (heightNoise), внутри -
// клубы шума, их несёт ветер.
class VolumetricFog final : public VolumeComponent {
public:
    VolumeParameter<bool>       enabled          { this, false };
    VolumeParameter<Color>      albedo           { this, Color::White() };   // цвет рассеяния (author sRGB)
    VolumeParameter<float>      density          { this, 0.12f };            // у земли, 1/м
    VolumeParameter<float>      globalDensity    { this, 0.004f };           // тонкая дымка на любой высоте, 1/м
    VolumeParameter<float>      baseHeight       { this, 0.0f };             // уровень земли, м
    VolumeParameter<float>      heightFalloff    { this, 1.5f };             // толщина слоя, м
    VolumeParameter<float>      heightNoise      { this, 1.2f };             // волны верха слоя, м
    VolumeParameter<float>      noiseScale       { this, 0.25f };            // 1/м: обратный размер клубов
    VolumeParameter<float>      noiseIntensity   { this, 0.85f };            // 0 - ровный слой, 1 - рваные клубы
    VolumeParameter<Math::Vec3> wind             { this, Math::Vec3{ 0.35f, 0.05f, -0.5f } };   // м/с
    VolumeParameter<float>      anisotropy       { this, 0.55f };            // Хеньи-Гринстейн g: > 0 - ярче навстречу свету
    VolumeParameter<float>      lightIntensity   { this, 1.0f };             // множитель света источников в тумане
    VolumeParameter<float>      ambientIntensity { this, 1.0f };             // рассеяние ambient сцены (renderSettings)
    VolumeParameter<float>      sceneScatter     { this, 0.35f };            // ореол ярких мест (неон, окна) * (1 - пропускание)
    VolumeParameter<float>      sceneScatterThreshold { this, 1.0f };        // яркость (linear), с которой место светится в тумане
    VolumeParameter<float>      sceneScatterSpread    { this, 0.85f };       // 0..1: ширина ореола (как Bloom::scatter)
    VolumeParameter<float>      maxDistance      { this, 300.0f };           // дальше луч не идёт (небо), м
    VolumeParameter<int>        steps            { this, 48 };               // выборок на луч
    VolumeParameter<float>      resolutionScale  { this, 0.5f };             // доля разрешения кадра для марша

    bool IsActive() const { return enabled.value && (density.value > 0.0f || globalDensity.value > 0.0f); }
};

} // namespace Fire2D::Graphics
