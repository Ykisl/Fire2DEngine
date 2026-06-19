#include "Fire2D/Graphics/RenderLayerMask.h"

#include "Fire2D/Core/Log.h"

#include <array>

namespace Fire2D {
namespace {

// Process-global реестр имён рендер-слоёв (32). Function-local static -
// seed-once, без per-frame аллокаций, без вендоренных зависимостей.
std::array<std::string, 32>& Registry() {
    static std::array<std::string, 32> names = [] {
        std::array<std::string, 32> a{};
        a[RenderLayerMask::kDefault] = "Default";
        a[RenderLayerMask::kUI]      = "UI";
        return a;
    }();
    return names;
}

const std::string kEmpty{};

} // namespace

int RenderLayerMask::NameToLayer(std::string_view name) {
    if (name.empty()) return -1;          // пустое имя не матчит пустые слоты
    const auto& reg = Registry();
    for (int i = 0; i < 32; ++i) {
        if (std::string_view{ reg[i] } == name) return i;
    }
    return -1;
}

const std::string& RenderLayerMask::LayerToName(int layer) {
    if (static_cast<unsigned>(layer) >= 32u) return kEmpty;
    return Registry()[layer];
}

void RenderLayerMask::SetLayerName(int layer, std::string_view name) {
    if (static_cast<unsigned>(layer) >= 32u) return;
    Registry()[layer] = std::string(name);
}

RenderLayerMask RenderLayerMask::GetMask(std::initializer_list<std::string_view> names) {
    std::uint32_t m = 0u;
    for (std::string_view n : names) {
        const int l = NameToLayer(n);
        if (l < 0) {
            FIRE2D_WARN(std::string("RenderLayerMask::GetMask: unknown layer '")
                        + std::string(n) + "'");
            continue;
        }
        m |= Bit(l);
    }
    return RenderLayerMask{ m };
}

} // namespace Fire2D
