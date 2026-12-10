#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Volume/VolumeProfile.h"
#include "Fire2D/Math/Vec3.h"
#include "Fire2D/Scene/Component.h"
#include "Fire2D/Scene/IEnabled.h"
#include "Fire2D/Scene/VolumeShape.h"

#include <memory>

namespace Fire2D {

class Scene;

// Объём (Unity Volume, HDRP/URP Volume framework): задаёт вид кадра там, где
// стоит камера, - профилем override'ов (AO, туман, bloom, тонмаппер,
// цветокоррекция, свои). Глобальный действует везде; локальный - внутри формы
// (коробка / шар в пространстве объекта: поворот и масштаб учитываются) и
// плавно гаснет за её границей на blendDistance. Камера смешивает объёмы по
// возрастанию priority - верхний перекрывает нижние на свой вес.
//
//   // Вид всей сцены:
//   auto* global = Volume::CreateGlobal(*this);
//   global->profile->Add<Graphics::Tonemapping>().mode.Override(Graphics::TonemappingMode::AgX);
//   auto& ao = global->profile->Add<Graphics::AmbientOcclusion>();
//   ao.intensity.Override(1.0f);
//
//   // Переулок гуще в тумане: входя, камера плавно (2 м) переходит к нему.
//   auto* alley = Volume::CreateBox(*this, { 12, 2, -30 }, { 6, 6, 20 }, 2.0f);
//   alley->priority = 1;
//   auto& fog = alley->profile->Add<Graphics::VolumetricFog>();
//   fog.density.Override(0.5f);   // остальное (enabled, цвет) - из глобального
//
// Позиция для локальных объёмов - позиция камеры. Регистрация - как у Light
// (VolumeManager сцены): выключенный компонент / неактивный объект не участвует.
class FIRE2D_EXPORT Volume : public Component, public IEnabled {
public:
    // Профиль (Unity Volume.sharedProfile): общий у нескольких объёмов -
    // правка видна всем. null - объём ничего не задаёт.
    std::shared_ptr<Graphics::VolumeProfile> profile;

    bool        isGlobal      = true;               // везде; иначе - внутри shape
    float       priority      = 0.0f;               // выше - накладывается позже (поверх)
    float       weight        = 1.0f;               // 0..1: доля, с которой объём перекрывает нижние
    float       blendDistance = 0.0f;               // м: за границей формы вес гаснет к 0 на этом расстоянии
    int         layer         = 0;                  // рендер-слой (RenderLayerMask): камера смешивает свои volumeLayerMask
    VolumeShape shape         = VolumeShape::Box;
    Math::Vec3  center        = { 0.0f, 0.0f, 0.0f };   // центр формы, локально
    Math::Vec3  size          = { 1.0f, 1.0f, 1.0f };   // Box: полный размер, локально
    float       radius        = 0.5f;               // Sphere: радиус, локально (масштаб - наибольший по осям)

    // Новый GameObject + глобальный объём. profile null - новый пустой профиль.
    static Volume* CreateGlobal(Scene& scene, std::shared_ptr<Graphics::VolumeProfile> profile = nullptr);
    // Новый GameObject в position + локальный объём-коробка size.
    static Volume* CreateBox(Scene& scene, Math::Vec3 position, Math::Vec3 size, float blendDistance = 0.0f,
                             std::shared_ptr<Graphics::VolumeProfile> profile = nullptr);

    // Расстояние от мировой точки до формы (0 - внутри). Глобальный - 0.
    float DistanceTo(Math::Vec3 worldPoint) const;
    // Вес объёма для точки: weight, у локального - ещё затухание за границей
    // (1 - расстояние / blendDistance; без blendDistance - 0 снаружи).
    float WeightAt(Math::Vec3 worldPoint) const;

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

} // namespace Fire2D
