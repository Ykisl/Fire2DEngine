#pragma once

#include "Component.h"
#include "Fire2D/Core/ObjectLifetime.h"
#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/ITransform.h"
#include "Fire2D/Math/Mathf.h"
#include "Fire2D/Math/Quat.h"
#include "Fire2D/Math/Vec3.h"
#include "Fire2D/Scene/IEnabled.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <typeinfo>
#include <unordered_set>
#include <vector>

namespace Fire2D {
using namespace Math;

class GameObject; // forward
class Scene;      // forward
namespace UI { class RectTransform; }

// Transform - полностью 3D (Vec3 position + Quat rotation + Vec3 scale),
// Unity-API parity. Поведение в 2D-сценах идентично прежнему: Z-axis Quat
// rotation == 2D float angle, sprite/physics/animation работают через
// Rotation2D() helpers без потери точности.
//
//   Локальная система (прямой доступ к полям, как Unity transform.localPosition):
//       localPosition (Vec3), localRotation (Quat), localScale (Vec3)
//
//   Мировая система (вычисляется по цепочке родителей, как Unity transform.position):
//       position() (Vec3), rotation() (Quat), scale() (Vec3) - геттеры
//       SetPosition(v), SetRotation(q)                       - сеттеры
//
// Если у объекта нет родителя: local == world.
//
// Hierarchy-композиция:
//   world.rotation = parent.world.rotation * local.rotation   (right-multiply)
//   world.position = parent.world.position + parent.world.rotation *
//                    (parent.world.scale ⊙ local.position)
//
// 2D helpers (Z-axis only, радианы) - для sprite/physics/animation:
//   float Rotation2D() / SetRotation2D(rad)  - мировой Z-axis угол
//   float LocalRotation2D() / SetLocalRotation2D(rad)  - локальный
//
// Unity eulerAngles (DEGREES, parity):
//   Vec3 eulerAngles() / SetEulerAngles(deg) - мировые
//   Vec3 localEulerAngles() / SetLocalEulerAngles(deg)
//
// Unity direction helpers (world-space unit vectors, RH-система движка
// где -Z = forward, идентично BaseCamera::forward default):
//   Vec3 forward() / right() / up()
//
// SetPosition(Vec2) - удобный overload: сохраняет текущий z (backward
// compat для кода, мыслящего в 2D и пишущего {x, y}).
//
// Реализует ITransform - тот же 2D-rotation контракт (Rotation2D/SetRotation2D
// float), что у RectTransform для UI; для полного 3D используй concrete-методы.
class FIRE2D_EXPORT Transform : public ITransform {
public:
    Vec3 localPosition = { 0.0f, 0.0f, 0.0f };
    Quat localRotation = Quat::Identity();
    Vec3 localScale    = { 1.0f, 1.0f, 1.0f };

    // Мировые координаты (Unity-parity, ITransform контракт).
    Vec3 position() const override;
    Quat rotation() const override;
    Vec3 scale()    const override;

    // Установка в мировой системе.
    //
    // SetPosition: два overload'а.
    //   SetPosition(Vec3)  - полная перезапись XYZ.
    //   SetPosition(Vec2)  - сохраняет текущий world.z (backward compat для
    //                         кода, мыслящего в 2D и пишущего {x, y}).
    // Vec3(float,float,float) НЕ имеет default'а z, поэтому brace-init
    // {x, y} однозначно матчится на Vec2 overload - двусмысленности нет.
    void SetPosition(Vec3 world) override;
    void SetPosition(Vec2 world);

    // SetRotation(Quat) - полный 3D (Unity-parity).
    void SetRotation(Quat world) override;

    // --- Local-frame 2D-shortcuts (parent НЕ участвует) ---------------------
    // SpriteBatch / физика / Tween / Image хотят float Z-angle - идут через
    // ITransform::Rotation2D() / SetRotation2D() (base helper, читает из
    // rotation()). Local-frame версии работают напрямую с localRotation -
    // бит-точно для pure-Z-rotation, экономят пересчёт через parent-chain.
    float LocalRotation2D() const;
    void  SetLocalRotation2D(float local);

