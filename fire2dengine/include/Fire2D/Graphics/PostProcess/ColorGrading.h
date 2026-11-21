#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/PostProcess/CameraPostProcessing.h"
#include "Fire2D/Math/Vec3.h"

#include <memory>

namespace Fire2D::Graphics {

class Material;
class Texture;

// CPU-эталон финальной обработки кадра - та же математика, что в шейдере
// вывода (LinearPresent): тесты сверяют с ним пиксели, игра может показать
// превью настройки. Вход и выход - линейный цвет (до sRGB).
FIRE2D_EXPORT Math::Vec3 Tonemap(TonemappingMode mode, Math::Vec3 linear);
FIRE2D_EXPORT Math::Vec3 GradeColor(const CameraPostProcessing& settings, Math::Vec3 linearScene,
                                    Math::Vec3 bloom = { 0.0f, 0.0f, 0.0f });

// Параметры обработки -> материал вывода кадра (BuiltinShaders::LinearPresent).
// settings == nullptr или ничего не включено - проход остаётся копией бит в бит.
// bloom - текстура ореола (BloomRenderer) или null.
FIRE2D_EXPORT void ApplyFinalGrading(Material& presentMaterial, const CameraPostProcessing* settings,
                                     const std::shared_ptr<Texture>& bloom);

} // namespace Fire2D::Graphics
