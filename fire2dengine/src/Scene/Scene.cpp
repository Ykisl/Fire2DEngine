#include "ForwardLightGrid.h"
#include "Fire2D/Scene/Scene.h"
#include "Fire2D/Core/ProfileScope.h"
#include "Fire2D/Scene/Behaviour.h"
#include "Fire2D/Scene/Camera.h"
#include "Fire2D/Scene/Light.h"
#include "Fire2D/Scene/Volume.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/UI/SDFTextBatch.h"
#include "Fire2D/Graphics/LightConstants.h"
#include "Fire2D/Graphics/ReflectionProbe.h"
#include "Fire2D/Scene/IEnabled.h"
#include "Fire2D/Scene/Renderer.h"
#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/RenderContext.h"
#include "Fire2D/Debug/Debug.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/RHI/DepthState.h"

#include "Fire2D/Math/Frustum.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <unordered_map>
#include <vector>

namespace Fire2D {
using namespace Math;

Scene::Scene(uint32_t batchSize) : m_Batch(batchSize) {
    // Debug:: копится из OnUpdate - до очистки кадра: без промежуточных сбросов.
    m_LineBatch.SetDeferred(true);
}
Scene::~Scene() = default;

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
    RenderWithLighting(nullptr);
}

void Scene::RenderWithLighting(const Graphics::LightConstantsLayout* lighting) {
    // Unity-like единый sorted Renderer-проход (см. Renderer.h / RenderContext.h):
    //   1. Opaque       (RenderQueue < 2500) - ztest+zwrite, front-to-back.
    //   2. Transparent  (RenderQueue >= 2500) - ztest-only, back-to-front.
    //   3. UI / overlay (depth off) - Debug:: line-overlay флашится ПОСЛЕДНИМ.
    //
    // RendererManager хранит ВСЕ enabled-рендереры. Перед сортом - Compact()
    // чтобы убрать lazy-null слоты от SetEnabled(false)/Destroy в текущем тике.
    // Disabled-рендереры физически отсутствуют в Active() - не нужно их
    // ни читать, ни проверять enabled-флаг.
    //
    // Legacy GameObject::OnRender/OnPreRender были удалены - всё рисующее теперь
    // Renderer-subclass (SpriteRenderer/LineRenderer/MeshRenderer/CanvasRenderer/
    // TilemapRenderer/ParticleSystemRenderer/...). Никакого bucket-обхода по
    // m_Objects: Scene::Render итерирует ровно m_RendererMgr.Active().
    m_RendererMgr.Compact();

    Graphics::BaseCamera* cam   = Graphics::MainCamera();
    auto*                 device = Graphics::CurrentDevice();
    const float           renderAlpha = Graphics::RenderAlpha();
    using TSM = Graphics::BaseCamera::TransparencySortMode;
    const Vec2 axis = cam ? cam->transparencySortAxis : Vec2{ 0.0f, 1.0f };
    const int  kOpaqueCutoff = 2500;  // Unity-style: >=2500 = Transparent

    // Transparency sort mode (Unity-parity). Default резолвится по проекции
    // камеры: Perspective-камера → Perspective, Ortho → Orthographic.
    TSM mode = cam ? cam->transparencySortMode : TSM::Default;
    if (mode == TSM::Default) {
        mode = (cam && cam->projectionType
                       == Graphics::BaseCamera::ProjectionType::Perspective)
               ? TSM::Perspective : TSM::Orthographic;
    }
    const Vec3 camPos = cam ? cam->Position() : Vec3{ 0.0f, 0.0f, 0.0f };
    const Vec3 fwd    = cam ? cam->Forward()  : Vec3{ 0.0f, 0.0f, -1.0f };

    // Освещение кадра: Light-компоненты + ambient -> LightConstants (b3) для
    // освещаемых шейдеров. Пустая сцена - только ambient. Без device - no-op.
    const bool cull = cam && cam->frustumCulling;
    const Math::Frustum frustum = cull ? cam->ViewFrustum() : Math::Frustum{};
    RenderStats stats;
    m_LightMgr.Compact();
    Graphics::ReflectionBinding reflections;
    std::shared_ptr<Graphics::Texture> previousGrid;
    bool boundGrid = false;
    if (device && lighting) {
        Graphics::UploadLightConstants(*lighting);
    } else if (device) {
        const auto& lights = m_LightMgr.Active();
        const bool automatic = lightingPath == LightingPath::Automatic;
        const bool tryGrid = cam && lightingPath != LightingPath::Forward &&
            (!automatic || lights.size() > Graphics::kMaxLights) &&
            device->SupportsTextureFormat(RHI::PixelFormat::RGBA32F);
        if (tryGrid && !m_LightGrid) m_LightGrid = std::make_unique<ForwardLightGrid>();
        auto constants=BuildViewLights(lights,renderSettings,camPos,renderAlpha,
            &m_ShadowFrame,cull ? &frustum : nullptr,&stats,tryGrid ? m_LightGrid.get() : nullptr);
        if (tryGrid && (!automatic || stats.droppedLights > 0)) {
            if (auto texture = m_LightGrid->Build(*cam,lightingPath==LightingPath::Reference,stats,constants)) {
                previousGrid = Graphics::GlobalTexture("_ForwardLights");
                Graphics::SetGlobalTexture("_ForwardLights",std::move(texture));
                boundGrid = true;
            }
        }
        reflections.Bind(renderSettings,constants);
        Graphics::UploadLightConstants(constants);
    }

    // depthKey по ЦЕНТРУ рендерера в world (camera-relative, как в Unity - НЕ
    // сырой position.z). Знак: БЛИЖЕ к камере = БОЛЬШЕ key = рисуется ПОЗЖЕ
    // (поверх), painter back-to-front. Для дефолтной ortho-камеры (forward=-Z)
    // Orthographic-ветка = ровно center.z (бит-в-бит прежнее 2D-поведение).
    auto depthKey = [&](const GameObject* g) -> float {
        const Vec3 p = g->transform.position();
        switch (mode) {
            case TSM::Perspective: {
                const Vec3 d{ p.x - camPos.x, p.y - camPos.y, p.z - camPos.z };
                return -std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            }
            case TSM::CustomAxis:
                return p.x * axis.x + p.y * axis.y;        // dot(center.xy, axis)
            case TSM::Orthographic:
            default:
                return -(p.x * fwd.x + p.y * fwd.y + p.z * fwd.z);  // -dot(center, viewDir)
        }
    };

    // Индекс владельца в m_Objects - tiebreak (instantiate-порядок). Карта
    // указатель→индекс строится один раз за Render: O(N) вместо поиска по
    // m_Objects на каждый рендерер (O(N²) на сценах в тысячи объектов).
    struct RItem { Renderer* r; int obj; float depth; };   // depth - depthKey владельца (один раз, не в сравнении)
    std::vector<RItem> opaqueR, transparentR;
    const std::size_t n = m_Objects.size();
    opaqueR.reserve(n); transparentR.reserve(n);

    std::unordered_map<const GameObject*, int> objIndex;
    objIndex.reserve(n);
    for (std::size_t i = 0; i < n; ++i) objIndex.emplace(m_Objects[i].get(), static_cast<int>(i));
    auto indexOf = [&](const GameObject* g) -> int {
        const auto it = objIndex.find(g);
        return it != objIndex.end() ? it->second : -1;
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
        // Per-camera culling (Unity Camera.cullingMask). cam == рендеримая камера
        // (инвариант RenderPipeline). Null cam (headless / нет MainCamera) ->
        // cam && короткозамыкается -> рисуем всё. Дефолтная маска Everything() ->
        // Includes() всегда true -> continue не срабатывает (byte-identical).
        // Includes bounds-guard'ит renderLayer вне [0,31] (мусор -> не виден).
        if (cam && !cam->cullingMask.Includes(r->renderLayer)) continue;
        // ShadowsOnly (Unity): только в карте теней, сам не рисуется.
        if (r->shadowCastingMode == ShadowCastingMode::ShadowsOnly) continue;
        // Frustum culling: целиком вне пирамиды - не рисуем. nullopt (UI,
        // immediate-mode) - границ нет, рисуется всегда.
        if (cull) {
            const std::optional<Math::Bounds> b = r->WorldBounds();
            if (b && !frustum.Intersects(*b)) { ++stats.frustumCulled; continue; }
        }
        ++stats.rendered;
        const int q  = r->RenderQueue();
        const int oi = indexOf(r->gameObject);
        (q < kOpaqueCutoff ? opaqueR : transparentR).push_back({ r, oi, depthKey(r->gameObject) });
    }

    auto lessR = [&](const RItem& a, const RItem& b) {
        if (a.r->sortingLayer != b.r->sortingLayer) return a.r->sortingLayer < b.r->sortingLayer;
        if (a.r->sortingOrder != b.r->sortingOrder) return a.r->sortingOrder < b.r->sortingOrder;
        if (a.depth != b.depth) return a.depth < b.depth;
        return a.obj < b.obj;   // tiebreak: instantiate-порядок
    };
    std::stable_sort(opaqueR.begin(),      opaqueR.end(),      lessR);
    std::stable_sort(transparentR.begin(), transparentR.end(), lessR);
    m_LastRenderStats = stats;

    // RenderContext медиирует sprite-батч (m_Batch) и мировой line-батч
    // (m_SceneLineBatch). Debug-overlay (m_LineBatch) - отдельно, флаш последним.
    if (!m_SceneTextBatch && device) {
        if (auto sh = Graphics::BuiltinShaders::SDFText(UI::VertexSDFTextLayout()))
            m_SceneTextBatch = std::make_unique<UI::SDFTextBatch>(
                std::make_shared<Graphics::Material>(sh), 2048);
    }
    Graphics::RenderContext ctx(m_Batch, m_SceneLineBatch, device, cam, renderAlpha,
                                m_SceneTextBatch.get());

    // --- Pass 1: OPAQUE (ztest + zwrite, front-to-back) ----------------------
    if (device) {
        RHI::DepthState ds;
        ds.testEnabled  = true;
        ds.writeEnabled = true;
        ds.compare      = RHI::CompareOp::LessEqual;
        device->SetDepthState(ds);
    }
    {
        FIRE2D_PROFILE_SCOPE("Opaque");
        ctx.BeginPass();
        for (const auto& it : opaqueR) it.r->Render(ctx);
        ctx.EndPass();
    }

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
    {
        FIRE2D_PROFILE_SCOPE("Transparent");
        ctx.BeginPass();
        for (const auto& it : transparentR) it.r->Render(ctx);
        ctx.EndPass();
    }

    // --- Pass 3: UI / overlay (depth off) ------------------------------------
    // Canvas/UI рисуется в Pass 2 как Renderer (CanvasRenderer queue=4000 -
    // выше transparent 3000). Здесь только финальный depth-off + Debug-overlay
    // flush. Мировые линии/шейпы (m_SceneLineBatch) уже слиты в своих бакетах.
    if (device) {
        RHI::DepthState ds;
        ds.testEnabled  = false;
        ds.writeEnabled = false;
        device->SetDepthState(ds);
    }
    m_LineBatch.End();
    if (boundGrid) Graphics::SetGlobalTexture("_ForwardLights",std::move(previousGrid));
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
            obj->m_InTeardown = true;
            UnregisterComponentsFromManagers(obj.get());
            obj->OnDestroy();
            obj->m_InTeardown = false;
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
    m_CameraMgr.Clear();
    m_LightMgr.Clear();
    m_VolumeMgr.Clear();
}

