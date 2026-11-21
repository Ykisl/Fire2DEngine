#pragma once

#include "Fire2D/Graphics/AmbientOcclusionQuality.h"
#include "Fire2D/Graphics/Volume/VolumeComponent.h"

namespace Fire2D::Graphics {

// Экранное затенение окружением - override объёма (Unity HDRP Ambient Occlusion /
// URP Screen Space Ambient Occlusion):
//   profile->Add<Graphics::AmbientOcclusion>().intensity.Override(1.0f);
// Перед непрозрачным проходом экранная камера рисует глубину и нормали
// непрозрачных мешей (VertexLit), по ним GTAO считает затенение; освещаемые
// шейдеры гасят им окружающий свет (GetAmbientOcclusion), прямой - на
// directLightingStrength. Эмиссия не темнеет. intensity 0 (дефолт) - выключен.
class AmbientOcclusion final : public VolumeComponent {
public:
    VolumeParameter<float> intensity              { this, 0.0f };     // степень (0 - нет, 1 - физично, > 1 - гуще)
    VolumeParameter<float> radius                 { this, 0.5f };     // м: дальше этого соседи не затеняют
    VolumeParameter<float> directLightingStrength { this, 0.25f };    // доля затенения на прямой свет (0..1)
    VolumeParameter<float> falloff                { this, 0.6f };     // доля радиуса, с которой вклад соседа гаснет к краю
    VolumeParameter<float> maxDistance            { this, 120.0f };   // м от камеры: дальше AO плавно гаснет
    VolumeParameter<AmbientOcclusionQuality> quality { this, AmbientOcclusionQuality::Medium };
    VolumeParameter<bool>  halfResolution         { this, true };     // GTAO в половине разрешения + размытие и повышение

    bool IsActive() const { return intensity.value > 0.0f && radius.value > 0.0f; }
};

} // namespace Fire2D::Graphics
