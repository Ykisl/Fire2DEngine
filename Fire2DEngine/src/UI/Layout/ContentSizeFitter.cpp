#include "Fire2D/UI/Layout/ContentSizeFitter.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/UI/Layout/ILayoutElement.h"
#include "Fire2D/UI/RectTransform.h"

namespace Fire2D::UI {

namespace {

// Найти ILayoutElement на том же GameObject'е — либо как сам GameObject
// (LayoutGroup — multiple inheritance), либо как Component (Text/Image
// в будущем).
ILayoutElement* FindLayoutElementOnSelf(GameObject* go) {
    if (!go) return nullptr;
    if (auto* asGo = dynamic_cast<ILayoutElement*>(go)) return asGo;
    return go->FindComponent<ILayoutElement>();
}

} // namespace

void ContentSizeFitter::OnLateUpdate(float /*dt*/) {
    if (fitWidth == Fit::Unconstrained && fitHeight == Fit::Unconstrained) return;
    if (!gameObject) return;

    auto* rt = gameObject->GetComponent<RectTransform>();
    if (!rt) return;

    auto* element = FindLayoutElementOnSelf(gameObject);
    if (!element) return;

    const Math::Vec2 pref = element->PreferredSize();

    // Dirty-чек: если preferred не изменилась с прошлого кадра — не трогаем
    // sizeDelta. Сама PreferredSize() уже посчиталась (это O(N) по детям и
    // без сторонних оракулов это unavoidable), но избегаем лишних писаний
    // в sizeDelta — а значит и зря-вычисленных rehash'ей в LayoutGroup.
    if (m_HasLast && pref.x == m_LastPref.x && pref.y == m_LastPref.y) return;
    m_LastPref = pref;
    m_HasLast  = true;

    if (fitWidth  == Fit::PreferredSize) rt->sizeDelta.x = pref.x;
    if (fitHeight == Fit::PreferredSize) rt->sizeDelta.y = pref.y;
}

} // namespace Fire2D::UI
