#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>
#include <memory>

namespace Fire2D { class Scene; }
namespace Fire2D::Graphics { class BaseCamera; class RenderTexture; }

namespace Fire2D::Render {

// Карта теней кадра (Unity shadow map pass): до камер кадра рисует отбрасывающие
// рендереры сцены в атлас каскадов направленного света и отдаёт результат
// шейдерам - глобальная текстура _ShadowMap (Graphics/ShadowMap.h) + тени в
// LightConstants (Scene::Render через ShadowFrameData).
//
// Свет - первый включённый Directional с shadows != None; каскады - вокруг
// camera (главной камеры кадра) по Scene::renderSettings.shadow*. Нет такого
// света / камеры - _ShadowMap = пустая карта, теней нет.
// Владеет атласом (переживает кадры; пересоздаётся при смене размера).
class FIRE2D_EXPORT ShadowPass {
public:
    ShadowPass();
    ~ShadowPass();
    ShadowPass(const ShadowPass&)            = delete;
    ShadowPass& operator=(const ShadowPass&) = delete;

    // viewW/viewH - вьюпорт, в который камера нарисует кадр (aspect каскадов).
    void Render(Scene& scene, Graphics::BaseCamera* camera, uint32_t viewW, uint32_t viewH);

    // Отпустить атлас (смена/потеря устройства, shutdown).
    void Invalidate();

    // Атлас последнего кадра с тенями (тесты / отладочный вывод). null - не было.
    const std::shared_ptr<Graphics::RenderTexture>& Atlas() const { return m_Atlas; }

private:
    std::shared_ptr<Graphics::RenderTexture> m_Atlas;
    uint32_t m_AtlasW = 0, m_AtlasH = 0;
};

} // namespace Fire2D::Render
