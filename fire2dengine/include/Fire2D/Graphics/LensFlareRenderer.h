#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Math/Vec3.h"

#include <cstdint>
#include <memory>
#include <span>

namespace Fire2D::Graphics {

class BaseCamera;
class Material;
class Mesh;
class RenderTexture;
class Texture;
struct LensFlareData;

// Источник блика кадра (собирает RenderPipeline из компонентов LensFlare).
struct LensFlareInstance {
    const LensFlareData* data            = nullptr;
    Math::Vec3           position        = { 0.0f, 0.0f, 0.0f };   // мир
    Color                tint            = Color::White();
    float                intensity       = 1.0f;   // уже с ослаблением по конусу / расстоянию
    float                scale           = 1.0f;
    bool                 occlusion       = true;   // гасить, если источник закрыт (глубина кадра)
    float                occlusionRadius = 0.1f;   // радиус проверки вокруг источника, м
};

// Блики в объективе (Unity SRP Lens Flare): копия HDR-кадра + элементы
// сложением. Рисуется после стека пост-обработки (туман на блик не ложится -
// он в объективе) и до bloom (яркое ядро даёт ореол). Видимость источника -
// в вершинном шейдере по _CameraDepthTexture: доля точек диска вокруг
// источника, где сцена дальше него (нет глубины - видим). У края кадра гаснет.
class FIRE2D_EXPORT LensFlareRenderer {
public:
    LensFlareRenderer();
    ~LensFlareRenderer();

    // Кадр с бликами или nullptr - бликов в кадре нет (кадр не тронут).
    std::shared_ptr<Texture> Render(const std::shared_ptr<Texture>& frame, uint32_t width, uint32_t height,
                                    const BaseCamera& camera, std::span<const LensFlareInstance> flares);

    void Invalidate();

private:
    std::shared_ptr<RenderTexture> m_Target;
    std::shared_ptr<Material>      m_Material;
    std::shared_ptr<Mesh>          m_Quad;
};

} // namespace Fire2D::Graphics
