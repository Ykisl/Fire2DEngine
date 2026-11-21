#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>
#include <memory>

namespace Fire2D { class Scene; }
namespace Fire2D::Graphics {
class BaseCamera;
class RenderTexture;
class Texture;
}

namespace Fire2D::Render {

// Глубина и нормали камеры до непрозрачного прохода (Unity URP DepthNormals
// prepass) - вход экранного AO. Рисует непрозрачные рендереры, умеющие
// RenderDepthNormals (MeshRenderer, SkinnedMeshRenderer с VertexLit), тем же
// отбором, что и Scene::Render (cullingMask, пирамида видимости, ShadowsOnly),
// ближние - первыми. Цвет - нормаль в пространстве камеры (xyz * 0.5 + 0.5),
// глубина - сэмплируемая текстура. Владеет RT (пересоздаётся при смене размера).
class FIRE2D_EXPORT DepthNormalsPass {
public:
    DepthNormalsPass();
    ~DepthNormalsPass();
    DepthNormalsPass(const DepthNormalsPass&)            = delete;
    DepthNormalsPass& operator=(const DepthNormalsPass&) = delete;

    // camera - рисуемая камера (MainCamera), viewport width x height уже выставлен.
    // false - RT не создался.
    bool Render(Scene& scene, Graphics::BaseCamera& camera, uint32_t width, uint32_t height);

    std::shared_ptr<Graphics::Texture> Normals() const;   // RGBA8, нормаль камеры
    std::shared_ptr<Graphics::Texture> Depth() const;     // глубина окна [0,1] в .r

    void Invalidate();

private:
    std::shared_ptr<Graphics::RenderTexture> m_Target;
    uint32_t m_W = 0, m_H = 0;
};

} // namespace Fire2D::Render
