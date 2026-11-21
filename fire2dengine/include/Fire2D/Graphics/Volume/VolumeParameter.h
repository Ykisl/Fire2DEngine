#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Volume/VolumeInterpolate.h"

#include <utility>

namespace Fire2D::Graphics {

class VolumeComponent;

// Параметр override'а объёма без типа значения (Unity VolumeParameter): флаг
// "задаёт ли его этот профиль" + копирование и смешивание значения с параметром
// того же типа (стек вызывает их по индексу параметра в компоненте). При создании
// регистрируется в своём компоненте - порядок параметров = порядок объявления.
class FIRE2D_EXPORT VolumeParameterBase {
public:
    // Профиль: параметр задаётся объёмом (иначе берётся значение нижних объёмов /
    // по умолчанию). Стек: его задал хоть один объём кадра.
    bool overrideState = false;

    VolumeParameterBase(const VolumeParameterBase&)            = delete;
    VolumeParameterBase& operator=(const VolumeParameterBase&) = delete;
    virtual ~VolumeParameterBase() = default;

    // Значение - из параметра того же типа (флаг не трогается).
    virtual void SetValue(const VolumeParameterBase& other) = 0;
    // value = VolumeInterpolate(value, to.value, t).
    virtual void Interp(const VolumeParameterBase& to, float t) = 0;

protected:
    explicit VolumeParameterBase(VolumeComponent* owner);
};

// Параметр со значением (Unity FloatParameter / ColorParameter / ...):
//
//   class Vignette final : public VolumeComponent {
//   public:
//       VolumeParameter<float> intensity { this, 0.0f };   // this - компонент-владелец
//       VolumeParameter<Color> color     { this, Color::Black() };
//   };
//
//   vignette.intensity.Override(0.4f);   // задать в профиле: значение + overrideState
//   float v = stack.Get<Vignette>().intensity.value;   // смешанное значение кадра
template <class T>
class VolumeParameter final : public VolumeParameterBase {
public:
    T value;

    VolumeParameter(VolumeComponent* owner, T defaultValue)
        : VolumeParameterBase(owner), value(std::move(defaultValue)) {}

    // Значение + overrideState = true (Unity VolumeParameter.Override).
    void Override(T v) {
        overrideState = true;
        value         = std::move(v);
    }

    void SetValue(const VolumeParameterBase& other) override {
        value = static_cast<const VolumeParameter&>(other).value;
    }
    void Interp(const VolumeParameterBase& to, float t) override {
        value = VolumeInterpolate(value, static_cast<const VolumeParameter&>(to).value, t);
    }
};

} // namespace Fire2D::Graphics
