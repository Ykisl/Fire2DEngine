#include "Fire2D/UI/Layout/VerticalLayoutGroup.h"
#include "Fire2D/UI/RectTransform.h"

#include <algorithm>
#include <vector>

namespace Fire2D::UI {

Math::Vec2 VerticalLayoutGroup::PreferredSize() const {
    float sumH = 0.0f, maxW = 0.0f;
    int   n    = 0;
    for (auto* c : GetChildren()) {
        if (!c || !c->IsAlive()) continue;
        if (auto* k = c->GetComponent<RectTransform>()) {
            sumH += k->sizeDelta.y;
            maxW  = std::max(maxW, k->sizeDelta.x);
            ++n;
        }
    }
    if (n > 1) sumH += spacing * (float)(n - 1);
    return { padding.left + maxW + padding.right,
             padding.top  + sumH + padding.bottom };
}

void VerticalLayoutGroup::Layout() {
    auto* rt = GetComponent<RectTransform>();
    if (!rt) return;

    const auto rect = rt->GetRect();
    const float innerW = rect.width  - padding.left - padding.right;
    const float innerH = rect.height - padding.top  - padding.bottom;
    if (innerW <= 0.0f || innerH <= 0.0f) return;

    std::vector<RectTransform*> kids;
    for (auto* c : GetChildren()) {
        if (!c || !c->IsAlive()) continue;
        if (auto* k = c->GetComponent<RectTransform>()) kids.push_back(k);
    }
    if (kids.empty()) return;

    float totalH = 0.0f;
    for (auto* k : kids) totalH += k->sizeDelta.y;
    totalH += spacing * (float)(kids.size() - 1);

    // Стартовый Y-offset (Y-up: top edge = -padding.top, дальше вниз
    // отрицательно). По vAlign выбираем начальную позицию верхнего ребёнка.
    float topYOff = -padding.top;
    switch (vAlign) {
        case VAlign::Top:    topYOff = -padding.top;                              break;
        case VAlign::Middle: topYOff = -padding.top - (innerH - totalH) * 0.5f;   break;
        case VAlign::Bottom: topYOff = -padding.top - (innerH - totalH);          break;
    }

    float cursorY = topYOff;
    for (auto* k : kids) {
        float xOff = padding.left;
        switch (hAlign) {
            case HAlign::Left:   xOff = padding.left;                                    break;
            case HAlign::Center: xOff = padding.left + (innerW - k->sizeDelta.x) * 0.5f; break;
            case HAlign::Right:  xOff = padding.left + (innerW - k->sizeDelta.x);        break;
        }

        k->anchorMin = { 0.0f, 1.0f };
        k->anchorMax = { 0.0f, 1.0f };
        k->pivot     = { 0.0f, 1.0f };
        k->anchoredPosition = { xOff, cursorY };

        cursorY -= (k->sizeDelta.y + spacing);
    }
}

} // namespace Fire2D::UI
