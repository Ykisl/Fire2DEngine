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
// ColorAdjustments, Tonemapping (Unity URP / HDRP). Как в URP: цветокоррекция и
// тонмаппер запекаются в LUT (ColorGradingLutRenderer, свой шейдер), финальный
// проход FinalPost только применяет: экспозиция -> + bloom * tint -> LUT (цветовой
// фильтр -> контраст -> насыщенность -> тонмаппер) -> sRGB.

// Что-то из обработки включено (иначе вывод кадра - копия).
FIRE2D_EXPORT bool IsFinalGradingActive(const VolumeStack& volumes);
// Нужна LUT: ColorAdjustments или Tonemapping не по умолчанию.
FIRE2D_EXPORT bool IsColorGradingActive(const VolumeStack& volumes);

// CPU-эталон - та же математика, что ColorGradingLut + FinalPost (без огрубления
// таблицы): тесты сверяют с ним пиксели, игра может показать превью настройки.
// Вход и выход - линейный цвет (до sRGB).
FIRE2D_EXPORT Math::Vec3 Tonemap(TonemappingMode mode, Math::Vec3 linear);
FIRE2D_EXPORT Math::Vec3 GradeColor(const VolumeStack& volumes, Math::Vec3 linearScene,
                                    Math::Vec3 bloom = { 0.0f, 0.0f, 0.0f });

// Обработка -> материал финального прохода (BuiltinShaders::FinalPost): keyword'ы
// _COLOR_GRADING (экспозиция + LUT) и _BLOOM с их параметрами. volumes == nullptr -
// оба выключены (копия). bloom - ореол (BloomRenderer), lut - таблица
// (ColorGradingLutRenderer); null - соответствующая часть выключена.
FIRE2D_EXPORT void ApplyFinalGrading(Material& finalPost, const VolumeStack* volumes,
                                     const std::shared_ptr<Texture>& bloom,
                                     const std::shared_ptr<Texture>& lut);

} // namespace Fire2D::Graphics
