#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/AmbientOcclusion.h"

#include <cstdint>
#include <memory>

namespace Fire2D::Graphics {

class BaseCamera;
class Material;
class RenderTexture;
class Texture;

// Глобальная текстура затенения для освещаемых шейдеров (GetAmbientOcclusion,
// инжект Fire2DShaderc): r - множитель окружающего света, g - прямого. Не задана
// (AO выключен, target-камеры, вне кадра) - материал получает белую (без затенения).
inline constexpr const char* kAmbientOcclusionTextureName = "_ScreenSpaceOcclusionTexture";

// Экранное затенение окружением (Unity URP SSAO): GTAO по глубине и нормалям
// камеры (Render::DepthNormalsPass) -> размытие с учётом глубины -> полное
// разрешение. Параметры - override AmbientOcclusion объёмов камеры. Промежуточные цели RGBA16F (без DeviceFeature::ColorRenderableFloat
// AO выключен); результат - RGBA8 width x height. Владеет цепочкой RT.
class FIRE2D_EXPORT AmbientOcclusionRenderer {
public:
    AmbientOcclusionRenderer();
    ~AmbientOcclusionRenderer();
    AmbientOcclusionRenderer(const AmbientOcclusionRenderer&)            = delete;
    AmbientOcclusionRenderer& operator=(const AmbientOcclusionRenderer&) = delete;

    // normals / depth - кадра width x height камеры camera. null - выключен / не поддержан.
    std::shared_ptr<Texture> Render(const std::shared_ptr<Texture>& normals, const std::shared_ptr<Texture>& depth,
                                    uint32_t width, uint32_t height, const AmbientOcclusion& settings,
                                    const BaseCamera& camera);

    void Invalidate();

private:
    std::shared_ptr<RenderTexture> m_Raw, m_Blur, m_Final;
    uint32_t m_W = 0, m_H = 0;
    bool     m_Half = false;
    std::shared_ptr<Material> m_Gtao, m_Blurring, m_Upsample;
};

} // namespace Fire2D::Graphics
