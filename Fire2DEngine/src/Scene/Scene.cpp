#include "Fire2D/Scene/Scene.h"
#include "Fire2D/Scene/IEnabled.h"
#include "Fire2D/Scene/Renderer.h"
#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/RenderContext.h"
#include "Fire2D/Debug/Debug.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/RHI/DepthState.h"

#include <algorithm>
#include <vector>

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
            // Unity-parity: disabled IEnabled-mixin (Behaviour/Renderer)
            // пропускается ДО OnStart и OnUpdate. Чистый Component без
            // IEnabled (Collider, Rigidbody2D) - всегда тикает (cast=nullptr).
            if (auto* e = dynamic_cast<IEnabled*>(&c); e && !e->IsEnabled()) return;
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
        obj->ForEachComponent([dt](Component& c) {
            if (auto* e = dynamic_cast<IEnabled*>(&c); e && !e->IsEnabled()) return;
            c.OnLateUpdate(dt);
        });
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
            if (auto* e = dynamic_cast<IEnabled*>(&c); e && !e->IsEnabled()) return;
            if (c.m_Started) c.OnFixedUpdate(dt);  // physics-like apply after
        });
    }
    // Физика - после пользовательского OnFixedUpdate.
    // Integrate forces → narrowphase → resolve → OnTrigger*/OnCollision*.
    m_Physics.Step(dt);
}

