#pragma once
#include "Fire2D/Scene/Light.h"
#include "Fire2D/Scene/RenderStats.h"
#include <memory>
#include <vector>

namespace Fire2D::Graphics { class BaseCamera; class Texture; }

namespace Fire2D {

// Private to a scene. One camera at a time, with storage reused across frames.
class ForwardLightGrid {
public:
    struct LightData {
        Math::Vec4 position, attenuation, axis, color;
    };
    std::vector<LightData> lights;
    std::shared_ptr<Graphics::Texture> Build(const Graphics::BaseCamera& camera,
        bool reference, RenderStats& stats, Graphics::LightConstantsLayout& constants);

private:
    struct Rect { int left,top,right,bottom; };
    struct Tile { int offset=0, count=0; };
    std::vector<Rect> m_Bounds;
    std::vector<Tile> m_Tiles;
    std::vector<float> m_Pixels;
    std::vector<LightData> m_Previous;
    Math::Mat4 m_Projection;
    int m_Width=0, m_Height=0, m_Size=0;
    bool m_BottomUp=false;
    int m_References=0, m_Peak=0;
    std::shared_ptr<Graphics::Texture> m_Texture;
};

Graphics::LightConstantsLayout BuildViewLights(std::span<Light* const> lights,
    const RenderSettings& settings, Math::Vec3 cameraPos, float renderAlpha,
    const ShadowFrameData* shadows, const Math::Frustum* view, RenderStats* stats,
    ForwardLightGrid* grid);
} // namespace Fire2D
