#pragma once

#include "Fire2D/Graphics/TonemappingMode.h"
#include "Fire2D/Graphics/Volume/VolumeComponent.h"

namespace Fire2D::Graphics {

// Тонмаппер HDR-кадра - override объёма (Unity URP / HDRP Tonemapping): кривая
// на выводе кадра, после экспозиции, bloom и цветокоррекции. None (дефолт) -
// всё выше 1 обрезается.
class Tonemapping final : public VolumeComponent {
public:
    VolumeParameter<TonemappingMode> mode { this, TonemappingMode::None };

    bool IsActive() const { return mode.value != TonemappingMode::None; }
};

} // namespace Fire2D::Graphics
