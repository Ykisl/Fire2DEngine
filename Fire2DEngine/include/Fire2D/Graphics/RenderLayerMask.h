#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>

namespace Fire2D {

// Unity-inspired RENDER-слой mask: 32-битный набор рендер-слоёв + именованный
// реестр. Рендер-примитив Graphics-слоя (живёт НИЖЕ обоих юзеров:
// BaseCamera.cullingMask и Scene::Renderer.renderLayer). РЕНДЕР-ONLY и намеренно
// ОТДЕЛЁН от физических слоёв (graphics и physics не смешиваем; физический
// layerMask, когда понадобится, - своя система).
//
// Терминология (не путать!):
//   * Renderer.renderLayer (int 0..31) - в каком рендер-слое находится рендерер.
//   * RenderLayerMask / BaseCamera.cullingMask - НАБОР видимых слоёв у камеры.
//   * Renderer.sortingLayer - это render ORDER (порядок), НЕ видимость.
struct FIRE2D_EXPORT RenderLayerMask {
    std::uint32_t value = 0xFFFFFFFFu;   // дефолт Everything (== cullingMask default)

    constexpr RenderLayerMask() = default;
    constexpr explicit RenderLayerMask(std::uint32_t v) : value(v) {}

    // Bounds-guarded bit: layer вне [0,31] -> 0u (без UB-сдвига; NameToLayer
    // может вернуть -1).
    static constexpr std::uint32_t Bit(int layer) {
        return (static_cast<unsigned>(layer) < 32u) ? (1u << layer) : 0u;
    }
    constexpr bool Includes(int layer) const { return (value & Bit(layer)) != 0u; }
    void Add(int layer)    { value |=  Bit(layer); }
    void Remove(int layer) { value &= ~Bit(layer); }

    static constexpr RenderLayerMask Everything() { return RenderLayerMask{ 0xFFFFFFFFu }; }
    static constexpr RenderLayerMask Nothing()    { return RenderLayerMask{ 0u }; }

    // Битовые операции НА типе (Unity LayerMask поверх int). Возвращают
    // RenderLayerMask, поэтому `~GetMask({...})` остаётся маской, а не uint32:
    //   cam->cullingMask = ~RenderLayerMask::GetMask({ "UI" });   // всё кроме UI
    constexpr RenderLayerMask operator~() const { return RenderLayerMask{ ~value }; }
    constexpr RenderLayerMask operator|(RenderLayerMask o) const { return RenderLayerMask{ value | o.value }; }
    constexpr RenderLayerMask operator&(RenderLayerMask o) const { return RenderLayerMask{ value & o.value }; }

    // OR битов по именам (Unity LayerMask.GetMask). Неизвестное имя -> warn+skip.
    //   cam->cullingMask = ~RenderLayerMask::GetMask({ "UI" });   // всё кроме UI
    static RenderLayerMask GetMask(std::initializer_list<std::string_view> names);

    // Неявно -> uint32 для interop (сырая bit-математика, сериализация). ctor
    // из uint32 - explicit: нельзя случайно присвоить произвольный int маске.
    constexpr operator std::uint32_t() const { return value; }

    // --- Именованный реестр (Unity NameToLayer / LayerToName) --------------
    // Встроенные рендер-слои (свой набор, НЕ Unity-физические): 0 Default, 1 UI.
    // Игра задаёт свои через SetLayerName(2..31, ...).
    static constexpr int kDefault = 0;
    static constexpr int kUI      = 1;

    static int                NameToLayer(std::string_view name);   // -1 если не зарегистрирован
    static const std::string& LayerToName(int layer);               // "" если OOB/без имени
    static void               SetLayerName(int layer, std::string_view name); // last-win
};

} // namespace Fire2D
