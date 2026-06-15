#include "Fire2D/Scene/Scene.h"
#include "Fire2D/Scene/SpriteRenderer.h"
#include "Fire2D/Scene/LineRenderer.h"
#include "Fire2D/Scene/ShapeRenderer.h"
#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Sprite.h"
#include "Fire2D/Debug/Debug.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/RHI/DepthState.h"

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
    // Unity-like 3D-backed pipeline (Phase 1) - 3-bucket pass:
    //   1. Opaque       (renderQueue < 2500) - ztest + zwrite, front-to-back
    //   2. Transparent  (renderQueue >= 2500) - ztest only, back-to-front
    //   3. UI / overlay - depth off (Canvas, LineBatch debug)
    //
    // Sort: 3-уровневая (sortingLayer, sortingOrder, depth-key). Depth-key
    // зависит от Camera::transparencySortMode:
    //   Default    - transform.position.z (sort-axis)
    //   CustomAxis - dot(pos.XY(), camera.transparencySortAxis); типично (0,1)
    //                для top-down (объект "ниже" по экрану = ближе → поверх).
    // Stable_sort: равные ключи сохраняют instantiate-порядок (Unity semantics).
    //
    // BACKWARD COMPAT: default Material::renderQueue = 3000 (Transparent), и
    // объекты без material/SpriteRenderer тоже трактуются как Transparent. ВСЕ
    // существующие 2D-сцены → transparent bucket → старое поведение байт-в-байт
    // (depth buffer чистится во frame-start, ztest-only без zwrite = no-op).
    Graphics::BaseCamera* cam = Graphics::MainCamera();
    const auto mode = cam ? cam->transparencySortMode
                          : Graphics::BaseCamera::TransparencySortMode::Default;
    const Vec2 axis = cam ? cam->transparencySortAxis : Vec2{ 0.0f, 1.0f };

    auto depthKey = [&](const GameObject& obj) -> float {
        const Vec3 p = obj.transform.position();
        if (mode == Graphics::BaseCamera::TransparencySortMode::CustomAxis) {
            return p.x * axis.x + p.y * axis.y;
        }
        return p.z;
    };
    auto sortOrderOf = [](const GameObject& obj) -> int {
        if (auto* sr = obj.GetComponent<SpriteRenderer>()) return sr->sortingOrder;
        return 0;
    };
    // Effective renderQueue для object'а. SpriteRenderer.material - первичный
    // источник. Объекты без custom material (или без SpriteRenderer вообще -
    // Tilemap, ShapeRenderer, etc.) дефолтятся в Transparent (3000).
    auto renderQueueOf = [](const GameObject& obj) -> int {
        if (auto* sr = obj.GetComponent<SpriteRenderer>()) {
            if (sr->material) return sr->material->RenderQueue();
        }
        return 3000;  // Unity Transparent default
    };
    const int kOpaqueCutoff = 2500;  // Unity-style: >=2500 = Transparent

    // Partition - stable - сохраняет instantiate-порядок для stable_sort'а.
    std::vector<GameObject*> opaqueObjs, transparentObjs;
    opaqueObjs.reserve(m_Objects.size());
    transparentObjs.reserve(m_Objects.size());
    for (const auto& o : m_Objects) {
        if (!o->IsAlive()) continue;
        if (renderQueueOf(*o) < kOpaqueCutoff) opaqueObjs.push_back(o.get());
        else                                   transparentObjs.push_back(o.get());
    }

    // Sort:
    //   Opaque       - front-to-back (lower depthKey first). Под ortho - совпадает
    //                  с existing transparent-сортом; под perspective - LOW z =
    //                  ближе к камере, рисуется первым.
    //   Transparent  - back-to-front (existing painter-sort, не изменилось).
    auto cmpTransparent = [&](const GameObject* a, const GameObject* b) {
        if (a->sortingLayer != b->sortingLayer) return a->sortingLayer < b->sortingLayer;
        const int oa = sortOrderOf(*a), ob = sortOrderOf(*b);
        if (oa != ob) return oa < ob;
        return depthKey(*a) < depthKey(*b);
    };
    // Opaque: front-to-back - меньший z раньше под Ortho-конвенцией (negative-Z
    // forward). Для perspective (eye→target взгляд, near-z>far-z по depth-key
    // через position.z) тот же знак. Phase 1 - чистая 2D с z=0, поведение
    // идентично transparent.
    auto cmpOpaque = [&](const GameObject* a, const GameObject* b) {
        if (a->sortingLayer != b->sortingLayer) return a->sortingLayer < b->sortingLayer;
        const int oa = sortOrderOf(*a), ob = sortOrderOf(*b);
        if (oa != ob) return oa < ob;
        return depthKey(*a) < depthKey(*b);
    };
    std::stable_sort(opaqueObjs.begin(),      opaqueObjs.end(),      cmpOpaque);
    std::stable_sort(transparentObjs.begin(), transparentObjs.end(), cmpTransparent);

    auto* device = Graphics::CurrentDevice();

    // LineBatch уже открыт в Scene::Update - Debug:: и LineRenderer'ы
    // могут писать сюда из любой фазы update/render. Закроется в UI-фазе.

    // --- Helper: SpriteBatch проход по bucket'у --------------------------
    const float renderAlpha = Graphics::RenderAlpha();
    auto drawSprites = [&](const std::vector<GameObject*>& objs) {
        m_Batch.Begin();
        for (const auto* obj : objs) {
            auto* sr = obj->GetComponent<SpriteRenderer>();
            if (!sr || !sr->enabled || !sr->texture) continue;

            // Vec3 - z carries для Unity-like 3D pipeline (opaque depth-sort,
            // perspective camera, voxel module). Под legacy 2D z=0 - визуально
            // идентично прежнему поведению.
            const Vec3 wpos = obj->RenderPosition(renderAlpha);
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
            s.excludeFromPostFx   = sr->excludeFromPostFx;
            s.occluderAlphaTest   = sr->occluderAlphaTest;
            s.material            = sr->material;
            m_Batch.Draw(s);
        }
        m_Batch.End();
    };

    // OnPreRender (Tilemap, parallax, фоны) - ДО bucket'ов. Эти renderer'ы
    // прежде рисовались под спрайтами через OnPreRender; partitioning по queue
    // ломал бы их порядок (Tilemap по дефолту renderQueue=3000 → transparent
    // bucket → рисовался бы ПОСЛЕ opaque sprites, что неверно). Сохраняем
    // legacy-семантику фоновой фазы.
    //
    // ВАЖНО: вызываем в Unity-порядке (sortingLayer, sortingOrder, depthKey/Z) -
    // тем же cmp, что и bucket'ы. Это direct-draw'еры (Tilemap/parallax/тайлы),
    // которые сами рисуют в OnPreRender и НЕ проходят сортировку бакетов; без
    // упорядочивания они красят друг друга в instantiate-порядке. (Регрессия:
    // 3-bucket-рефактор убрал прежнюю in-place сортировку m_Objects, из-за чего
    // непрозрачный фон, инстанцированный ПОЗЖЕ тайлов, перекрывал их.) Сортируем
    // локальную вьюху - m_Objects не мутируем.
    std::vector<GameObject*> preObjs;
    preObjs.reserve(m_Objects.size());
    for (const auto& o : m_Objects) {
        if (o->IsAlive()) preObjs.push_back(o.get());
    }
    std::stable_sort(preObjs.begin(), preObjs.end(), cmpTransparent);
    for (auto* obj : preObjs) {
        obj->OnPreRender();
    }

    // --- Pass 1: OPAQUE (ztest + zwrite, front-to-back) ------------------
    // Под текущими материалами (все renderQueue=3000=Transparent) opaque bucket
    // пуст для существующих 2D-сцен - drawSprites=no-op, OnRender тоже не
    // фаерится из opaque-бакета. SetDepthState - mechanism для будущих opaque
    // материалов; baked pipeline-state перекроет на ApplyPass, поэтому
    // нынешние шейдеры (zwrite off baked) видят transparent-семантику.
    if (device) {
        RHI::DepthState ds;
        ds.testEnabled  = true;
        ds.writeEnabled = true;
        ds.compare      = RHI::CompareOp::LessEqual;
        device->SetDepthState(ds);
    }
    drawSprites(opaqueObjs);
    for (auto* obj : opaqueObjs) {
        if (auto* lr = obj->GetComponent<LineRenderer>()) {
            if (lr->enabled && !lr->points.empty()) {
                m_LineBatch.AddPolyline(lr->points.data(), lr->points.size(),
                                         lr->color, lr->thickness, lr->closed,
                                         lr->join, lr->miterLimit, lr->roundSegments);
            }
        }
        if (auto* sr = obj->GetComponent<ShapeRenderer>()) sr->RenderTo(m_LineBatch);
        obj->OnRender();
    }

    // Scene-color grab: снимок opaque-цвета МЕЖДУ Pass1 и Pass2, чтобы
    // transparent refraction-шейдеры (water) сэмплили то, что нарисовано ЗА
    // ними. Callback ставит Application (только когда на сцене есть material с
    // grabsSceneColor И сцена идёт через offscreen-RT); он блитит scene-RT в
    // grab-RT, ребиндит scene-RT и регистрирует grab как `_SceneColor`.
    if (m_OnAfterOpaque) m_OnAfterOpaque();

    // --- Pass 2: TRANSPARENT (ztest only, back-to-front) -----------------
    if (device) {
        RHI::DepthState ds;
        ds.testEnabled  = true;
        ds.writeEnabled = false;     // не пишем в depth - painter-sort правит
        ds.compare      = RHI::CompareOp::LessEqual;
        device->SetDepthState(ds);
    }
    drawSprites(transparentObjs);
    for (auto* obj : transparentObjs) {
        if (auto* lr = obj->GetComponent<LineRenderer>()) {
            if (lr->enabled && !lr->points.empty()) {
                m_LineBatch.AddPolyline(lr->points.data(), lr->points.size(),
                                         lr->color, lr->thickness, lr->closed,
                                         lr->join, lr->miterLimit, lr->roundSegments);
            }
        }
        if (auto* sr = obj->GetComponent<ShapeRenderer>()) sr->RenderTo(m_LineBatch);
        obj->OnRender();
    }

    // --- Pass 3: UI / Overlay (depth off) -------------------------------
    // LineBatch debug overlay + любой Canvas-рендер которые вызывают device
    // напрямую. Под этим pass'ом любая UI-геометрия видна без depth-confuse'а.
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
    for (const auto& o : m_Objects) {
        if (!o->IsAlive()) continue;
        if (auto* sr = o->GetComponent<SpriteRenderer>())
            if (sr->material && sr->material->GrabsSceneColor()) return true;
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
