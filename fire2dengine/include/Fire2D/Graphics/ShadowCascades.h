#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/LightConstants.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Math/Vec3.h"
#include "Fire2D/RHI/Viewport.h"

#include <cstdint>
#include <span>

namespace Fire2D::Graphics {

class BaseCamera;

// Параметры каскадов карты теней (Scene::renderSettings.shadow*).
struct ShadowCascadeSettings {
    float    shadowDistance = 50.0f;   // от камеры, мировые единицы
    int      cascadeCount   = 4;       // 1, 2, 4 (прочее - к ближайшему меньшему)
    uint32_t resolution     = 2048;    // сторона карты одного каскада, px
    // Дальние границы каскадов 0..count-2 - доли shadowDistance (последний -
    // до shadowDistance).
    float    splits[kMaxShadowCascades - 1] = { 0.067f, 0.2f, 0.467f };
};

// Каскад: ортокамера света над сферой среза пирамиды камеры.
struct ShadowCascade {
    Math::Vec3 center;          // центр сферы, привязан к сетке текселей света
    float      halfSize  = 0;   // половина стороны ортокамеры (мировые единицы)
    float      selectRadius = 0;   // радиус выбора каскада в шейдере: точки среза
                                   // + запас под фильтр PCF внутри своей плитки
    float      texelSize = 0;   // мировых единиц на тексель карты
    float      nearDistance = 0, farDistance = 0;   // срез по взгляду камеры
};

// Сферы каскадов камеры: срезы её пирамиды видимости [near, shadowDistance].
// Сфера среза не зависит от ПОВОРОТА камеры - тени не дрожат при её вращении;
// центр сдвигается только на целые тексели света - не дрожат при движении.
// Сфера с запасом: точки среза и выборки фильтра 3x3 остаются внутри плитки.
// Возвращает число каскадов (1, 2 или 4).
FIRE2D_EXPORT int ComputeShadowCascades(const BaseCamera& camera,
                                        const Math::Quat& lightRotation,
                                        const ShadowCascadeSettings& settings,
                                        std::span<ShadowCascade, kMaxShadowCascades> out);

// Раскладка каскадов в атласе: 1 - одна плитка, 2 - 2x1, 4 - 2x2.
struct ShadowAtlasLayout {
    uint32_t columns = 1, rows = 1;
    uint32_t tile    = 0;    // сторона плитки, px
    uint32_t Width()  const { return columns * tile; }
    uint32_t Height() const { return rows * tile; }
    // Вьюпорт плитки каскада (пиксели атласа, от левого нижнего угла - как RHI).
    RHI::Viewport TileViewport(int cascade) const;
    // Клип камеры света (её ViewProjection) -> атлас: xy = uv плитки снизу
    // вверх, z = глубина [0,1]. clipZeroToOne - NDC-конвенция глубины бэкенда.
    Math::Mat4 ClipToAtlas(int cascade, bool clipZeroToOne) const;
};

FIRE2D_EXPORT ShadowAtlasLayout MakeShadowAtlasLayout(int cascadeCount, uint32_t tileResolution);

} // namespace Fire2D::Graphics
