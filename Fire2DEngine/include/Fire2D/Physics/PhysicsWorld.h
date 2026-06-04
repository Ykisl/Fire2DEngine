#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Physics/Collider.h"
#include "Fire2D/Scene/Component.h"
#include "Fire2D/Scene/GameObject.h"

#include <functional>
#include <limits>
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
    // Для GameObject-наследников — dynamic_cast, для Component-наследников — GetComponent<T>().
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

// PhysicsWorld — одна на сцену. Управляет списком колайдеров,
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
    void Step();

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

    const std::vector<Collider*>& Colliders() const { return m_Colliders; }

private:
    // Пара коллайдеров в порядке возрастания указателя — чтобы (a,b) и (b,a)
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

    std::vector<Collider*> m_Colliders;
    std::set<PairKey>      m_LastContacts;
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

// --- Template-версии с фильтром по типу (Unity-style) ----------------------
//
//   auto hit = Physics::Raycast<Enemy>(origin, dir, 50.0f);
//       — вернёт ближайший hit, чей gameObject является Enemy (или наследником).
//   auto hit = Physics::Raycast<Rigidbody>(origin, dir);
//       — T-Component: пропускает только колайдеры, у чьего gameObject есть Rigidbody.
//
// Реализация — фильтр на базе RaycastWhere/RaycastAllWhere.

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
