#include "Fire2D/Scene/LensFlare.h"

#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Math/Math.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/Light.h"

#include <algorithm>
#include <cmath>

namespace Fire2D {

std::optional<Graphics::LensFlareInstance> LensFlare::BuildInstance(const Graphics::BaseCamera& camera) const {
    if (!gameObject || !gameObject->IsActiveInHierarchy() || intensity <= 0.0f) return std::nullopt;
    static const std::shared_ptr<Graphics::LensFlareData> fallback = Graphics::LensFlareData::Spotlight();

    const Math::Quat rot = gameObject->transform.rotation();
    Math::Vec3 pos = gameObject->transform.position() + rot * offset;
    const Math::Vec3 camPos = camera.Position();
    float k = intensity;

    const Light* light = gameObject->GetComponent<Light>();
    if (light && light->IsEnabled() && attenuationByLightShape) {
        const Math::Vec3 fwd = rot * Math::Vec3{ 0.0f, 0.0f, -1.0f };
        if (light->type == LightType::Directional) {
            pos = camPos - fwd * (camera.farClipPlane * 0.9f);   // бесконечно далеко против луча
        } else if (light->type == LightType::Spot) {
            const Math::Vec3 toCam = Math::Normalize(camPos - pos);
            const float cosOuter = std::cos(light->spotAngle * 0.5f * 0.017453293f);
            const float cosInner = std::cos(std::min(light->innerSpotAngle, light->spotAngle) * 0.5f * 0.017453293f);
            k *= SmoothStep(cosOuter, std::max(cosInner, cosOuter + 1e-4f), Math::Dot(fwd, toCam));
        }
        k *= light->intensity > 0.0f ? 1.0f : 0.0f;
    }
    if (!light || light->type != LightType::Directional) {
        const float dist = Math::Length(camPos - pos);
        k *= std::clamp(1.0f - dist / std::max(maxDistance, 1e-3f), 0.0f, 1.0f);
    }
    if (k <= 1e-4f) return std::nullopt;

    Graphics::LensFlareInstance inst;
    inst.data            = data ? data.get() : fallback.get();
    inst.position        = pos;
    inst.tint            = tint;
    inst.intensity       = k;
    inst.scale           = scale;
    inst.occlusion       = useOcclusion;
    inst.occlusionRadius = occlusionRadius;
    return inst;
}

} // namespace Fire2D
