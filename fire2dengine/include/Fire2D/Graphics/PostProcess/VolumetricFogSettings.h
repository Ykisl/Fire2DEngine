#pragma once

#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Math/Vec3.h"

namespace Fire2D::Graphics {

// Параметры объёмного тумана (Graphics::VolumetricFog; как Unity HDRP Fog +
// Volumetric Fog). Плотность - коэффициент ослабления, 1/м: свет теряет
// долю 1 - exp(-density * путь). Слой у земли: density на baseHeight и ниже,
// выше спадает в e раз каждые heightFalloff метров; верх слоя волнистый
// (heightNoise), внутри - клубы шума, их несёт ветер.
struct VolumetricFogSettings {
    Color      albedo           = Color::White();   // цвет рассеяния (author sRGB)
    float      density          = 0.12f;            // у земли, 1/м
    float      globalDensity    = 0.004f;           // тонкая дымка на любой высоте, 1/м
    float      baseHeight       = 0.0f;             // уровень земли, м
    float      heightFalloff    = 1.5f;             // толщина слоя, м
    float      heightNoise      = 1.2f;             // волны верха слоя, м
    float      noiseScale       = 0.25f;            // 1/м: обратный размер клубов
    float      noiseIntensity   = 0.85f;            // 0 - ровный слой, 1 - рваные клубы
    Math::Vec3 wind             = { 0.35f, 0.05f, -0.5f };   // м/с
    float      anisotropy       = 0.55f;            // Хеньи-Гринстейн g: > 0 - ярче навстречу свету
    float      lightIntensity   = 1.0f;             // множитель света источников в тумане
    float      ambientIntensity = 1.0f;             // рассеяние ambient сцены (renderSettings)
    float      sceneScatter     = 0.35f;            // ореол ярких мест в тумане (неон, окна) * (1 - пропускание)
    float      sceneScatterThreshold = 1.0f;       // яркость (linear), с которой место светится в тумане
    float      sceneScatterSpread    = 0.85f;      // 0..1: ширина ореола (как BloomSettings::scatter)
    float      maxDistance      = 300.0f;           // дальше луч не идёт (небо), м
    int        steps            = 48;               // выборок на луч
    float      resolutionScale  = 0.5f;             // доля разрешения кадра для марша
};

} // namespace Fire2D::Graphics
