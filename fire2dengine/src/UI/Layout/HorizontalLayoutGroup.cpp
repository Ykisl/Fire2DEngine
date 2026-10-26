#include "Fire2D/UI/Layout/HorizontalLayoutGroup.h"
#include "Fire2D/UI/RectTransform.h"

#include <algorithm>
#include <vector>

namespace Fire2D::UI {

Math::Vec2 HorizontalLayoutGroup::PreferredSize() const {
    float sumW = 0.0f, maxH = 0.0f;
    int   n    = 0;
    for (auto* c : GetChildren()) {
        if (!c || !c->IsAlive()) continue;
        if (auto* k = c->GetComponent<RectTransform>()) {
            sumW += k->sizeDelta.x;
            maxH  = std::max(maxH, k->sizeDelta.y);
            ++n;
        }
    }
    if (n > 1) sumW += spacing * (float)(n - 1);
    return { padding.left + sumW + padding.right,
             padding.top  + maxH + padding.bottom };
}

void HorizontalLayoutGroup::Layout() {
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

    // Cумма натуральных ширин + spacing'и.
    float totalW = 0.0f;
    for (auto* k : kids) totalW += k->sizeDelta.x;
    totalW += spacing * (float)(kids.size() - 1);

    // Стартовый X (относительно left-padding'а) в зависимости от hAlign.
    float startX = padding.left;
    switch (hAlign) {
        case HAlign::Left:   startX = padding.left;                                  break;
        case HAlign::Center: startX = padding.left + (innerW - totalW) * 0.5f;       break;
        case HAlign::Right:  startX = padding.left + (innerW - totalW);              break;
    }

    // Y-offset (anchored at top, Y-up → top edge = 0, дальше вниз отрицательно).
    // Для каждого ребёнка вычисляется отдельно по vAlign, учитывая его высоту.
    float cursorX = startX;
    for (auto* k : kids) {
        float yOff = -padding.top;
        switch (vAlign) {
            case VAlign::Top:
                yOff = -padding.top;
                break;
            case VAlign::Middle:
                yOff = -padding.top - (innerH - k->sizeDelta.y) * 0.5f;
                break;
            case VAlign::Bottom:
                yOff = -padding.top - (innerH - k->sizeDelta.y);
                break;
        }

        k->anchorMin = { 0.0f, 1.0f };
        k->anchorMax = { 0.0f, 1.0f };
        k->pivot     = { 0.0f, 1.0f };
        k->anchoredPosition = { cursorX, yOff };

        cursorX += k->sizeDelta.x + spacing;
    }
}

} // namespace Fire2D::UI