    // Local-frame eulerAngles (DEGREES, XYZ - матчит Quat::FromEuler).
    // World-frame eulerAngles/SetEulerAngles - см. ITransform base helpers.
    Vec3 localEulerAngles() const;
    void SetLocalEulerAngles(Vec3 deg);

    // Z-shortcuts (Unity-style transform.position.z get/set без полного Vec3).
    void  SetZ(float z);
    float Z() const { return position().z; }

private:
    friend class GameObject;
    friend class Scene;
    GameObject* m_Owner = nullptr;
};

// Базовый объект сцены - аналог GameObject в Unity.
//
// Иерархия:
//   child->SetParent(parent);
//   child->transform.localPosition = { 1, 0 }; // +1 по X от parent'а
//   child->transform.position();               // world
//
// Пример:
//   auto* p = Instantiate<Pivot>();
//   auto* c = Instantiate<Child>();
//   c->SetParent(p);
//   c->transform.localPosition = { 2, 0 };
//   p->transform.SetLocalRotation2D(Pi/2);
//   // c->transform.position() == { 0, 2 } (повёрнуто на 90° вокруг pivot)
class FIRE2D_EXPORT GameObject {
public:
    std::string name;
    Transform   transform;   // local поля + world getters/setters
    // ПРИМЕЧАНИЕ: sortingLayer/sortingOrder теперь живут на Renderer (Unity-
    // parity), НЕ на GameObject. Сорт: (Renderer.sortingLayer, sortingOrder,
    // Z или custom axis). Старый GameObject::sortingLayer удалён.

    // --- Компоненты --------------------------------------------------------
    // Как в Unity: компонентов одного типа на объекте может быть сколько угодно
    // (два AudioSource, несколько коллайдеров, две цепи SpringBone на одной
    // кости). Тип, которому второй экземпляр не имеет смысла, объявляет
    //     using DisallowMultipleComponent = MyType;      // Unity [DisallowMultipleComponent]
    // - тогда ни он, ни его наследники не добавятся к объекту, где уже есть
    // MyType или наследник (Rigidbody2D и KinematicBody2D - оба Body2D): ошибка
    // в лог и nullptr. Порядок компонентов - порядок добавления.
    template<typename T, typename... Args>
    T* AddComponent(Args&&... args) {
        return AddComponentImpl<T>(true, std::forward<Args>(args)...);
    }

    template<typename T>
    T* AddComponentDeferred() {
        return AddComponentImpl<T>(false);
    }

    // Unity-style component lookup: dynamic_cast match, не typeid-exact.
    //
    // GetComponent<T>() - FirstOrNull: первый component на объекте который
    //   dynamic_cast<T*> успешно. Ищет и подклассы тоже:
    //     • GetComponent<BoxCollider>()  → найдёт BoxCollider
    //     • GetComponent<Collider>()     → найдёт BoxCollider (родитель совпал!)
    //     • GetComponent<Graphic>()      → найдёт Image или Text
    //     • GetComponent<IPointerHandler>() → найдёт Button (через interface)
    //
    // GetComponents<T>() - std::vector<T*> ВСЕХ компонентов проходящих
    //   dynamic_cast<T*>. Если на объекте Image + Text + Button, то
    //   GetComponents<Graphic>() вернёт {Image, Text} (и не Button, у него нет
    //   Graphic). Порядок - порядок добавления; GetComponent - первый из них.
    //
    // **Внимание:** typeid-exact lookup'а больше нет. Раньше `GetComponent<T>`
    // искал по typeid → возвращал nullptr для абстрактных баз → silent bugs
    // (например, KinematicBody2D::MoveAndCollide вызывал GetComponent<Collider>()
    // → получал nullptr → не исключал свой коллайдер из SweepAABB → игрока
    // launching'ало от собственного hitbox'а каждый кадр). Unity-style
    // конструктивно невозможен такой класс багов.
    //
    // Cost: O(N) проходка по компонентам объекта + dynamic_cast (cheap для
    // single inheritance, что у нас и есть). N обычно ≤10, так что O(N) ≈ O(1).
    //
    // После Destroy() объект для поиска уже не существует (хотя память живёт до
    // конца кадра): GetComponent - nullptr, GetComponents - пусто. Ссылка на
    // объект, уничтоженный в этом кадре другим кодом, не отдаёт его компоненты
    // (второй урон, второе убийство). Исключение - его собственные OnDisable /
    // OnDestroy при удалении (Scene::PurgeDestroyed): там соседи видны, чтобы
    // отписаться. Свои компоненты, нужные после своего же Destroy(), бери до него.
    template<typename T>
    T* GetComponent() const {
        return HidesLookups() ? nullptr : FindComponent<T>();
    }

