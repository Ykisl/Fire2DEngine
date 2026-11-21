#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/LensFlareData.h"
#include "Fire2D/Graphics/LensFlareRenderer.h"
#include "Fire2D/Math/Vec3.h"
#include "Fire2D/Scene/Component.h"

#include <memory>
#include <optional>

namespace Fire2D {

namespace Graphics { class BaseCamera; }

// Блик в объективе от источника (Unity LensFlareComponentSRP). Источник -
// позиция объекта + offset (локально). С Light на том же объекте:
// attenuationByLightShape - Spot бликует, только когда камера в его конусе
// (ярче к оси); Directional - источник бесконечно далеко против forward.
//
//   auto* flare = spotGo->AddComponent<LensFlare>();
//   flare->intensity = 1.5f;              // data - LensFlareData::Spotlight()
//
// Рисует LensFlareRenderer экранной камеры после пост-обработки, до bloom.
// Закрытость - по глубине кадра: нужна камера с depthTextureMode = Depth
// (иначе блик виден всегда).
class FIRE2D_EXPORT LensFlare : public Component {
public:
    std::shared_ptr<Graphics::LensFlareData> data;              // null - LensFlareData::Spotlight()
    Color      tint                    = Color::White();
    float      intensity               = 1.0f;
    float      scale                   = 1.0f;
    Math::Vec3 offset                  = { 0.0f, 0.0f, 0.0f };   // источник от позиции объекта (локально)
    bool       attenuationByLightShape = true;
    bool       useOcclusion            = true;
    float      occlusionRadius         = 0.1f;                   // м
    float      maxDistance             = 250.0f;                 // дальше блик гаснет

    // Источник кадра для камеры (nullopt - не бликует: за конусом, слишком далеко).
    std::optional<Graphics::LensFlareInstance> BuildInstance(const Graphics::BaseCamera& camera) const;
};

} // namespace Fire2D
