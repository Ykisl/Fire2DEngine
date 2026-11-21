#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/PostProcess/BloomRenderer.h"
#include "Fire2D/Graphics/PostProcess/PostEffect.h"

#include <memory>

namespace Fire2D::Graphics {

class Material;

// Объёмный туман (Unity HDRP Volumetric Fog, Frostbite): эффект пост-обработки
// экранной камеры, параметры - override VolumetricFog её объёмов (VolumeStack).
// Application держит один и ставит его первым в цепочку стека, когда туман
// включён (RenderPipeline форсирует глубину кадра - она нужна маршу):
//
//   auto& fog = profile->Add<Graphics::VolumetricFog>();
//   fog.enabled.Override(true);
//   fog.density.Override(0.15f);
//
// Проходы:
//   1. марш - на resolutionScale разрешения: луч от камеры до глубины сцены
//      (небо - до maxDistance), выборки чаще у камеры, начало луча сдвинуто
//      шумом по пикселю; в каждой точке - плотность (слой + клубы + ветер) и
//      свет: ambient сцены + все источники кадра (GetLight: конусы прожекторов,
//      огни, тени солнца) с фазой Хеньи-Гринстейна. Интегрирование - как у
//      Frostbite (рассеяние внутри шага с учётом ослабления). Результат -
//      RGBA16F: rgb - рассеянный свет, a - пропускание;
//   2. ореол - места ярче sceneScatterThreshold (неон, окна) цепочкой bloom
//      (порог, уменьшения, сборка с разбросом sceneScatterSpread): туман светится
//      вокруг них широко и мягко (sceneScatter), тёмное и среднее не размывается;
//   3. сборка - повышение разрешения с учётом глубины (16 соседей, вес по
//      близости глубины - без ореолов на краях предметов): кадр * пропускание
//      + рассеяние + свечение * (1 - пропускание).
// Свет - LightConstants главной камеры (до 16 источников), тени - карта теней
// кадра. Без рисования в float-цели (ColorRenderableFloat) - кадр как есть.
class FIRE2D_EXPORT VolumetricFogRenderer : public PostEffect {
public:
    VolumetricFogRenderer();
    ~VolumetricFogRenderer() override;

    // Включён и override VolumetricFog объёмов активен.
    bool IsActive(const VolumeStack& volumes) const override;
    void Render(PostProcessContext& ctx) override;

    // Освободить RT и материалы (до уничтожения устройства).
    void Invalidate();

private:
    std::shared_ptr<Material> m_March, m_Composite;
    BloomRenderer             m_Glow;   // ореол ярких мест: порог + цепочка уменьшений/сборки
};

} // namespace Fire2D::Graphics
