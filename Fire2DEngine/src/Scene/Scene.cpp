#include "Fire2D/Scene/Scene.h"
#include "Fire2D/Scene/Behaviour.h"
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

    // --- Update phase --------------------------------------------------------
    // Менеджер тикает Behaviour'ы (с OnStart перед первым OnUpdate); затем
    // ходим по GameObject'ам для их OnStart/OnUpdate и не-Behaviour-компонентов
    // (чистый Component без IEnabled - всегда тикает; legacy fallback-путь).
    m_BehaviourMgr.Tick(dt);

    for (auto& obj : m_Objects) {
        if (!obj->IsAlive()) continue;
        // Inactive GameObject (SetActive(false), Unity-parity) - ни OnStart, ни
        // OnUpdate. Менеджеры Behaviour'ов уже не содержат регистраций таких
        // объектов (cascade unregister'нул на SetActive(false)) - hot loop их не
        // видит. Здесь мы gate'им GameObject::OnUpdate и fallback-Component'ы.
        if (!obj->IsActiveInHierarchy()) continue;

        // OnStart вызывается ровно один раз перед первым OnUpdate.
        if (!obj->m_Started) {
            obj->OnStart();
            obj->m_Started = true;
        }

        // Чистый Component (НЕ Behaviour) - всегда тикает, dynamic_cast
        // отбрасывает Behaviour'ы (их уже отработал менеджер выше). Это
        // fallback для legacy-Component'ов вроде ContentSizeFitter (без
        // IEnabled-mixin).
        obj->ForEachComponent([dt](Component& c) {
            // Skip Behaviour - уже отработан BehaviourManager'ом.
            if (dynamic_cast<Behaviour*>(&c)) return;
            // Skip любого IEnabled-mixin'а в disabled-состоянии (на случай
            // будущего Component'а, прямо реализующего IEnabled без Behaviour).
            if (auto* e = dynamic_cast<IEnabled*>(&c); e && !e->IsEnabled()) return;
            if (!c.m_Started) {
                c.OnStart();
                c.m_Started = true;
            }
            c.OnUpdate(dt);
        });
        obj->OnUpdate(dt);
    }

    // --- LateUpdate phase ----------------------------------------------------
    // Гарантирует, что camera и другие "следователи" видят финальные позиции
    // объектов этого кадра.
    m_LateBehaviourMgr.Tick(dt);

    for (auto& obj : m_Objects) {
        if (!obj->IsAlive() || !obj->m_Started) continue;
        if (!obj->IsActiveInHierarchy()) continue;
        obj->ForEachComponent([dt](Component& c) {
            if (dynamic_cast<Behaviour*>(&c)) return;  // отработан менеджером
            if (auto* e = dynamic_cast<IEnabled*>(&c); e && !e->IsEnabled()) return;
            c.OnLateUpdate(dt);
        });
        obj->OnLateUpdate(dt);
    }

    PurgeDestroyed();
}

