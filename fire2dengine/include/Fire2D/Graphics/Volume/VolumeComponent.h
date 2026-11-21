#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Volume/VolumeParameter.h"

#include <memory>
#include <span>
#include <vector>

namespace Fire2D::Graphics {

// Набор параметров одного эффекта в профиле объёма (Unity VolumeComponent):
// override'ы движка - AmbientOcclusion, Bloom, Tonemapping, ColorAdjustments,
// VolumetricFog; свой - наследник с параметрами VolumeParameter<T> { this, ... }
// (свой пост-эффект читает его из стека: ctx.volumes().Get<MyEffect>()).
// Значения по умолчанию - инициализаторы параметров: их видит кадр, где ни один
// объём параметр не задаёт.
//
//   class Vignette final : public VolumeComponent {
//   public:
//       VolumeParameter<float> intensity { this, 0.0f };
//       bool IsActive() const { return intensity.value > 0.0f; }
//   };
//
// Не копируется: параметры зарегистрированы указателями в своём компоненте.
class FIRE2D_EXPORT VolumeComponent {
public:
    // Компонент профиля участвует в смешивании (Unity VolumeComponent.active -
    // галочка override'а в профиле): false - профиль его как будто не содержит.
    bool active = true;

    VolumeComponent(const VolumeComponent&)            = delete;
    VolumeComponent& operator=(const VolumeComponent&) = delete;
    virtual ~VolumeComponent();

    // Параметры в порядке объявления.
    std::span<VolumeParameterBase* const> Parameters() const { return m_Parameters; }
    // overrideState всех параметров (Unity SetAllOverridesTo).
    void SetAllOverridesTo(bool state);
    // Хоть один параметр задан.
    bool AnyOverride() const;

protected:
    VolumeComponent() = default;

private:
    friend class VolumeParameterBase;
    friend class VolumeProfile;
    friend class VolumeStack;

    std::vector<VolumeParameterBase*> m_Parameters;
    // Новый компонент того же типа со значениями по умолчанию: ставит
    // VolumeProfile::Add - стек заводит по нему свои экземпляры.
    std::unique_ptr<VolumeComponent> (*m_Create)() = nullptr;
};

namespace detail {
template <class T>
std::unique_ptr<VolumeComponent> CreateVolumeComponent() { return std::make_unique<T>(); }
} // namespace detail

} // namespace Fire2D::Graphics
