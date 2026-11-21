#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/TonemappingMode.h"
#include "Fire2D/Math/Vec3.h"

#include <memory>

namespace Fire2D::Graphics {

class Material;
class Texture;
class VolumeStack;

// Финальная обработка кадра экранной камеры - override'ы её объёмов: Bloom,
// ColorAdjustments, Tonemapping (Unity URP / HDRP). Одним проходом вывода кадра:
// экспозиция -> + bloom * tint -> цветовой фильтр -> контраст -> насыщенность
// -> тонмаппер -> sRGB.

// Что-то из обработки включено (иначе вывод кадра - копия).
FIRE2D_EXPORT bool IsFinalGradingActive(const VolumeStack& volumes);

// CPU-эталон - та же математика, что в шейдере вывода (LinearPresent): тесты
// сверяют с ним пиксели, игра может показать превью настройки. Вход и выход -
// линейный цвет (до sRGB).
FIRE2D_EXPORT Math::Vec3 Tonemap(TonemappingMode mode, Math::Vec3 linear);
FIRE2D_EXPORT Math::Vec3 GradeColor(const VolumeStack& volumes, Math::Vec3 linearScene,
                                    Math::Vec3 bloom = { 0.0f, 0.0f, 0.0f });

// Параметры обработки -> материал вывода кадра (BuiltinShaders::LinearPresent).
// volumes == nullptr или ничего не включено - проход остаётся копией бит в бит.
// bloom - текстура ореола (BloomRenderer) или null.
FIRE2D_EXPORT void ApplyFinalGrading(Material& presentMaterial, const VolumeStack* volumes,
                                     const std::shared_ptr<Texture>& bloom);

} // namespace Fire2D::Graphics
