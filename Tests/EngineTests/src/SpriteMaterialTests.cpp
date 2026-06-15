// SpriteRenderer.material (Unity-style кастом-материал на спрайте). Headless-
// покрытие тонкое: дефолт-null контракт (= built-in Sprite, поведение не меняется
// - главная backward-compat гарантия) + field round-trip. Сам batch flush-key
// (custom material → отдельный draw call) + world-varying рендер требуют GL -
// валидируются в SpriteMaterialDemo (key 1 A/B).
#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Graphics/Sprite.h>
#include <Fire2D/Scene/SpriteRenderer.h>

using namespace Fire2D;

void RunSpriteMaterialTests() {
    Test::Suite s("SpriteMaterial");

    // Дефолт null → встроенный Sprite-шейдер (текущее поведение не меняется).
    Graphics::Sprite sp;
    CHECK(sp.material == nullptr);

    SpriteRenderer sr;
    CHECK(sr.material == nullptr);

    // Field round-trip / runtime toggle (Material сам требует GL для конструкции,
    // поэтому семантику поля проверяем через nullptr-присваивание).
    sr.material = nullptr;
    CHECK(sr.material == nullptr);

    // Sprite копирует поле (Scene::Render пишет s.material = sr->material).
    Graphics::Sprite copy = sp;
    CHECK(copy.material == nullptr);
}