void Scene::FixedUpdate(float dt) {
    // Порядок Fixed-фазы ОБРАТНЫЙ Update/LateUpdate: сначала GameObject script,
    // потом Components/Behaviour'ы. Это Unity-like "script sets velocity →
    // physics-like component applies". Без этого KinematicBody2D::OnFixedUpdate
    // (component) применил бы velocity которую Player::OnFixedUpdate (GameObject)
    // ещё не задал в этом step'е - получили бы 1-frame lag по input'у.
    for (auto& obj : m_Objects) {
        if (!obj->IsAlive() || !obj->m_Started) continue;
        if (!obj->IsActiveInHierarchy()) continue;
        obj->OnFixedUpdate(dt);  // script first (sets velocity / pending state)

        // Чистый Component (НЕ Behaviour) - тоже тикает в Fixed-фазе fallback'ом
        // (gate'ится через m_Started, как было раньше).
        obj->ForEachComponent([dt](Component& c) {
            if (dynamic_cast<Behaviour*>(&c)) return;
            if (auto* e = dynamic_cast<IEnabled*>(&c); e && !e->IsEnabled()) return;
            if (c.m_Started) c.OnFixedUpdate(dt);
        });
    }
    // Behaviour'ы - в менеджере (Tick'аются после GameObject'ов).
    m_FixedBehaviourMgr.Tick(dt);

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
    // RendererManager хранит ВСЕ enabled-рендереры. Перед сортом - Compact()
    // чтобы убрать lazy-null слоты от SetEnabled(false)/Destroy в текущем тике.
    // Disabled-рендереры физически отсутствуют в Active() - не нужно их
    // ни читать, ни проверять enabled-флаг.
    m_RendererMgr.Compact();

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

    // Индекс владельца в m_Objects - tiebreak (instantiate-порядок). Делаем
    // O(N) map указатель→индекс один раз; для сцен в десятки тысяч объектов
    // лучше чем O(N²) std::find в каждом lessR. unordered_map -> небольшой
    // overhead, но N мал и hot path - sort, не build.
    struct RItem { Renderer* r; int obj; };
    struct OItem { GameObject* go; int layer; int order; int obj; };
    std::vector<RItem> opaqueR, transparentR;
    std::vector<OItem> preObjs, opaqueObjs, transparentObjs;
    const std::size_t n = m_Objects.size();
    opaqueR.reserve(n); transparentR.reserve(n);
    preObjs.reserve(n); opaqueObjs.reserve(n); transparentObjs.reserve(n);

    // Map GameObject* → индекс в m_Objects (для obj-tiebreak).
    // (Альтернатива: pre-scan m_Objects и забить obj-индексы в GameObject*
    //  напрямую - но менять GameObject API ради этого избыточно).
    auto indexOf = [&](const GameObject* g) -> int {
        for (std::size_t i = 0; i < m_Objects.size(); ++i) {
            if (m_Objects[i].get() == g) return static_cast<int>(i);
        }
        return -1;
    };

    // --- Сбор рендереров: одна проходка по m_RendererMgr.Active() -----------
    // partition'им по RenderQueue (Opaque/Transparent). enabled-checks нет:
    // disabled-рендереры физически НЕ в Active() (manager-based dispatch).
    // Inactive GameObject'ы (SetActive(false)) тоже физически отсутствуют -
    // cascade unregister'нул их Renderer'ы. Но safety-net на случай если
    // что-то осталось (free-floating, manual register, и т.п.).
    for (Renderer* r : m_RendererMgr.Active()) {
        if (!r) continue;        // lazy-null после Compact не должно быть, но safety
        if (!r->gameObject || !r->gameObject->IsAlive()) continue;
        if (!r->gameObject->IsActiveInHierarchy()) continue;
        const int q  = r->RenderQueue();
        const int oi = indexOf(r->gameObject);
        (q < kOpaqueCutoff ? opaqueR : transparentR).push_back({ r, oi });
    }

    // --- Сбор GameObject-bucket'ов для OnPreRender/OnRender (legacy-objects) -
    // Для каждого объекта: минимальный RenderQueue по его рендерерам (нет
    // рендереров → 3000 Transparent), keyLayer/keyOrder = детерминированно
    // минимальная пара (sortingLayer, sortingOrder) ВСЕХ рендереров объекта.
    int oi = -1;
    for (const auto& o : m_Objects) {
        ++oi;
        if (!o->IsAlive()) continue;
        if (!o->IsActiveInHierarchy()) continue;
        GameObject* go = o.get();

        int  objMinQueue = 3000;
        int  keyLayer = 0, keyOrder = 0;
        bool firstRenderer = true;
        go->ForEachComponent([&](Component& c) {
            auto* r = dynamic_cast<Renderer*>(&c);
            if (!r) return;
            // Disabled-рендереры исключаются и из keyLayer/keyOrder
            // композиции (они не участвуют в проходе).
            if (!r->IsEnabled()) return;
            const int q = r->RenderQueue();
            objMinQueue = firstRenderer ? q : std::min(objMinQueue, q);
            if (firstRenderer || r->sortingLayer < keyLayer ||
                (r->sortingLayer == keyLayer && r->sortingOrder < keyOrder)) {
                keyLayer = r->sortingLayer;
                keyOrder = r->sortingOrder;
            }
            firstRenderer = false;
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
    // Inactive объекты пропускаются (их Renderer'ы не в Active() и не рисуются).
    for (const auto& o : m_Objects) {
        if (!o->IsAlive() || !o->IsActiveInHierarchy()) continue;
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
        if (obj->IsAlive()) {
            UnregisterComponentsFromManagers(obj.get());
            obj->OnDestroy();
        }
    }
    m_Objects.clear();
    m_Pending.clear();
    // Defensive cleanup - менеджеры должны быть пусты после unregister'ов,
    // но reset на случай если что-то остаётся (e.g. free-floating регистрации).
    m_BehaviourMgr.Clear();
    m_FixedBehaviourMgr.Clear();
    m_LateBehaviourMgr.Clear();
    m_RendererMgr.Clear();
}

void Scene::FlushPending() {
    for (auto& p : m_Pending) m_Objects.push_back(std::move(p));
    m_Pending.clear();
}

void Scene::UnregisterComponentsFromManagers(GameObject* go) {
    if (!go) return;
    go->ForEachComponent([this](Component& c) {
        if (auto* b = dynamic_cast<Behaviour*>(&c)) {
            // IsActiveAndEnabled = m_Enabled && GameObject->IsActiveInHierarchy().
            // На inactive GameObject cascade уже фаернул OnDisable + Unregister
            // (m_Registered=false), - НЕ фаерим повторно (Unity-parity: один
            // OnDisable за переход). На активных enabled - фаерим как раньше.
            if (b->IsActiveAndEnabled()) b->OnDisable();
            // SetEnabled(false) бы дёрнул OnDisable - но мы вручную,
            // т.к. объект сейчас destroying и mgr-нонe-null lookup
            // должен идти напрямую.
            m_BehaviourMgr.Unregister(b);
            m_LateBehaviourMgr.Unregister(b);
            m_FixedBehaviourMgr.Unregister(b);
        } else if (auto* r = dynamic_cast<Renderer*>(&c)) {
            if (r->IsActiveAndEnabled()) r->OnDisable();
            m_RendererMgr.Unregister(r);
        }
    });
}

void Scene::PurgeDestroyed() {
    m_Objects.erase(
        std::remove_if(m_Objects.begin(), m_Objects.end(),
            [this](const std::shared_ptr<GameObject>& o) {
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

                    // Unregister Behaviour/Renderer компоненты из менеджеров
                    // (+ фаер OnDisable) ПЕРЕД OnDestroy самого GameObject'а.
                    UnregisterComponentsFromManagers(o.get());

                    o->OnDestroy();
                    return true;
                }
                return false;
            }),
        m_Objects.end());
}

} // namespace Fire2D