void Scene::FlushPending() {
    for (auto& p : m_Pending) m_Objects.push_back(std::move(p));
    m_Pending.clear();
}

void Scene::UnregisterComponentsFromManagers(GameObject* go) {
    if (!go) return;
    go->ForEachComponent([this](Component& c) {
        if (auto* b = dynamic_cast<Behaviour*>(&c)) {
            // OnDisable - если компонент был включён и зарегистрирован. Выключенный
            // cascade'ом (SetActive(false)) уже получил свой OnDisable + Unregister
            // (m_Registered=false) - повторно НЕ фаерим (Unity-parity: один
            // OnDisable за переход). По флагу, а не по IsActiveAndEnabled: родитель,
            // выключенный после Destroy() ребёнка, cascade до него не донёс
            // (уничтоженный уже не в его детях), а OnDisable ребёнку положен.
            if (b->m_Registered) b->OnDisable();
            // SetEnabled(false) бы дёрнул OnDisable - но мы вручную,
            // т.к. объект сейчас destroying и mgr-нонe-null lookup
            // должен идти напрямую.
            m_BehaviourMgr.Unregister(b);
            m_LateBehaviourMgr.Unregister(b);
            m_FixedBehaviourMgr.Unregister(b);
            b->m_Registered = false;
        } else if (auto* r = dynamic_cast<Renderer*>(&c)) {
            if (r->m_Registered) r->OnDisable();
            m_RendererMgr.Unregister(r);
            r->m_Registered = false;
        } else if (auto* cam = dynamic_cast<Camera*>(&c)) {
            m_CameraMgr.Unregister(cam);   // камера - не Behaviour/Renderer, нет OnDisable
        } else if (auto* light = dynamic_cast<Light*>(&c)) {
            m_LightMgr.Unregister(light);
        } else if (auto* volume = dynamic_cast<Volume*>(&c)) {
            m_VolumeMgr.Unregister(volume);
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
                    // В своём удалении объект видит свои компоненты (GetComponent).
                    o->m_InTeardown = true;
                    UnregisterComponentsFromManagers(o.get());

                    o->OnDestroy();
                    o->m_InTeardown = false;
                    return true;
                }
                return false;
            }),
        m_Objects.end());
}

} // namespace Fire2D