    template<typename T>
    std::vector<T*> GetComponents() const {
        std::vector<T*> result;
        if (HidesLookups()) return result;
        for (const auto& c : m_Components) {
            if (auto* p = dynamic_cast<T*>(c.get())) result.push_back(p);
        }
        return result;
    }

    // Итерация по всем компонентам объекта в порядке добавления. Используется
    // Scene::Update для рассылки OnUpdate/OnLateUpdate каждому Component'у.
    // Компонент, добавленный изнутри fn (OnStart добавил соседа), тоже будет
    // пройден - по индексу, без инвалидации.
    template<typename F>
    void ForEachComponent(F&& fn) {
        for (std::size_t i = 0; i < m_Components.size(); ++i) fn(*m_Components[i]);
    }
    template<typename F>
    void ForEachComponent(F&& fn) const {
        for (std::size_t i = 0; i < m_Components.size(); ++i) fn(*m_Components[i]);
    }

    // Render-time world position/rotation. Walk components - если какой-то
    // (типично Rigidbody2D/KinematicBody2D с interpolation=Interpolate)
    // переопределяет - возвращает override. Иначе - `transform.position()`.
    //
    // Это центральная точка интеграции: Scene::Render вызывает только
    // `obj->RenderPosition(alpha)` / `RenderRotation(alpha)` без знания о
    // том кто и как интерполирует. Поведением управляет body component.
    //
    // Возвращается Vec3 (с Z из transform); body overrides пишут Vec2 (XY) и
    // мы склеиваем Z из transform.position() - body-интерполяция касается
    // только XY-плоскости (физика 2D).
    Math::Vec3 RenderPosition(float alpha) const {
        Math::Vec2 result;
        bool overridden = false;
        ForEachComponent([&](const Component& c) {
            // Disabled body не интерполирует. Component без IEnabled - всегда активен.
            if (auto* e = dynamic_cast<const IEnabled*>(&c); e && !e->IsEnabled()) return;
            Math::Vec2 v;
            if (!overridden && c.RenderPositionOverride(alpha, v)) {
                result     = v;
                overridden = true;
            }
        });
        const Math::Vec3 base = transform.position();
        if (overridden) return Math::Vec3{ result.x, result.y, base.z };
        return base;
    }
    Math::Quat RenderRotation(float alpha) const {
        Math::Quat result = Math::Quat::Identity();
        bool overridden = false;
        ForEachComponent([&](const Component& c) {
            if (auto* e = dynamic_cast<const IEnabled*>(&c); e && !e->IsEnabled()) return;
            Math::Quat r;
            if (!overridden && c.RenderRotationOverride(alpha, r)) {
                result     = r;
                overridden = true;
            }
        });
        // Full 3D Quat - Unity-parity. SpriteBatch применяет напрямую.
        return overridden ? result : transform.rotation();
    }

    // --- Иерархия ----------------------------------------------------------
    // SetParent (Unity-style): меняет parent. Если IsActiveInHierarchy меняется
    // в результате (новый родитель имеет другой active-state), Cascade-уведомляет
    // свой subtree - компоненты re-register'ятся / unregister'ятся через
    // OnHierarchyActivityChanged.
    //
    // Уничтоженный (Destroy) объект в список детей нового родителя не попадает.
    // Живой объект под уничтоженным родителем уничтожается вместе с ним (как в
    // Unity: Destroy забирает всех, кто окажется ребёнком к концу кадра).
    void SetParent(GameObject* parent) {
        if (m_Parent == parent || parent == this) return;
        const bool wasActive = IsActiveInHierarchy();
        if (m_Parent) {
            auto& c = m_Parent->m_Children;
            c.erase(std::remove(c.begin(), c.end(), this), c.end());
        }
        m_Parent = parent;
        if (parent && !m_PendingDestroy) parent->m_Children.push_back(this);
        if (parent && parent->m_PendingDestroy) Destroy();
        const bool isActive = IsActiveInHierarchy();
        // Каскадим только если МЫ локально активны (m_ActiveSelf=true). Если
        // m_ActiveSelf=false, наш subtree уже видел OnDisable cascade когда
        // активность погасла; reparent ничего в нём не разблокирует.
        if (wasActive != isActive && m_ActiveSelf) {
            NotifyHierarchyActivityChanged(isActive);
        }
    }