void Scene::Render() {
    // Unity-like единый sorted Renderer-проход (см. Renderer.h / RenderContext.h):
    //   1. OnPreRender   - legacy фоновый direct-draw (parallax/skybox). Тайлмап
    //                      сюда БОЛЬШЕ не ходит - он TilemapRenderer-компонент.
    //   2. Opaque        (RenderQueue < 2500) - ztest+zwrite, front-to-back.
    //   3. Transparent   (RenderQueue >= 2500) - ztest-only, back-to-front.
    //   4. UI / overlay  - depth off; Debug:: line-overlay флашится ПОСЛЕДНИМ.
    //
    // Все рисующие компоненты - наследники Renderer; Scene собирает их полиморфно
    // (без спецкейса SpriteRenderer) через ForEachComponent + dynamic_cast,
    // партиционирует по RenderQueue и сортирует каждый бакет по
    // (sortingLayer, sortingOrder, depthKey, instantiate-index). depthKey зависит
    // от Camera::transparencySortMode (Default: position.z; CustomAxis:
    // dot(pos.xy, axis)). objIndex-tiebreak (позиция владельца в m_Objects) →
    // детерминированный порядок: равные ключи сохраняют instantiate-порядок (как
    // прежний stable_sort по m_Objects).
    //
    // BACKWARD COMPAT: материалы дефолтятся в RenderQueue 3000 (Transparent), и
    // объекты без рендерера трактуются как Transparent - существующие 2D-сцены
    // идут в transparent-бакет, поведение как раньше (depth чистится во frame-
    // start, ztest-only без zwrite = no-op для sprite-шейдера с baked zwrite off).
    Graphics::BaseCamera* cam   = Graphics::MainCamera();
    auto*                 device = Graphics::CurrentDevice();
    const float           renderAlpha = Graphics::RenderAlpha();
    const auto mode = cam ? cam->transparencySortMode
                          : Graphics::BaseCamera::TransparencySortMode::Default;
    const Vec2 axis = cam ? cam->transparencySortAxis : Vec2{ 0.0f, 1.0f };
    const int  kOpaqueCutoff = 2500;  // Unity-style: >=2500 = Transparent

    auto depthKey = [&](const GameObject* g) -> float {
        const Vec3 p = g->transform.position();
        return (mode == Graphics::BaseCamera::TransparencySortMode::CustomAxis)
                   ? (p.x * axis.x + p.y * axis.y) : p.z;
    };

    // --- Сбор (без per-object вектора: ForEachComponent + inline dynamic_cast) ---
    // RItem.obj / OItem.obj - индекс владельца в m_Objects (tiebreak = instantiate).
    struct RItem { Renderer* r; int obj; };
    struct OItem { GameObject* go; int layer; int order; int obj; };
    std::vector<RItem> opaqueR, transparentR;
    std::vector<OItem> preObjs, opaqueObjs, transparentObjs;
    const std::size_t n = m_Objects.size();
    opaqueR.reserve(n); transparentR.reserve(n);
    preObjs.reserve(n); opaqueObjs.reserve(n); transparentObjs.reserve(n);

    int oi = -1;
    for (const auto& o : m_Objects) {
        ++oi;
        if (!o->IsAlive()) continue;
        GameObject* go = o.get();

        // OnRender-бакет объекта = min RenderQueue его рендереров (нет рендереров →
        // 3000 Transparent, как прежний renderQueueOf). keyLayer/keyOrder - от
        // первого рендерера (для сорта OnRender/OnPreRender legacy-объектов).
        int  objMinQueue = 3000;
        int  keyLayer = 0, keyOrder = 0;
        bool firstRenderer = true;
        go->ForEachComponent([&](Component& c) {
            auto* r = dynamic_cast<Renderer*>(&c);
            if (!r) return;
            const int q = r->RenderQueue();
            objMinQueue = firstRenderer ? q : std::min(objMinQueue, q);
            // keyLayer/keyOrder для сорта legacy OnRender/OnPreRender-объектов:
            // ДЕТЕРМИНИРОВАННО берём минимальную пару (sortingLayer, sortingOrder)
            // среди ВСЕХ рендереров объекта - не зависит от порядка обхода
            // unordered_map (объект с несколькими рендерерами иначе сортировался
            // бы непредсказуемо между запусками).
            if (firstRenderer || r->sortingLayer < keyLayer ||
                (r->sortingLayer == keyLayer && r->sortingOrder < keyOrder)) {
                keyLayer = r->sortingLayer;
                keyOrder = r->sortingOrder;
            }
            firstRenderer = false;
            if (r->enabled) (q < kOpaqueCutoff ? opaqueR : transparentR).push_back({ r, oi });
        });

        const OItem item{ go, keyLayer, keyOrder, oi };
        preObjs.push_back(item);
        (objMinQueue < kOpaqueCutoff ? opaqueObjs : transparentObjs).push_back(item);
    }

    auto lessR = [&](const RItem& a, const RItem& b) {
        if (a.r->sortingLayer != b.r->sortingLayer) return a.r->sortingLayer < b.r->sortingLayer;
        if (a.r->sortingOrder != b.r->sortingOrder) return a.r->sortingOrder < b.r->sortingOrder;
        const float da = depthKey(a.r->gameObject), db = depthKey(b.r->gameObject);
        if (da != db) return da < db;
        return a.obj < b.obj;   // tiebreak: instantiate-порядок
    };
    auto lessO = [&](const OItem& a, const OItem& b) {
        if (a.layer != b.layer) return a.layer < b.layer;
        if (a.order != b.order) return a.order < b.order;
        const float da = depthKey(a.go), db = depthKey(b.go);
        if (da != db) return da < db;
        return a.obj < b.obj;
    };
    std::stable_sort(opaqueR.begin(),         opaqueR.end(),         lessR);
    std::stable_sort(transparentR.begin(),    transparentR.end(),    lessR);
    std::stable_sort(preObjs.begin(),         preObjs.end(),         lessO);
    std::stable_sort(opaqueObjs.begin(),      opaqueObjs.end(),      lessO);
    std::stable_sort(transparentObjs.begin(), transparentObjs.end(), lessO);

    // RenderContext медиирует sprite-батч (m_Batch) и мировой line-батч
    // (m_SceneLineBatch). Debug-overlay (m_LineBatch) - отдельно, флаш последним.
    Graphics::RenderContext ctx(m_Batch, m_SceneLineBatch, device, cam, renderAlpha);

    // --- OnPreRender (legacy фоновый direct-draw; БЕЗ тайлмапа) ---------------
    for (const auto& it : preObjs) it.go->OnPreRender();

    // --- Pass 1: OPAQUE (ztest + zwrite, front-to-back) ----------------------
    if (device) {
        RHI::DepthState ds;
        ds.testEnabled  = true;
        ds.writeEnabled = true;
        ds.compare      = RHI::CompareOp::LessEqual;
        device->SetDepthState(ds);
    }
    ctx.BeginPass();
    for (const auto& it : opaqueR) it.r->Render(ctx);
    ctx.EndPass();
    for (const auto& it : opaqueObjs) it.go->OnRender();

    // Scene-color grab: снимок opaque-цвета МЕЖДУ Pass1 и Pass2 (refraction-вода
    // сэмплит то, что нарисовано ЗА ней). Callback ставит Application.
    if (m_OnAfterOpaque) m_OnAfterOpaque();

    // --- Pass 2: TRANSPARENT (ztest only, back-to-front) ---------------------
    if (device) {
        RHI::DepthState ds;
        ds.testEnabled  = true;
        ds.writeEnabled = false;     // painter-sort правит, в depth не пишем
        ds.compare      = RHI::CompareOp::LessEqual;
        device->SetDepthState(ds);
    }
    ctx.BeginPass();
    for (const auto& it : transparentR) it.r->Render(ctx);
    ctx.EndPass();
    for (const auto& it : transparentObjs) it.go->OnRender();  // Canvas UI рисуется здесь, поверх сцены

    // --- Pass 3: UI / overlay (depth off) ------------------------------------
    // Debug::-overlay (m_LineBatch, открыт в Update) флашится ПОСЛЕДНИМ - поверх
    // всего. Мировые линии/шейпы (m_SceneLineBatch) уже слиты в своих бакетах.
    if (device) {
        RHI::DepthState ds;
        ds.testEnabled  = false;
        ds.writeEnabled = false;
        device->SetDepthState(ds);
    }
    m_LineBatch.End();
    Debug::SetCurrent(nullptr);
}

bool Scene::NeedsSceneColorGrab() const {
    // Любой рендерер с material->GrabsSceneColor() (refraction) - не только спрайт.
    for (const auto& o : m_Objects) {
        if (!o->IsAlive()) continue;
        bool found = false;
        o->ForEachComponent([&](const Component& c) {
            if (found) return;
            if (auto* r = dynamic_cast<const Renderer*>(&c))
                if (r->material && r->material->GrabsSceneColor()) found = true;
        });
        if (found) return true;
    }
    return false;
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
