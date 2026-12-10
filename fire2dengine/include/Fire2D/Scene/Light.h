#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/LightConstants.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Math/Vec3.h"
#include "Fire2D/Scene/Component.h"
#include "Fire2D/Scene/IEnabled.h"
#include "Fire2D/Scene/LightShadows.h"
#include "Fire2D/Scene/RenderSettings.h"
#include "Fire2D/Scene/ShadowFrameData.h"

#include <cstdint>
#include <span>

namespace Fire2D {

class Scene;

enum class LightType : uint8_t {
    Directional,   // солнце: только направление (transform forward), без затухания
    Point,         // лампа: позиция + range
    Spot,          // прожектор: позиция + forward + конус spotAngle
};

// Источник света (Unity Light). Поза - transform объекта: Directional и Spot
// светят вдоль forward (Identity = -Z, как у камеры), Point - во все стороны.
// Освещает материалы освещаемых шейдеров (built-in SimpleLit, свои шейдеры
// через GetLight/SampleAmbient - см. docs/Shaders.md).
//
//   auto* sun = Light::CreateDirectional(*this, Quat::Euler(-50, 30, 0));
//   sun->intensity = 1.2f;
//
//   auto* lamp = Instantiate<GameObject>()->AddComponent<Light>();
//   lamp->type  = LightType::Point;
//   lamp->color = Color::Hex(0xFFB060);
//   lamp->intensity = 8.0f;          // point/spot: обратный квадрат расстояния
//   lamp->range     = 6.0f;          //   + плавное гашение к range
//
// Затухание point/spot - физическое 1/d^2 (как URP), сглаженное к нулю на
// range: интенсивность 1 даёт полную яркость на расстоянии 1 м.
// v1: до kMaxLights (16) источников на кадр (направленные - первыми, затем
// ближайшие к камере), без cullingMask.
//
// Тени (Unity Light.shadows): пока у ОДНОГО направленного света - первого
// включённого с shadows != None. Каскадная карта теней вокруг главной камеры
// (Scene::renderSettings.shadowDistance / shadowCascades / shadowResolution);
// отбрасывают MeshRenderer / SkinnedMeshRenderer (shadowCastingMode),
// принимают освещаемые шейдеры: GetLight(...).shadowAttenuation.
//
//   sun->shadows        = LightShadows::Soft;
//   sun->shadowStrength = 0.8f;     // 0 - тени нет, 1 - полная
class FIRE2D_EXPORT Light : public Component, public IEnabled {
public:
    // Один на объект (Unity [DisallowMultipleComponent]).
    using DisallowMultipleComponent = Light;

    LightType type           = LightType::Directional;
    Color     color          = Color::White();   // author-цвет (sRGB)
    float     intensity      = 1.0f;
    float     range          = 10.0f;            // point/spot, мировые единицы
    float     spotAngle      = 30.0f;            // spot: полный угол конуса, градусы
    float     innerSpotAngle = 21.8f;            // spot: угол без спада, градусы
    // Множитель света в объёмном тумане (HDRP volumetricDimmer; Graphics::VolumetricFog):
    // 0 - туман этот свет не рассеивает (заполняющий свет "для лица").
    float     volumetricIntensity = 1.0f;

    LightShadows shadows          = LightShadows::None;
    float        shadowStrength   = 1.0f;   // 0..1: доля света, которую убирает тень
    // Сдвиг против "тени на самой себе" (shadow acne), в ТЕКСЕЛЯХ карты теней
    // (как URP: крупный каскад - крупнее сдвиг): отбрасыватель отодвигается от
    // света на shadowBias и втягивается по нормали на shadowNormalBias.
    float        shadowBias       = 1.0f;
    float        shadowNormalBias = 1.0f;

    // Новый GameObject + направленный свет, повёрнутый rotation.
    static Light* CreateDirectional(Scene& scene, const Math::Quat& rotation,
                                    Color color = Color::White(), float intensity = 1.0f);
    // Новый GameObject + точечный свет в position.
    static Light* CreatePoint(Scene& scene, Math::Vec3 position, float range,
                              Color color = Color::White(), float intensity = 1.0f);

    bool IsEnabled() const override { return m_Enabled; }
    bool IsActiveAndEnabled() const;
    void SetEnabled(bool v);
    void SetEnabledDeferred(bool v) override { m_Enabled = v; }

    void OnAttach() override;
    void OnHierarchyActivityChanged(bool nowActive) override;

private:
    friend class Scene;
    void RegisterIntoManager();
    void UnregisterFromManager();

    bool m_Enabled    = true;
    bool m_Registered = false;
};

// Упаковка источников и ambient в LightConstants: направленные первыми, затем
// point/spot по расстоянию до cameraPos, не больше kMaxLights. Поза - render-
// интерполированная (renderAlpha), как у рендереров. Цвета - в render-space.
// shadows - тени кадра (Render::ShadowPass); свет shadows->light получает их.
FIRE2D_EXPORT Graphics::LightConstantsLayout
BuildLightConstants(std::span<Light* const> lights, const RenderSettings& settings,
                    Math::Vec3 cameraPos, float renderAlpha,
                    const ShadowFrameData* shadows = nullptr);

} // namespace Fire2D
