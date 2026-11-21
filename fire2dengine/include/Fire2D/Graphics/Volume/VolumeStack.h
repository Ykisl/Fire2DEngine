#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Volume/VolumeComponent.h"

#include <memory>
#include <type_traits>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>

namespace Fire2D::Graphics {

class VolumeProfile;

// Смешанные значения объёмов для одной точки зрения (Unity VolumeStack): по
// экземпляру каждого override'а. Камера держит свой (BaseCamera::volumeStack),
// RenderPipeline обновляет его перед кадром камеры (VolumeManager::Evaluate);
// эффекты движка и свои пост-эффекты читают значения отсюда.
//
//   const auto& fog = camera->volumeStack.Get<Graphics::VolumetricFog>();
//   if (fog.IsActive()) ... fog.density.value ...
class FIRE2D_EXPORT VolumeStack {
public:
    VolumeStack();
    ~VolumeStack();
    // Копия - те же override'ы с теми же значениями (камера копируется как значение).
    VolumeStack(const VolumeStack& other);
    VolumeStack& operator=(const VolumeStack& other);
    VolumeStack(VolumeStack&&) noexcept;
    VolumeStack& operator=(VolumeStack&&) noexcept;

    // Override T с текущими значениями (параметры, которые не задал ни один
    // объём, - значения по умолчанию). Нет ещё в стеке - заводится.
    template <class T>
    const T& Get() const {
        static_assert(std::is_base_of_v<VolumeComponent, T>, "T must derive from Graphics::VolumeComponent");
        return static_cast<const T&>(*Ensure(typeid(T), &detail::CreateVolumeComponent<T>).current);
    }

    // Все параметры - к значениям по умолчанию, overrideState = false.
    void Reset();
    // Смешать включённые (active) override'ы профиля с весом weight (0..1):
    // заданные параметры идут к значению профиля (VolumeInterpolate) - как Unity
    // VolumeManager.OverrideData. Порядок вызовов - порядок наложения.
    void Apply(const VolumeProfile& profile, float weight);

private:
    struct Entry {
        std::unique_ptr<VolumeComponent> current;    // значения кадра
        std::unique_ptr<VolumeComponent> defaults;   // значения по умолчанию (Reset)
        std::unique_ptr<VolumeComponent> (*create)() = nullptr;
    };
    Entry& Ensure(std::type_index type, std::unique_ptr<VolumeComponent> (*create)()) const;

    mutable std::unordered_map<std::type_index, Entry> m_Components;
};

} // namespace Fire2D::Graphics
