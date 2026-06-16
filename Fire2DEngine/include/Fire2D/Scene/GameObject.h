#pragma once

#include "Component.h"
#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/ITransform.h"
#include "Fire2D/Math/Transform2D.h"
#include "Fire2D/Scene/IEnabled.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <typeindex>
#include <unordered_map>
#include <vector>

namespace Fire2D {
using namespace Math;

class GameObject; // forward
class Scene;      // forward

// Transform - как в Unity.
//
//   Локальная система (прямой доступ к полям, как Unity transform.localPosition):
//       localPosition (Vec3), localRotation, localScale (Vec3)
//
//   Мировая система (вычисляется по цепочке родителей, как Unity transform.position):
//       position(),   rotation(),   scale()          - геттеры (Vec3 для pos/scale)
//       SetPosition(v), SetRotation(r)               - сеттеры (конвертируют в local)
//
// Если у объекта нет родителя: local == world.
//
// **Vec3 (включая Z)**: Z-ось - sort-axis (Unity-parity для transparencySortMode
// и для будущей 3D-перспективы). Hierarchy для Z аддитивна (НЕТ rotation вокруг
// X/Y - rotation остаётся 2D вокруг Z), scale.z мультипликативна.
//
// SetPosition(Vec2) - удобный overload: сохраняет текущий z (backward compat
// для кода, который мыслит в 2D и пишет {x, y}).
//
// Реализует ITransform - тот же контракт, что у RectTransform для UI.
class FIRE2D_EXPORT Transform : public ITransform {
public:
    Vec3  localPosition = { 0.0f, 0.0f, 0.0f };
    float localRotation = 0.0f;
    Vec3  localScale    = { 1.0f, 1.0f, 1.0f };

    // Мировые координаты (Unity: transform.position/rotation/lossyScale).
    Vec3  position() const override;
    float rotation() const override;
    Vec3  scale()    const override;

    // Установка в мировой системе (Unity: transform.position = v).
    // Автоматически конвертирует в local через обратный transform родителя.
    //
    // Два overload'а:
    //   SetPosition(Vec3)  - полная перезапись XYZ.
    //   SetPosition(Vec2)  - сохраняет текущий world.z (backward compat для
    //                         кода, мыслящего в 2D и пишущего {x, y}).
    //
    // Vec3(float,float,float) НЕ имеет default'а z, поэтому brace-init
    // {x, y} однозначно матчится на Vec2 overload - двусмысленности нет.
    void SetPosition(Vec3 world) override;
    void SetPosition(Vec2 world);
    void SetRotation(float world) override;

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
//   p->transform.localRotation = Pi/2;
//   // c->transform.position() == { 0, 2 } (повёрнуто на 90° вокруг pivot)
class FIRE2D_EXPORT GameObject {
public:
    std::string name;
    Transform   transform;   // local поля + world getters/setters
    // ПРИМЕЧАНИЕ: sortingLayer/sortingOrder теперь живут на Renderer (Unity-
    // parity), НЕ на GameObject. Сорт: (Renderer.sortingLayer, sortingOrder,
    // Z или custom axis). Старый GameObject::sortingLayer удалён.

