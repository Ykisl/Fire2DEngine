#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Physics/Collider.h"
#include "Fire2D/Physics/Contact.h"
#include "Fire2D/Physics/UniformGrid.h"
#include "Fire2D/Scene/Component.h"
#include "Fire2D/Scene/GameObject.h"

#include <functional>
#include <limits>
#include <map>
#include <set>
#include <type_traits>
#include <vector>

namespace Fire2D {
using namespace Math;

class Collider;
class GameObject;

// Результат Raycast. Проверяй bool-оператором: `if (auto h = Physics::Raycast(...)) {}`.
struct FIRE2D_EXPORT RaycastHit {
    Collider*   collider   = nullptr;
    GameObject* gameObject = nullptr; // = collider->gameObject (удобство)
    Vec2        point      { 0.0f, 0.0f };
    Vec2        normal     { 0.0f, 0.0f };
    float       distance   = 0.0f;

    explicit operator bool() const { return collider != nullptr; }

    // Удобство: hit.As<Enemy>() или hit.As<SpriteRenderer>().
    // Для GameObject-наследников - dynamic_cast, для Component-наследников - GetComponent<T>().
    template<typename T>
    T* As() const {
        if constexpr (std::is_base_of_v<GameObject, T>)
            return dynamic_cast<T*>(gameObject);
        else if constexpr (std::is_base_of_v<Component, T>)
            return gameObject ? gameObject->template GetComponent<T>() : nullptr;
        else {
            static_assert(std::is_base_of_v<GameObject, T> || std::is_base_of_v<Component, T>,
                          "As<T>: T must derive from GameObject or Component");
            return nullptr;
        }
    }
};

// PhysicsWorld - одна на сцену. Управляет списком колайдеров,
// на каждый FixedUpdate делает broad+narrowphase и фаерит события.
class FIRE2D_EXPORT PhysicsWorld {
public:
    PhysicsWorld() = default;
    PhysicsWorld(const PhysicsWorld&)            = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    void Register(Collider* c);
    void Unregister(Collider* c);

    // Обнаружение пересечений + диспетчеризация OnTriggerEnter/Stay/Exit.
    // Вызывается Scene::FixedUpdate после OnFixedUpdate у объектов.
    // dt - fixed step (обычно 1/50). Используется для integrate forces для
    // Rigidbody2D объектов перед narrowphase.
    void Step(float dt);

    // --- Queries -----------------------------------------------------------
    // Ближайший hit.
    RaycastHit Raycast(Vec2 origin, Vec2 direction,
                       float maxDistance = std::numeric_limits<float>::infinity(),
                       bool  hitTriggers = true) const;

    // Все hits вдоль луча, отсортированные по distance (ближайший первым).
    // Аналог Unity Physics2D.RaycastAll. Полезно для:
    //   - "пробивного" лазера, который бьёт всех по линии
    //   - проверки зрения через препятствия
    //   - подсчёта объектов на луче (line-of-sight)
    std::vector<RaycastHit> RaycastAll(
        Vec2 origin, Vec2 direction,
        float maxDistance = std::numeric_limits<float>::infinity(),
        bool  hitTriggers = true) const;

    // --- Raycast с предикатом -----------------------------------------------
    // Тестируются только те колайдеры, для которых pred(collider) == true.
    // Используется для фильтрации (по типу, layer-маске, own-ignore и т.п.).
    using ColliderPredicate = std::function<bool(Collider*)>;

    RaycastHit RaycastWhere(
        Vec2 origin, Vec2 direction,
        float maxDistance, bool hitTriggers,
        const ColliderPredicate& pred) const;

    std::vector<RaycastHit> RaycastAllWhere(
        Vec2 origin, Vec2 direction,
        float maxDistance, bool hitTriggers,
        const ColliderPredicate& pred) const;

    std::vector<Collider*> OverlapCircle(Vec2 center, float radius) const;
    std::vector<Collider*> OverlapBox(Vec2 center, Vec2 size) const;