    // Родитель живого объекта всегда жив (Destroy каскадный, SetParent под
    // уничтоженного уничтожает и ребёнка).
    GameObject* GetParent() const { return m_Parent; }

    // Accept only a permutation of this parent's live children. No reparenting,
    // transform changes or activation callbacks, even in an inactive hierarchy.
    bool ReorderChildren(const std::vector<GameObject*>& order) {
        if (m_PendingDestroy || order.size() != m_Children.size()) return false;
        if (order == m_Children) return true;
        std::unordered_set<GameObject*> remaining(m_Children.begin(), m_Children.end());
        for (auto* child : order)
            if (!remaining.erase(child)) return false;
        m_Children = order;
        return true;
    }

    // Только живые дети: Destroy() сразу убирает объект из детей родителя, у
    // уничтоженного объекта детей нет (они уничтожены с ним).
    const std::vector<GameObject*>& GetChildren() const {
        return m_PendingDestroy ? NoChildren() : m_Children;
    }

    // --- Active state (Unity-parity GameObject.SetActive / activeSelf /
    //     activeInHierarchy) ---------------------------------------------------
    //
    // SetActive(false) физически деактивирует объект И весь его subtree (чьи
    // m_ActiveSelf=true): Behaviour/Renderer/Collider/Rigidbody2D unregister'ятся
    // из менеджеров / PhysicsWorld; OnDisable фаерится. Compponent.enabled НЕ
    // меняется (Unity-quirk: enabled state preserved across SetActive transitions).
    //
    // SetActive(true) делает обратное: re-cascade'ит subtree, компоненты
    // re-register'ятся и фаерят OnEnable.
    //
    // Idempotent: SetActive(x) с тем же x - no-op (никаких callback'ов).
    //
    // activeSelf == локальное состояние (this объект сам по себе).
    // activeInHierarchy == AND по всей цепочке родителей. Component'ы видят
    // именно activeInHierarchy (нет смысла enable'ить если parent отключён).
    bool IsActiveSelf()        const { return m_ActiveSelf; }
    bool IsActiveInHierarchy() const {
        if (!m_ActiveSelf) return false;
        return !m_Parent || m_Parent->IsActiveInHierarchy();
    }
    void SetActive(bool v) {
        if (v == m_ActiveSelf) return;  // idempotent
        const bool wasActive = IsActiveInHierarchy();
        m_ActiveSelf = v;
        const bool isActive = IsActiveInHierarchy();
        // Если parent уже отключён - наш effective state не менялся (был false,
        // остался false), каскад не нужен.
        if (wasActive != isActive) NotifyHierarchyActivityChanged(isActive);
    }

    // --- Lifecycle ---------------------------------------------------------
    virtual void OnInit()                {}
    virtual void OnStart()               {}
    virtual void OnFixedUpdate(float dt) { (void)dt; }
    virtual void OnUpdate(float dt)      { (void)dt; }
    // OnLateUpdate - после того как ВСЕ OnUpdate завершены. Аналог Unity.
    // Используй для camera-follow, UI-привязок и вещей, которые должны читать
    // финальные позиции других объектов в этом кадре.
    virtual void OnLateUpdate(float dt)  { (void)dt; }
    // ПРИМЕЧАНИЕ: OnRender/OnPreRender удалены - всё, что рисует, теперь
    // Renderer-subclass (SpriteRenderer/LineRenderer/MeshRenderer/CanvasRenderer/
    // TilemapRenderer/ParticleSystemRenderer и т.п.). Создай свой Renderer и
    // AddComponent<MyRenderer>() - получишь sort-позицию в общем sorted-проходе
    // Scene::Render. Debug:: overlay/Debug::Draw* можно вызывать из OnUpdate/
    // OnLateUpdate - batch открыт на весь кадр и флашится последним.
    virtual void OnDestroy()             {}

