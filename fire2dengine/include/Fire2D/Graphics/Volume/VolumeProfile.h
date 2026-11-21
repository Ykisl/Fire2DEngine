#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Volume/VolumeComponent.h"

#include <memory>
#include <type_traits>
#include <typeinfo>
#include <vector>

namespace Fire2D::Graphics {

// Профиль объёма (Unity VolumeProfile): набор override'ов, по одному каждого
// типа. Общий у нескольких Volume (shared_ptr) - правка видна всем.
//
//   auto profile = std::make_shared<Graphics::VolumeProfile>();
//   auto& ao = profile->Add<Graphics::AmbientOcclusion>();
//   ao.intensity.Override(1.3f);
//   ao.radius.Override(0.8f);
//   profile->Add<Graphics::Tonemapping>().mode.Override(Graphics::TonemappingMode::AgX);
class FIRE2D_EXPORT VolumeProfile {
public:
    VolumeProfile();
    ~VolumeProfile();
    VolumeProfile(const VolumeProfile&)            = delete;
    VolumeProfile& operator=(const VolumeProfile&) = delete;

    // Добавить override (Unity VolumeProfile.Add<T>(overrides)): параметры -
    // значения по умолчанию; overrides - сразу все отмечены заданными. Уже есть -
    // возвращается тот же (без второго экземпляра).
    template <class T>
    T& Add(bool overrides = false) {
        static_assert(std::is_base_of_v<VolumeComponent, T>, "T must derive from Graphics::VolumeComponent");
        if (T* existing = Get<T>()) return *existing;
        auto c     = std::make_unique<T>();
        T&   ref   = *c;
        c->m_Create = &detail::CreateVolumeComponent<T>;
        if (overrides) c->SetAllOverridesTo(true);
        m_Components.push_back(std::move(c));
        return ref;
    }

    // nullptr - такого override'а в профиле нет.
    template <class T>
    T* Get() const {
        for (const auto& c : m_Components) {
            const VolumeComponent& ref = *c;
            if (typeid(ref) == typeid(T)) return static_cast<T*>(c.get());
        }
        return nullptr;
    }

    template <class T>
    bool Has() const { return Get<T>() != nullptr; }

    template <class T>
    void Remove() {
        for (auto it = m_Components.begin(); it != m_Components.end(); ++it) {
            const VolumeComponent& ref = **it;
            if (typeid(ref) == typeid(T)) { m_Components.erase(it); return; }
        }
    }

    const std::vector<std::unique_ptr<VolumeComponent>>& Components() const { return m_Components; }

private:
    std::vector<std::unique_ptr<VolumeComponent>> m_Components;
};

} // namespace Fire2D::Graphics