    // --- Компоненты --------------------------------------------------------
    template<typename T, typename... Args>
    T* AddComponent(Args&&... args) {
        static_assert(std::is_base_of_v<Component, T>,
                      "T must derive from Fire2D::Component");
        auto comp = std::make_unique<T>(std::forward<Args>(args)...);
        T* ptr = comp.get();
        comp->gameObject = this;
        ptr->OnAttach(); // например, Collider регистрируется в PhysicsWorld
        m_Components[std::type_index(typeid(T))] = std::move(comp);
        return ptr;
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
    //   Graphic). Порядок implementation-defined (unordered_map).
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
    template<typename T>
    T* GetComponent() const {
        for (const auto& [tid, c] : m_Components) {
            if (auto* p = dynamic_cast<T*>(c.get())) return p;
        }
        return nullptr;
    }

    template<typename T>
    std::vector<T*> GetComponents() const {
        std::vector<T*> result;
        for (const auto& [tid, c] : m_Components) {
            if (auto* p = dynamic_cast<T*>(c.get())) result.push_back(p);
        }
        return result;
    }

    // Итерация по всем компонентам объекта. Порядок - implementation-defined
    // (unordered_map). Используется Scene::Update для рассылки OnUpdate/
    // OnLateUpdate каждому Component'у.
    template<typename F>
    void ForEachComponent(F&& fn) {
        for (auto& [tid, c] : m_Components) fn(*c);
    }
    template<typename F>
    void ForEachComponent(F&& fn) const {
        for (const auto& [tid, c] : m_Components) fn(*c);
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
    float RenderRotation(float alpha) const {
        float result = 0.0f;
        bool overridden = false;
        ForEachComponent([&](const Component& c) {
            if (auto* e = dynamic_cast<const IEnabled*>(&c); e && !e->IsEnabled()) return;
            float r;
            if (!overridden && c.RenderRotationOverride(alpha, r)) {
                result     = r;
                overridden = true;
            }
        });
        return overridden ? result : transform.rotation();
    }

    // --- Иерархия ----------------------------------------------------------
    // SetParent (Unity-style): меняет parent. Если IsActiveInHierarchy меняется
    // в результате (новый родитель имеет другой active-state), Cascade-уведомляет
    // свой subtree - компоненты re-register'ятся / unregister'ятся через
    // OnHierarchyActivityChanged.
    void SetParent(GameObject* parent) {
        if (m_Parent == parent || parent == this) return;
        const bool wasActive = IsActiveInHierarchy();
        if (m_Parent) {
            auto& c = m_Parent->m_Children;
            c.erase(std::remove(c.begin(), c.end(), this), c.end());
        }
        m_Parent = parent;
        if (parent) parent->m_Children.push_back(this);
        const bool isActive = IsActiveInHierarchy();
        // Каскадим только если МЫ локально активны (m_ActiveSelf=true). Если
        // m_ActiveSelf=false, наш subtree уже видел OnDisable cascade когда
        // активность погасла; reparent ничего в нём не разблокирует.
        if (wasActive != isActive && m_ActiveSelf) {
            NotifyHierarchyActivityChanged(isActive);
        }
    }

    GameObject*                     GetParent()   const { return m_Parent; }
    const std::vector<GameObject*>& GetChildren() const { return m_Children; }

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
    void Destroy() {
        if (m_PendingDestroy) return;
        m_PendingDestroy = true;
        for (auto* c : m_Children) c->Destroy();
    }
    bool   IsAlive()  const { return !m_PendingDestroy; }
    Scene* GetScene() const { return m_Scene; }

    virtual ~GameObject() = default;

    GameObject() { transform.m_Owner = this; }

private:
    friend class Scene;
    friend class Transform;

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
    bool   m_ActiveSelf     = true;   // Unity GameObject.activeSelf (по умолчанию активен)

    GameObject*              m_Parent = nullptr;
    std::vector<GameObject*> m_Children;

    std::unordered_map<std::type_index, std::unique_ptr<Component>> m_Components;
};

// --- Реализация Transform ---------------------------------------------------
// Определяем после GameObject, т.к. нужен доступ к m_Parent и transform родителя.

inline Vec3 Transform::position() const {
    if (!m_Owner || !m_Owner->m_Parent) return localPosition;
    const Transform& p = m_Owner->m_Parent->transform;
    const Vec3  pp = p.position();
    const float pr = p.rotation();
    const Vec3  ps = p.scale();
    // 2D-вращение применяется только к XY; Z остаётся sort-axis без поворота.
    const Vec2  scaledXY{ localPosition.x * ps.x, localPosition.y * ps.y };
    const float c = std::cos(pr), s = std::sin(pr);
    return Vec3{ pp.x + c*scaledXY.x - s*scaledXY.y,
                 pp.y + s*scaledXY.x + c*scaledXY.y,
                 pp.z + localPosition.z * ps.z };
}

inline float Transform::rotation() const {
    if (!m_Owner || !m_Owner->m_Parent) return localRotation;
    return m_Owner->m_Parent->transform.rotation() + localRotation;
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
    const Vec3  pp = p.position();
    const float pr = p.rotation();
    const Vec3  ps = p.scale();
    const Vec2  d{ world.x - pp.x, world.y - pp.y };
    // Обратное вращение на -pr и обратный scale.
    const float c = std::cos(-pr), s = std::sin(-pr);
    const Vec2  unrot{ c*d.x - s*d.y, s*d.x + c*d.y };
    localPosition = Vec3{ unrot.x / ps.x,
                          unrot.y / ps.y,
                          (world.z - pp.z) / ps.z };
}

inline void Transform::SetPosition(Vec2 world) {
    // Preserves текущий world.z - удобно для 2D-кода, не знающего о Z.
    const float curZ = position().z;
    SetPosition(Vec3{ world.x, world.y, curZ });
}

inline void Transform::SetRotation(float world) {
    if (!m_Owner || !m_Owner->m_Parent) { localRotation = world; return; }
    localRotation = world - m_Owner->m_Parent->transform.rotation();
}

inline void Transform::SetZ(float z) {
    // Прямой shortcut в local-z (Unity transform.position.z = ...).
    if (!m_Owner || !m_Owner->m_Parent) { localPosition.z = z; return; }
    const float pz = m_Owner->m_Parent->transform.position().z;
    const float ps = m_Owner->m_Parent->transform.scale().z;
    localPosition.z = (z - pz) / ps;
}

} // namespace Fire2D