    // --- Collision / Trigger events (из PhysicsWorld) ---------------------
    // other - коллайдер другого объекта (other->gameObject даёт сам объект).
    //
    // Trigger events - для isTrigger=true коллайдеров. НЕТ физического
    // отклика, объекты проходят сквозь друг друга, только события.
    virtual void OnTriggerEnter(class Collider* other) { (void)other; }
    virtual void OnTriggerStay (class Collider* other) { (void)other; }
    virtual void OnTriggerExit (class Collider* other) { (void)other; }

    // Collision events - для isTrigger=false коллайдеров с хотя бы одним
    // Rigidbody2D. Физический отклик (push apart + impulse) применяется
    // автоматически. Contact передаётся в Enter; для Stay/Exit - только
    // collider counterpart.
    virtual void OnCollisionEnter(class Collider* other, const struct Contact& contact) {
        (void)other; (void)contact;
    }
    virtual void OnCollisionStay (class Collider* other) { (void)other; }
    virtual void OnCollisionExit (class Collider* other) { (void)other; }

    // --- Управление временем жизни ---------------------------------------
    // Отложенное уничтожение: память и компоненты живут до конца Scene::Update
    // (PurgeDestroyed: OnDisable компонентов, OnDestroy, освобождение), но для
    // остальной сцены объекта уже нет - сразу после вызова:
    //   - IsAlive() == false;
    //   - GetComponent / GetComponents / GetChildren - пусто, родитель его в
    //     детях не отдаёт; Scene::FindObjectsOfType / FindComponentsOfType /
    //     GetRootGameObjects его не находят; физические запросы и события - тоже;
    //   - его OnUpdate / OnLateUpdate / OnFixedUpdate (и у его Behaviour'ов) в
    //     этом кадре больше не зовутся.
    // transform остаётся валидным до конца кадра (позиция для эффекта смерти).
    // Каскадно - со всеми детьми.
    void Destroy() {
        if (m_PendingDestroy) return;
        m_PendingDestroy = true;
        if (m_Life) m_Life->alive = false;
        for (auto& c : m_Components) c->MarkDestroyed();
        if (m_Parent && !m_Parent->m_PendingDestroy) {
            auto& c = m_Parent->m_Children;
            c.erase(std::remove(c.begin(), c.end(), this), c.end());
        }
        for (auto* c : m_Children) c->Destroy();   // их родитель уже уничтожен - из списка не уходят
    }
    bool   IsAlive()  const { return !m_PendingDestroy; }
    Scene* GetScene() const { return m_Scene; }

    // Флаг жизни для слабых ссылок (WeakRef, Action, твины): сбрасывается в Destroy() и в
    // деструкторе; держатель флага видит это и после освобождения памяти в конце кадра.
    // Заводится при первом запросе.
    std::shared_ptr<const ObjectLifetime> Lifetime() const {
        if (!m_Life) {
            m_Life = std::make_shared<ObjectLifetime>();
            m_Life->alive = !m_PendingDestroy;
        }
        return m_Life;
    }

    // Компоненты уничтожаются в обратном порядке добавления: добавленный позже
    // (тело поверх коллайдера) уходит раньше того, на что опирается.
    virtual ~GameObject() {
        if (m_Life) m_Life->alive = false;
        while (!m_Components.empty()) m_Components.pop_back();
    }

    GameObject() { transform.m_Owner = this; }

private:
    friend class Scene;
    friend class Transform;
    friend class SceneSerializer;
    friend class UI::RectTransform; // иерархия трансформов работает и у уничтоженного до конца кадра

    template<typename T, typename... Args>
    T* AddComponentImpl(bool callAttach, Args&&... args) {
        static_assert(std::is_base_of_v<Component, T>,
                      "T must derive from Fire2D::Component");
        if constexpr (requires { typename T::DisallowMultipleComponent; }) {
            using Unique = typename T::DisallowMultipleComponent;
            if (const Unique* existing = FindComponent<Unique>()) {
                ReportDisallowedComponent(typeid(T), typeid(Unique), *existing);
                return nullptr;
            }
        }
        auto comp = std::make_unique<T>(std::forward<Args>(args)...);
        T* ptr = comp.get();
        comp->gameObject = this;
        m_Components.push_back(std::move(comp));
        if (callAttach) ptr->OnAttach();
        return ptr;
    }

