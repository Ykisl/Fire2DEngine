#include "Fire2D/UI/Layout/LayoutGroup.h"
#include "Fire2D/UI/RectTransform.h"

#include <cstring>

namespace Fire2D::UI {

namespace {

inline uint64_t MixU32(uint64_t h, uint32_t v) {
    h ^= (uint64_t)v;
    h *= 0x100000001b3ULL;
    return h;
}
inline uint64_t MixF32(uint64_t h, float v) {
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    return MixU32(h, bits);
}

} // namespace

uint64_t LayoutGroup::ComputeInputHash() const {
    uint64_t h = 0xcbf29ce484222325ULL;
    h = MixF32(h, padding.left);
    h = MixF32(h, padding.right);
    h = MixF32(h, padding.top);
    h = MixF32(h, padding.bottom);
    h = MixF32(h, spacing);

    // Размер собственного rect'а - если parent resize'нулся ИЛИ нас
    // самих обновил ContentSizeFitter, хеш изменится → relayout.
    if (auto* rt = GetComponent<RectTransform>()) {
        const auto r = rt->GetRect();
        h = MixF32(h, r.width);
        h = MixF32(h, r.height);
    }

    for (auto* c : GetChildren()) {
        if (!c || !c->IsAlive()) continue;
        if (auto* k = c->GetComponent<RectTransform>()) {
            h = MixF32(h, k->sizeDelta.x);
            h = MixF32(h, k->sizeDelta.y);
            h = MixU32(h, (uint32_t)(uintptr_t)k);
        }
    }
    return h;
}

void LayoutGroup::OnLateUpdate(float /*dt*/) {
    // ContentSizeFitter (и другие Component'ы-модификаторы) уже отработали
    // ДО нас в Scene::Update LateUpdate-фазе - наш RectTransform.sizeDelta
    // уже актуален. Просто читаем и раскладываем детей.
    const uint64_t h = ComputeInputHash();
    if (m_HasHash && h == m_LastHash) return;
    m_LastHash = h;
    m_HasHash  = true;

    Layout();
}

} // namespace Fire2D::UI