    // --- SweepAABB (kinematic move-and-collide) ----------------------------
    // Двигает AABB(center, halfSize) на delta и резолвит overlap'ы с solid
    // collider'ами через **axis-separated** position-based depenetration
    // (X-фаза → Y-фаза). Returns final position + контактные флаги для game-кода.
    //
    // Это **не TOI sweep** - порядок: двинули по X → депенетрейшн → двинули
    // по Y → депенетрейшн. Каждая фаза проецирует contact push на свою ось:
    // X-фаза берёт X-компонент normal'а, Y-фаза - Y-компонент. Это
    // конструктивно устраняет SAT corner-snag (когда min-overlap SAT выбирает
    // "не ту" ось push'а при пересечении внешнего угла row'а тайлов).
    //
    // Для медленных kinematic body (<halfSize * 4 за frame) этого достаточно.
    // Для очень быстрых требуется sub-stepping в caller'е (или CCD в будущем).
    //
    // ignore - пропустить этот collider (типично - sibling collider того
    // же GameObject'а, чтобы не push'аться от собственного коллайдера).
    // hitTriggers - true фаерит overlap против triggers, но всё равно НЕ
    // push'ит (просто не игнорирует в результате). Default false:
    // triggers пропускаются.
    struct SweepAABBHit {
        Vec2 position { 0.0f, 0.0f };  // final resolved center
        Vec2 normal   { 0.0f, 0.0f };  // surface normal (a→b inverted) primary contact
        // Нормаль ОПОРЫ (поверхность→тело), валидна при grounded. Для
        // capsule-пути - настоящая нормаль склона/угла ДО floor-вертикализации
        // (наклон спрайта, проекция velocity на пол). Для AABB-пути всегда
        // (0,1) - AABB-контакты осевые.
        Vec2 floorNormal { 0.0f, 1.0f };
        bool hit      = false;
        bool grounded = false;          // Y-фаза push'нула вверх при delta.y < 0
        bool ceiling  = false;          // Y-фаза push'нула вниз при delta.y > 0
        bool hitWall  = false;          // X-фаза push'нула против direction of motion
    };

    // ignoreOneWay - провалиться сквозь one-way платформы (drop-through):
    // one-way тайлы не дают контактов в этом sweep'е. Default false -
    // one-way ведут себя как пол (тело приземляется/стоит).
    SweepAABBHit SweepAABB(Vec2 center, Vec2 halfSize, Vec2 delta,
                            Collider* ignore = nullptr,
                            bool hitTriggers = false,
                            bool ignoreOneWay = false) const;

    SweepAABBHit SweepAABBWhere(Vec2 center, Vec2 halfSize, Vec2 delta,
                                 const ColliderPredicate& pred,
                                 bool hitTriggers = false,
                                 bool ignoreOneWay = false) const;

    // --- SweepCapsule (kinematic move-and-collide, vertical capsule) --------
    // Аналог SweepAABB для вертикальной capsule (radius + halfHeight, см.
    // CapsuleCollider). Скруглённые концы решают classic "AABB цепляется за
    // угол тайла": подошва soft-slide'ит по уступам.
    //
    // Resolve-семантика отличается от SweepAABB (axis-projected push):
    // капсула использует max-pen push вдоль contact normal'а с
    // floor-вертикализацией - steep-Y contact (|ny| >= cos45°) push'ится
    // чисто вертикально, что позволяет стабильно стоять на краю уступа
    // (без вертикализации скруглённая подошва дрожит и сползает).
    //
    // Flags:
    //   grounded - был floor-push (вверх)
    //   ceiling  - был ceiling-push (вниз)
    //   hitWall  - горизонтальный push НА УРОВНЕ body-секции капсулы
    //              (контакты скруглённой подошвы/макушки НЕ считаются стеной
    //              - velocity.x не зануляется во время corner climb)
    //
    // Контакты против ICompositeCollider (TilemapCollider) идут через
    // ContactsVsCapsule (internal-edge filtered); против обычных
    // Box/Circle/Polygon - синтез capsule = body OBB + 2 cap circles.
    // groundSnap > 0 - floor snap (Godot floor_snap_length): тело сошедшее
    // с поверхности при нисходящем delta прилипает к полу в пределах snap
    // вниз (спуск по склону без отрыва). Включать только когда тело было
    // grounded (KinematicBody2D делает это автоматически).
    //
    // maxFloorAngle - максимальный угол поверхности от горизонтали (рад),
    // который считается ПОЛОМ (Godot floor_max_angle / Unity slopeLimit).
    // Default 45°: 45°-склоны - пол (стоится, grounded), круче - тело
    // сползает (no grounded, no floor-вертикализация). Результат содержит
    // floorNormal - нормаль опоры при grounded.
    // ignoreOneWay - drop-through сквозь one-way платформы (см. SweepAABB).
    SweepAABBHit SweepCapsule(Vec2 center, float radius, float halfHeight,
                               Vec2 delta,
                               Collider* ignore = nullptr,
                               bool hitTriggers = false,
                               float groundSnap = 0.0f,
                               float maxFloorAngle = 0.78539816f,
                               bool ignoreOneWay = false) const;

    SweepAABBHit SweepCapsuleWhere(Vec2 center, float radius, float halfHeight,
                                    Vec2 delta,
                                    const ColliderPredicate& pred,
                                    bool hitTriggers = false,
                                    float groundSnap = 0.0f,
                                    float maxFloorAngle = 0.78539816f,
                                    bool ignoreOneWay = false) const;