    // Поиск без учёта Destroy (иерархия RectTransform, проверка AddComponent).
    template<typename T>
    T* FindComponent() const {
        for (const auto& c : m_Components) {
            if (auto* p = dynamic_cast<T*>(c.get())) return p;
        }
        return nullptr;
    }
    // Уничтожен и не в собственном удалении (OnDisable / OnDestroy).
    bool HidesLookups() const { return m_PendingDestroy && !m_InTeardown; }
    static const std::vector<GameObject*>& NoChildren() {
        static const std::vector<GameObject*> kNone;
        return kNone;
    }

    // Ошибка AddComponent для типа с DisallowMultipleComponent (имена типов - в лог).
    void ReportDisallowedComponent(const std::type_info& added, const std::type_info& unique,
                                   const Component& existing) const;

    // Cascade обхода активности: вызывает OnHierarchyActivityChanged для всех
    // компонентов ЭТОГО объекта, затем рекурсивно для детей у которых
    // m_ActiveSelf=true (у m_ActiveSelf=false детей их subtree уже отключён
    // другим путём и НЕ должен реагировать на parent-cascade). Top-down.
    void NotifyHierarchyActivityChanged(bool nowActive) {
        // 1. Сначала наши компоненты (top-down: parent components react first).
        ForEachComponent([nowActive](Component& c) {
            c.OnHierarchyActivityChanged(nowActive);
        });
        // 2. Рекурсивно по детям, чья m_ActiveSelf=true. Дети с m_ActiveSelf=false
        //    не должны получать cascade - их IsActiveInHierarchy уже был false
        //    и остаётся false (не изменился).
        for (auto* child : m_Children) {
            if (child->m_ActiveSelf) child->NotifyHierarchyActivityChanged(nowActive);
        }
    }

    Scene* m_Scene          = nullptr;
    bool   m_Started        = false;
    bool   m_PendingDestroy = false;
    bool   m_InTeardown     = false;  // Scene::PurgeDestroyed / Clear: OnDisable + OnDestroy этого объекта
    bool   m_ActiveSelf     = true;   // Unity GameObject.activeSelf (по умолчанию активен)

    GameObject*              m_Parent = nullptr;
    std::vector<GameObject*> m_Children;

