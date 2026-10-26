// Renderer base abstraction. SpriteRenderer (и далее Line/Shape/Tilemap) derive
// from Renderer; sort-поля (sortingLayer/sortingOrder) живут на рендерере
// (Unity-pure, перенесены с GameObject). Пинит:
//  - name-hiding trap: у SpriteRenderer НЕТ теневых material/sortingOrder/enabled
//    (иначе компаратор Scene::Render молча читал бы не то поле, без ошибки сборки);
//  - дефолты sort-полей + RenderQueue (null material → 3000 Transparent);
//  - полиморфный сбор: SpriteRenderer находится как Renderer (GetComponent/s).
#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/Renderer.h>
#include <Fire2D/Scene/SpriteRenderer.h>

#include <type_traits>

using namespace Fire2D;

void RunRendererTests() {
    Test::Suite s("Renderer");

    static_assert(std::is_base_of_v<Renderer, SpriteRenderer>,
                  "SpriteRenderer must derive from Renderer");

    SpriteRenderer sr;
    Renderer& base = sr;

    // Name-hiding pin: sortingOrder/material ОБЯЗАНЫ резолвиться в base-
    // subobject (нет дублирующего поля на SpriteRenderer). Если кто-то вернёт
    // теневое поле - address identity сломается, и компаратор прочитает не тот
    // sortingOrder БЕЗ ошибки компиляции.
    CHECK(&sr.sortingOrder == &base.sortingOrder);
    CHECK(&sr.material      == &base.material);
    // m_Enabled теперь private; для проверки name-hiding используем
    // virtual-dispatch IsEnabled() через base-ссылку - если SpriteRenderer
    // прячет m_Enabled теневым полем, IsEnabled() base'а вернёт неправильное.
    CHECK(sr.IsEnabled() == base.IsEnabled());

    // Дефолты (Unity-parity: sort-поля на рендерере).
    CHECK(sr.sortingLayer == 0);
    CHECK(sr.sortingOrder == 0);
    CHECK(sr.IsEnabled() == true);

    // RenderQueue: null material → Unity Transparent default (3000).
    CHECK(sr.material == nullptr);
    CHECK(base.RenderQueue() == 3000);

    // Полиморфный сбор: SpriteRenderer объекта находится как Renderer.
    GameObject go;
    auto* added = go.AddComponent<SpriteRenderer>();
    CHECK(go.GetComponent<Renderer>() == static_cast<Renderer*>(added));
    auto rs = go.GetComponents<Renderer>();
    CHECK(rs.size() == 1);
    CHECK(!rs.empty() && rs[0] == static_cast<Renderer*>(added));
}
