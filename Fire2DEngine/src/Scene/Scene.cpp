#include "Fire2D/Scene/Scene.h"
#include "Fire2D/Scene/SpriteRenderer.h"
#include "Fire2D/Scene/LineRenderer.h"
#include "Fire2D/Scene/ShapeRenderer.h"
#include "Fire2D/Graphics/Camera2D.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Sprite.h"
#include "Fire2D/Debug/Debug.h"
#include "Fire2D/Core/Log.h"

#include <algorithm>

namespace Fire2D {
using namespace Math;

Scene::Scene(uint32_t batchSize) : m_Batch(batchSize) {}

std::unique_ptr<Scene> Scene::LoadFromFile(const std::string& path) {
    FIRE2D_WARN(("Scene::LoadFromFile - заглушка (path=" + path + "). Возвращена пустая сцена.").c_str());
    return std::make_unique<Scene>();
}

void Scene::Update(float dt) {
    FlushPending();

    // Открываем line-batch на весь кадр. Debug::DrawX из OnUpdate/OnLateUpdate
    // теперь видят активный batch. Закроется в конце Scene::Render().
    m_LineBatch.Begin();
    Debug::SetCurrent(&m_LineBatch);

    for (auto& obj : m_Objects) {
        if (!obj->IsAlive()) continue;

        // OnStart вызывается ровно один раз перед первым OnUpdate.
        if (!obj->m_Started) {
            obj->OnStart();
            obj->m_Started = true;
        }

        // Component::OnUpdate ВСЕХ компонентов ДО GameObject::OnUpdate.
        // Порядок выбран сознательно: pre-frame Component'ы (ContentSizeFitter
        // и т.п.) могут готовить состояние, которое сам GameObject (например
        // LayoutGroup) потом читает.
        // Перед первым OnUpdate каждого компонента - его OnStart (Unity-style
        // per-component initialization; sibling-resolve безопасен здесь).
        obj->ForEachComponent([dt](Component& c) {
            if (!c.m_Started) {
                c.OnStart();
                c.m_Started = true;
            }
            c.OnUpdate(dt);
        });
        obj->OnUpdate(dt);
    }

    // LateUpdate - второй проход после всех OnUpdate. Гарантирует, что camera
    // и другие "следователи" видят финальные позиции объектов этого кадра.
    for (auto& obj : m_Objects) {
        if (!obj->IsAlive() || !obj->m_Started) continue;
        obj->ForEachComponent([dt](Component& c) { c.OnLateUpdate(dt); });
        obj->OnLateUpdate(dt);
    }

    PurgeDestroyed();
}

void Scene::FixedUpdate(float dt) {
    // Вызываем OnFixedUpdate только для объектов, которые уже прошли OnStart.
    // Новые объекты (в m_Pending) попадут в FixedUpdate со следующего кадра.
    // Component'ы НЕ получают OnStart здесь: он триггерится в Update-phase
    // когда компонент впервые видит OnUpdate; если объект только что
    // Instantiate'нут, его компонент пропустит первый FixedUpdate (как и в Unity).
    //
    // **Порядок в Fixed-фазе ОБРАТНЫЙ Update/LateUpdate:** сначала GameObject
    // script, потом Components. Это Unity-like "script sets velocity →
    // physics-like component applies". Без этого KinematicBody2D::OnFixedUpdate
    // (component) применил бы velocity которую Player::OnFixedUpdate (GameObject)
    // ещё не задал в этом step'е - получили бы 1-frame lag по input'у и
    // confusing visible velocity state (vel.y=-2 на полу вместо 0 после ground-stick
    // обнуления).
    for (auto& obj : m_Objects) {
        if (!obj->IsAlive() || !obj->m_Started) continue;
        obj->OnFixedUpdate(dt);  // script first (sets velocity / pending state)
        obj->ForEachComponent([dt](Component& c) {
            if (c.m_Started) c.OnFixedUpdate(dt);  // physics-like apply after
        });
    }
    // Физика - после пользовательского OnFixedUpdate.
    // Integrate forces → narrowphase → resolve → OnTrigger*/OnCollision*.
    m_Physics.Step(dt);
}

void Scene::Render() {
    // Unity-style сортировка: 3-уровневая (sortingLayer, sortingOrder,
    // depth-key). Depth-key зависит от Camera::transparencySortMode:
    //   Default    - transform.position.z (sort-axis)
    //   CustomAxis - dot(pos.XY(), camera.transparencySortAxis); типично (0,1)
    //                для top-down (объект "ниже" по экрану = ближе → поверх).
    // Stable_sort: равные ключи сохраняют instantiate-порядок (Unity semantics).
    Graphics::Camera2D* cam = Graphics::MainCamera();
    const auto mode = cam ? cam->transparencySortMode
                          : Graphics::Camera2D::TransparencySortMode::Default;
    const Vec2 axis = cam ? cam->transparencySortAxis : Vec2{ 0.0f, 1.0f };

    auto depthKey = [&](const GameObject& obj) -> float {
        const Vec3 p = obj.transform.position();
        if (mode == Graphics::Camera2D::TransparencySortMode::CustomAxis) {
            return p.x * axis.x + p.y * axis.y;
        }
        return p.z;
    };
    auto sortOrderOf = [](const GameObject& obj) -> int {
        if (auto* sr = obj.GetComponent<SpriteRenderer>()) return sr->sortingOrder;
        return 0;
    };

    std::stable_sort(m_Objects.begin(), m_Objects.end(),
        [&](const std::shared_ptr<GameObject>& a,
            const std::shared_ptr<GameObject>& b) {
            if (a->sortingLayer != b->sortingLayer)
                return a->sortingLayer < b->sortingLayer;
            const int oa = sortOrderOf(*a), ob = sortOrderOf(*b);
            if (oa != ob) return oa < ob;
            return depthKey(*a) < depthKey(*b);
        });

    // LineBatch уже открыт в Scene::Update - Debug:: и LineRenderer'ы
    // могут писать сюда из любой фазы update/render. Закроется ниже.

    // Фаза 0: OnPreRender (фоны, tilemap, parallax) - рисуется ПОД спрайтами.
    for (const auto& obj : m_Objects) {
        if (!obj->IsAlive()) continue;
        obj->OnPreRender();
    }

    // Фаза 1: автоматический SpriteBatch для всех SpriteRenderer-компонентов.
    // Позиция/поворот берутся через `obj->RenderPosition(alpha)` - GameObject
    // сам спрашивает свои компоненты, есть ли override (типично от body
    // component'ов с interpolation). Иначе → `transform.position()`.
    // Scene::Render не знает про interpolation как механизм - это локально
    // в body.
    const float renderAlpha = Graphics::RenderAlpha();
    m_Batch.Begin();
    for (const auto& obj : m_Objects) {
        if (!obj->IsAlive()) continue;

        auto* sr = obj->GetComponent<SpriteRenderer>();
        if (!sr || !sr->enabled || !sr->texture) continue;

        const Vec2 wpos = obj->RenderPosition(renderAlpha);
        const Vec2 wsc  = obj->transform.scale();

        Graphics::Sprite s;
        s.texture  = sr->texture;
        s.position = wpos;
        s.size     = { sr->size.x * wsc.x, sr->size.y * wsc.y };
        s.rotation = obj->RenderRotation(renderAlpha);
        s.origin   = sr->origin;
        s.color    = sr->color;
        s.uvRect   = sr->uvRect;
        s.flipX    = sr->flipX;
        s.flipY    = sr->flipY;
        s.pitch    = sr->pitch;
        s.yaw      = sr->yaw;
        s.perspectiveStrength = sr->perspectiveStrength;
        s.excludeFromPostFx   = sr->excludeFromPostFx;  // post-fx occluder (flush-key в батче)
        s.occluderAlphaTest   = sr->occluderAlphaTest;  // per-pixel occluder (ALPHA_TEST путь)
        s.material            = sr->material;           // кастом-материал (flush-key, null = built-in)
        m_Batch.Draw(s);
    }
    m_Batch.End();

    // Фаза 2: ручной рендер - OnRender у каждого объекта (порядок = layer).
    for (const auto& obj : m_Objects) {
        if (!obj->IsAlive()) continue;

        // LineRenderer-компоненты заливают свои точки в общий line batch.
        if (auto* lr = obj->GetComponent<LineRenderer>()) {
            if (lr->enabled && !lr->points.empty()) {
                m_LineBatch.AddPolyline(lr->points.data(), lr->points.size(),
                                         lr->color, lr->thickness, lr->closed,
                                         lr->join, lr->miterLimit, lr->roundSegments);
            }
        }

        // ShapeRenderer - production vector graphics (Line/Curve/Polyline/...).
        // Transform применяется внутри RenderTo (local-space shapes).
        if (auto* sr = obj->GetComponent<ShapeRenderer>()) {
            sr->RenderTo(m_LineBatch);
        }

        obj->OnRender();
    }

    // Фаза 3: отрисовка накопленных линий (debug + LineRenderer) поверх всего.
    m_LineBatch.End();
    Debug::SetCurrent(nullptr);
}

void Scene::Clear() {
    // Вызываем OnDestroy у всех живых объектов, затем сбрасываем сцену.
    // Деструкторы shared_ptr также освободят Camera-компоненты → SetMainCamera(nullptr).
    for (auto& obj : m_Objects) {
        if (obj->IsAlive()) obj->OnDestroy();
    }
    m_Objects.clear();
    m_Pending.clear();
}

void Scene::FlushPending() {
    for (auto& p : m_Pending) m_Objects.push_back(std::move(p));
    m_Pending.clear();
}

void Scene::PurgeDestroyed() {
    m_Objects.erase(
        std::remove_if(m_Objects.begin(), m_Objects.end(),
            [](const std::shared_ptr<GameObject>& o) {
                if (!o->IsAlive()) {
                    // Очистить родительскую связь, чтобы не осталось dangling pointer'ов.
                    if (o->m_Parent) {
                        auto& c = o->m_Parent->m_Children;
                        c.erase(std::remove(c.begin(), c.end(), o.get()), c.end());
                    }
                    // Дети помечены Destroy() каскадно; парент-ссылку зануляем
                    // на случай если дети ещё не покинули m_Objects в этот проход.
                    for (auto* ch : o->m_Children) ch->m_Parent = nullptr;
                    o->m_Children.clear();

                    o->OnDestroy();
                    return true;
                }
                return false;
            }),
        m_Objects.end());
}

} // namespace Fire2D