    std::vector<std::unique_ptr<Component>> m_Components;   // в порядке добавления
    mutable std::shared_ptr<ObjectLifetime> m_Life;         // null - ещё никто не спрашивал
};

// --- Реализация Transform ---------------------------------------------------
// Определяем после GameObject, т.к. нужен доступ к m_Parent и transform родителя.

inline Vec3 Transform::position() const {
    if (!m_Owner || !m_Owner->m_Parent) return localPosition;
    const Transform& p = m_Owner->m_Parent->transform;
    const Vec3 pp = p.position();
    const Quat pr = p.rotation();
    const Vec3 ps = p.scale();
    // local-position в parent-space: сначала scale, потом rotate, потом translate.
    const Vec3 scaled{ localPosition.x * ps.x,
                       localPosition.y * ps.y,
                       localPosition.z * ps.z };
    const Vec3 rotated = pr * scaled;   // Quat::operator*(Vec3)
    return Vec3{ pp.x + rotated.x, pp.y + rotated.y, pp.z + rotated.z };
}

inline Quat Transform::rotation() const {
    if (!m_Owner || !m_Owner->m_Parent) return localRotation;
    // Right-multiply: world.rot = parent.world.rot * local.rot
    return m_Owner->m_Parent->transform.rotation() * localRotation;
}

inline Vec3 Transform::scale() const {
    if (!m_Owner || !m_Owner->m_Parent) return localScale;
    const Vec3 ps = m_Owner->m_Parent->transform.scale();
    return Vec3{ ps.x * localScale.x,
                 ps.y * localScale.y,
                 ps.z * localScale.z };
}

inline void Transform::SetPosition(Vec3 world) {
    if (!m_Owner || !m_Owner->m_Parent) { localPosition = world; return; }
    const Transform& p = m_Owner->m_Parent->transform;
    const Vec3 pp = p.position();
    const Quat pr = p.rotation();
    const Vec3 ps = p.scale();
    // Обратное преобразование: вычесть parent-pos, разкрутить parent-rot,
    // поделить на parent-scale.
    const Vec3 d{ world.x - pp.x, world.y - pp.y, world.z - pp.z };
    const Vec3 unrot = pr.Conjugate() * d;
    localPosition = Vec3{ unrot.x / ps.x,
                          unrot.y / ps.y,
                          unrot.z / ps.z };
}

inline void Transform::SetPosition(Vec2 world) {
    // Preserves текущий world.z - удобно для 2D-кода, не знающего о Z.
    const float curZ = position().z;
    SetPosition(Vec3{ world.x, world.y, curZ });
}

inline void Transform::SetRotation(Quat world) {
    if (!m_Owner || !m_Owner->m_Parent) { localRotation = world; return; }
    // Inverse-compose: local.rot = parent.world.rot^-1 * world.rot
    const Quat pr = m_Owner->m_Parent->transform.rotation();
    localRotation = pr.Conjugate() * world;
}

// --- Local-frame 2D / Euler helpers (parent НЕ участвует) -------------------
// World-frame Rotation2D/eulerAngles/forward/right/up - см. ITransform base.

namespace detail {

// Стандартное Tait-Bryan извлечение Z-компонента (yaw) из quat.
// Для pure-Z rotation бит-точно.
inline float QuatExtractZ(const Quat& q) {
    return std::atan2(2.0f * (q.w * q.z + q.x * q.y),
                      1.0f - 2.0f * (q.y * q.y + q.z * q.z));
}

// Полное XYZ-extrinsic (qx * qy * qz) - матчит Quat::FromEuler convention.
inline Vec3 QuatToEulerXYZ(const Quat& q) {
    const float sx = 2.0f * (q.w * q.x + q.y * q.z);
    const float cx = 1.0f - 2.0f * (q.x * q.x + q.y * q.y);
    const float pitch = std::atan2(sx, cx);
    float t = 2.0f * (q.w * q.y - q.z * q.x);
    if (t >  1.0f) t =  1.0f;
    if (t < -1.0f) t = -1.0f;
    const float yaw = std::asin(t);
    const float sz = 2.0f * (q.w * q.z + q.x * q.y);
    const float cz = 1.0f - 2.0f * (q.y * q.y + q.z * q.z);
    const float roll = std::atan2(sz, cz);
    return Vec3{ pitch, yaw, roll };
}

} // namespace detail

inline float Transform::LocalRotation2D() const {
    return detail::QuatExtractZ(localRotation);
}

inline void Transform::SetLocalRotation2D(float local) {
    localRotation = Quat::FromAxisAngle(Vec3{ 0.0f, 0.0f, 1.0f }, local);
}

inline Vec3 Transform::localEulerAngles() const {
    const Vec3 rad = detail::QuatToEulerXYZ(localRotation);
    return Vec3{ rad.x * Mathf::Rad2Deg,
                 rad.y * Mathf::Rad2Deg,
                 rad.z * Mathf::Rad2Deg };
}

inline void Transform::SetLocalEulerAngles(Vec3 deg) {
    localRotation = Quat::FromEuler(deg.x * Mathf::Deg2Rad,
                                    deg.y * Mathf::Deg2Rad,
                                    deg.z * Mathf::Deg2Rad);
}

inline void Transform::SetZ(float z) {
    // 2D-shortcut: меняет только Z-компонент position(). Для parent-chain с
    // pure-Z-axis rotation (типичный 2D случай) фаст-путь через local.z работает
    // (rotation не затрагивает Z); в общем 3D случае идём через полный
    // SetPosition (Unity Vec3.z = ... аналог).
    if (!m_Owner || !m_Owner->m_Parent) { localPosition.z = z; return; }
    const Vec3 cur = position();
    SetPosition(Vec3{ cur.x, cur.y, z });
}

} // namespace Fire2D