    // --- CCD (Continuous Collision Detection) ------------------------------
    // SweepCCD - **TOI sweep**, в отличие от SweepAABB (position-based
    // depenetration). Возвращает earliest time-of-impact ∈ [0, 1] вдоль
    // delta'ы и normal поверхности на TOI. Если miss - toi=1, hit=false.
    //
    // Используется PhysicsWorld'ом для bodies с Rigidbody2D::useCCD=true,
    // защищает от tunneling'а на больших скоростях. Может также вызываться
    // game-code'ом напрямую (для bullet'ов которые не нуждаются в физ-теле,
    // например hitscan laser с visible travel).
    //
    // Алгоритм: для каждого candidate'а считает swept AABB-vs-AABB через
    // slab method (Minkowski expansion). Non-AABB shapes (circle/polygon)
    // аппроксимируются их Collider::GetBounds(). Триггеры пропускаются.
    struct CCDHit {
        Collider* collider = nullptr;
        Vec2      normal   { 0.0f, 0.0f };  // surface normal at TOI (away from surface)
        Vec2      point    { 0.0f, 0.0f };  // sweep center at TOI = center + delta*toi
        float     toi      = 1.0f;          // ∈ [0, 1]
        bool      hit      = false;
    };

    CCDHit SweepCCD(Vec2 center, Vec2 halfSize, Vec2 delta,
                     Collider* ignore = nullptr) const;

    const std::vector<Collider*>& Colliders() const { return m_Colliders; }

    // --- Broadphase tuning -------------------------------------------------
    // По умолчанию cell size авто-пересчитывается раз в N кадров по среднему
    // размеру AABB. SetCellSize фиксирует значение и отключает auto.
    void  SetBroadphaseCellSize(float s);     // > 0
    float BroadphaseCellSize() const          { return m_Grid.CellSize(); }
    bool  IsBroadphaseAutoSized() const       { return m_Grid.IsAutoSize(); }
    std::size_t BroadphaseCellCount() const   { return m_Grid.CellCount(); }

private:
    // Пара коллайдеров в порядке возрастания указателя - чтобы (a,b) и (b,a)
    // считались одним контактом.
    struct PairKey {
        Collider* a;
        Collider* b;
        bool operator<(const PairKey& o) const {
            return a != o.a ? a < o.a : b < o.b;
        }
    };
    static PairKey MakePair(Collider* a, Collider* b) {
        return a < b ? PairKey{a, b} : PairKey{b, a};
    }

    // Контакт одной пары (manifold-точка). Step собирает список и прокачивает
    // через solver + events. До 2 точек на пару (face-on-face manifold).
    struct PairContact {
        PairKey key;
        Contact contact;
        bool    isTrigger;
        bool    hasResolve;
    };

    // --- Фазы Step'а (по файлу на подсистему) -------------------------------
    // Phase 1: integrate forces/velocity + CCD-ветка. Integrator.cpp.
    void IntegrateBodies(float dt);
    // CCD path для Rigidbody2D с useCCD=true. Заменяет teleport `pos += vel*dt`
    // на iterative TOI sweep с bounce'ом. Вызывается из IntegrateBodies. Ccd.cpp.
    void IntegrateCCD(class Rigidbody2D* rb, float dt);
    // Phase 3: broadphase pairs → narrowphase manifolds. PhysicsWorld.cpp.
    std::vector<PairContact> CollectContactPairs();
    // Phase 4: Sequential Impulses resolve (warm start + position + velocity
    // iterations) + warm-start cache update. ContactSolver.cpp.
    void ResolveContacts(std::vector<PairContact>& pairs);
    // Phase 5: OnTrigger*/OnCollision* Enter/Stay/Exit. ContactEvents.cpp.
    void DispatchContactEvents(const std::vector<PairContact>& pairs);

    std::vector<Collider*> m_Colliders;
    // Composite colliders (ICompositeCollider, например TilemapCollider) -
    // подмножество m_Colliders. НЕ вставляются в broadphase grid (их огромный
    // bounds размазался бы на тысячи cells и ломал auto cell size) - query
    // paths добавляют их по bounds-пересечению. Narrowphase пар Step'а их
    // тоже не видит (rigidbody-vs-tilemap resolve - в backlog).
    std::vector<Collider*> m_CompositeColliders;
    std::set<PairKey>      m_LastContacts;

    // Warm-start cache: previous-frame accumulated jn/jt per pair (summed
    // across manifold points). Используется solver'ом как initial estimate
    // для контактов - стэки сразу стартуют с правильным contact-impulse'ом
    // и не "проседают" каждый frame от нуля. Контакты не найденные на
    // текущем frame'е стираются. Размер ≈ кол-во активных контактов.
    struct ContactCache {
        float jnAcc = 0.0f;
        float jtAcc = 0.0f;
    };
    std::map<PairKey, ContactCache> m_ContactCache;

    // Grid и bounds-кэш. mutable потому что Overlap'ы (const) пересобирают
    // grid под актуальные позиции - объекты могли двигаться с последнего Step.
    mutable UniformGrid       m_Grid;
    mutable std::vector<Rect> m_Bounds;
    int                       m_AutoSizeCountdown = 0;

    // Перезаливает m_Grid и m_Bounds из текущих m_Colliders. Вызывается из
    // Step и Overlap* - гарантирует свежие позиции.
    void RebuildGrid() const;
};

// --- Глобальный доступ (current world) -------------------------------------
// Активный PhysicsWorld текущей сцены. Application выставляет при смене сцены.
namespace Physics {

FIRE2D_EXPORT PhysicsWorld* Current();
FIRE2D_EXPORT void           SetCurrent(PhysicsWorld* world);

FIRE2D_EXPORT RaycastHit Raycast(Vec2 origin, Vec2 direction,
                                 float maxDistance = std::numeric_limits<float>::infinity(),
                                 bool  hitTriggers = true);

FIRE2D_EXPORT std::vector<RaycastHit> RaycastAll(
    Vec2 origin, Vec2 direction,
    float maxDistance = std::numeric_limits<float>::infinity(),
    bool  hitTriggers = true);

FIRE2D_EXPORT std::vector<Collider*> OverlapCircle(Vec2 center, float radius);
FIRE2D_EXPORT std::vector<Collider*> OverlapBox   (Vec2 center, Vec2 size);

// Kinematic move-and-collide против всех solid colliders. См.
// PhysicsWorld::SweepAABB. nullptr-current → no-op (delta применяется).
FIRE2D_EXPORT PhysicsWorld::SweepAABBHit SweepAABB(
    Vec2 center, Vec2 halfSize, Vec2 delta,
    Collider* ignore = nullptr, bool hitTriggers = false,
    bool ignoreOneWay = false);

// Vertical capsule вариант. См. PhysicsWorld::SweepCapsule.
FIRE2D_EXPORT PhysicsWorld::SweepAABBHit SweepCapsule(
    Vec2 center, float radius, float halfHeight, Vec2 delta,
    Collider* ignore = nullptr, bool hitTriggers = false,
    float groundSnap = 0.0f, float maxFloorAngle = 0.78539816f,
    bool ignoreOneWay = false);

// --- Template-версии с фильтром по типу (Unity-style) ----------------------
//
//   auto hit = Physics::Raycast<Enemy>(origin, dir, 50.0f);
//       - вернёт ближайший hit, чей gameObject является Enemy (или наследником).
//   auto hit = Physics::Raycast<Rigidbody>(origin, dir);
//       - T-Component: пропускает только колайдеры, у чьего gameObject есть Rigidbody.
//
// Реализация - фильтр на базе RaycastWhere/RaycastAllWhere.

namespace detail {
    template<typename T>
    inline bool TypePredicate(Collider* c) {
        if (!c || !c->gameObject) return false;
        if constexpr (std::is_base_of_v<GameObject, T>)
            return dynamic_cast<T*>(c->gameObject) != nullptr;
        else if constexpr (std::is_base_of_v<Component, T>)
            return c->gameObject->template GetComponent<T>() != nullptr;
        else {
            static_assert(std::is_base_of_v<GameObject, T> || std::is_base_of_v<Component, T>,
                          "Physics::Raycast<T>: T must derive from GameObject or Component");
            return false;
        }
    }
} // namespace detail

template<typename T>
inline RaycastHit Raycast(Vec2 origin, Vec2 direction,
                          float maxDistance = std::numeric_limits<float>::infinity(),
                          bool  hitTriggers = true)
{
    auto* w = Current();
    if (!w) return {};
    return w->RaycastWhere(origin, direction, maxDistance, hitTriggers,
                           &detail::TypePredicate<T>);
}

template<typename T>
inline std::vector<RaycastHit> RaycastAll(Vec2 origin, Vec2 direction,
                                          float maxDistance = std::numeric_limits<float>::infinity(),
                                          bool  hitTriggers = true)
{
    auto* w = Current();
    if (!w) return {};
    return w->RaycastAllWhere(origin, direction, maxDistance, hitTriggers,
                              &detail::TypePredicate<T>);
}

} // namespace Physics

} // namespace Fire2D
