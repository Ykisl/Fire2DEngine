#pragma once

#include "Component.h"
#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/ITransform.h"
#include "Fire2D/Math/Transform2D.h"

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

// Transform — как в Unity.
//
//   Локальная система (прямой доступ к полям, как Unity transform.localPosition):
//       localPosition, localRotation, localScale
//
//   Мировая система (вычисляется по цепочке родителей, как Unity transform.position):
//       position(),   rotation(),   scale()          — геттеры
//       SetPosition(v), SetRotation(r), SetScale(v)  — сеттеры (конвертируют в local)
//
// Если у объекта нет родителя: local == world.
//
// Реализует ITransform — тот же контракт, что у RectTransform для UI.
class FIRE2D_EXPORT Transform : public ITransform {
public:
    Vec2  localPosition = { 0.0f, 0.0f };
    float localRotation = 0.0f;
    Vec2  localScale    = { 1.0f, 1.0f };

    // Snapshot пред. fixed step'а (для render-time interpolation).
    // Engine копирует cur -> prev в начале каждой Scene::FixedUpdate(step),
    // затем OnFixedUpdate / физика двигают cur. На рендере SpriteBatch берёт
    // RenderPosition/RenderRotation которые lerp'ят между prev и cur по alpha
    // = m_FixedAccum / m_FixedStep ∈ [0, 1). Так motion на экране плавный
    // независимо от variance compute-dt vs vsync-display-rate.
    Vec2  prev_localPosition = { 0.0f, 0.0f };
    float prev_localRotation = 0.0f;

    // Мировые координаты (Unity: transform.position/rotation/lossyScale).
    Vec2  position() const override;
    float rotation() const override;
    Vec2  scale()    const override;

    // Установка в мировой системе (Unity: transform.position = v).
    // Автоматически конвертирует в local через обратный transform родителя.
    void SetPosition(Vec2 world) override;
    void SetRotation(float world) override;

    // Render-time interpolated world position/rotation. Используется
    // SpriteBatch'ем — на рендере выдаёт lerp(prev, cur, alpha). При
    // alpha = 0 возвращает позицию пред. фиксированного шага, при alpha → 1
    // → текущую. Walk родительской цепи рекурсивно (каждый уровень
    // интерполируется независимо).
    Vec2  RenderPosition(float alpha) const;
    float RenderRotation(float alpha) const;

    // Snapshot для следующего цикла интерполяции: prev = cur. Вызывается
    // engine'ом в начале каждой Scene::FixedUpdate и в FlushPending для
    // новых объектов (чтобы первый рендер не лерпил из (0,0) в spawn).
    void SnapshotForFixed() {
        prev_localPosition = localPosition;
        prev_localRotation = localRotation;
    }

private:
    friend class GameObject;
    friend class Scene;
    GameObject* m_Owner = nullptr;
};

// Базовый объект сцены — аналог GameObject в Unity.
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
    Transform   transform; // local поля + world getters/setters
    int         layer = 0; // порядок отрисовки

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
    // GetComponent<T>() — FirstOrNull: первый component на объекте который
    //   dynamic_cast<T*> успешно. Ищет и подклассы тоже:
    //     • GetComponent<BoxCollider>()  → найдёт BoxCollider
    //     • GetComponent<Collider>()     → найдёт BoxCollider (родитель совпал!)
    //     • GetComponent<Graphic>()      → найдёт Image или Text
    //     • GetComponent<IPointerHandler>() → найдёт Button (через interface)
    //
    // GetComponents<T>() — std::vector<T*> ВСЕХ компонентов проходящих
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

    // Итерация по всем компонентам объекта. Порядок — implementation-defined
    // (unordered_map). Используется Scene::Update для рассылки OnUpdate/
    // OnLateUpdate каждому Component'у.
    template<typename F>
    void ForEachComponent(F&& fn) {
        for (auto& [tid, c] : m_Components) fn(*c);
    }

    // --- Иерархия ----------------------------------------------------------
    void SetParent(GameObject* parent) {
        if (m_Parent == parent || parent == this) return;
        if (m_Parent) {
            auto& c = m_Parent->m_Children;
            c.erase(std::remove(c.begin(), c.end(), this), c.end());
        }
        m_Parent = parent;
        if (parent) parent->m_Children.push_back(this);
    }

    GameObject*                     GetParent()   const { return m_Parent; }
    const std::vector<GameObject*>& GetChildren() const { return m_Children; }

    // --- Lifecycle ---------------------------------------------------------
    virtual void OnInit()                {}
    virtual void OnStart()               {}
    virtual void OnFixedUpdate(float dt) { (void)dt; }
    virtual void OnUpdate(float dt)      { (void)dt; }
    // OnLateUpdate — после того как ВСЕ OnUpdate завершены. Аналог Unity.
    // Используй для camera-follow, UI-привязок и вещей, которые должны читать
    // финальные позиции других объектов в этом кадре.
    virtual void OnLateUpdate(float dt)  { (void)dt; }
    // OnPreRender — рисуется ДО SpriteBatch всех SpriteRenderer'ов. Для фонов:
    // tilemap, parallax, skybox. Иначе тайлмап рисовался бы поверх персонажей.
    virtual void OnPreRender()           {}
    // OnRender — рисуется ПОСЛЕ SpriteBatch. Для передних эффектов / debug-draw.
    virtual void OnRender()              {}
    virtual void OnDestroy()             {}

    // --- Collision / Trigger events (из PhysicsWorld) ---------------------
    // other — коллайдер другого объекта (other->gameObject даёт сам объект).
    //
    // Trigger events — для isTrigger=true коллайдеров. НЕТ физического
    // отклика, объекты проходят сквозь друг друга, только события.
    virtual void OnTriggerEnter(class Collider* other) { (void)other; }
    virtual void OnTriggerStay (class Collider* other) { (void)other; }
    virtual void OnTriggerExit (class Collider* other) { (void)other; }

    // Collision events — для isTrigger=false коллайдеров с хотя бы одним
    // Rigidbody2D. Физический отклик (push apart + impulse) применяется
    // автоматически. Contact передаётся в Enter; для Stay/Exit — только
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

    Scene* m_Scene          = nullptr;
    bool   m_Started        = false;
    bool   m_PendingDestroy = false;

    GameObject*              m_Parent = nullptr;
    std::vector<GameObject*> m_Children;

    std::unordered_map<std::type_index, std::unique_ptr<Component>> m_Components;
};

// --- Реализация Transform ---------------------------------------------------
// Определяем после GameObject, т.к. нужен доступ к m_Parent и transform родителя.

inline Vec2 Transform::position() const {
    if (!m_Owner || !m_Owner->m_Parent) return localPosition;
    const Transform& p = m_Owner->m_Parent->transform;
    const Vec2  pp = p.position();
    const float pr = p.rotation();
    const Vec2  ps = p.scale();
    const Vec2  scaled{ localPosition.x * ps.x, localPosition.y * ps.y };
    const float c = std::cos(pr), s = std::sin(pr);
    return { pp.x + c*scaled.x - s*scaled.y,
             pp.y + s*scaled.x + c*scaled.y };
}

inline float Transform::rotation() const {
    if (!m_Owner || !m_Owner->m_Parent) return localRotation;
    return m_Owner->m_Parent->transform.rotation() + localRotation;
}

inline Vec2 Transform::scale() const {
    if (!m_Owner || !m_Owner->m_Parent) return localScale;
    const Vec2 ps = m_Owner->m_Parent->transform.scale();
    return { ps.x * localScale.x, ps.y * localScale.y };
}

inline void Transform::SetPosition(Vec2 world) {
    if (!m_Owner || !m_Owner->m_Parent) { localPosition = world; return; }
    const Transform& p = m_Owner->m_Parent->transform;
    const Vec2  pp = p.position();
    const float pr = p.rotation();
    const Vec2  ps = p.scale();
    const Vec2  d{ world.x - pp.x, world.y - pp.y };
    // Обратное вращение на -pr и обратный scale.
    const float c = std::cos(-pr), s = std::sin(-pr);
    const Vec2  unrot{ c*d.x - s*d.y, s*d.x + c*d.y };
    localPosition = { unrot.x / ps.x, unrot.y / ps.y };
}

inline void Transform::SetRotation(float world) {
    if (!m_Owner || !m_Owner->m_Parent) { localRotation = world; return; }
    localRotation = world - m_Owner->m_Parent->transform.rotation();
}

inline Vec2 Transform::RenderPosition(float alpha) const {
    const Vec2 localInterp = {
        prev_localPosition.x + (localPosition.x - prev_localPosition.x) * alpha,
        prev_localPosition.y + (localPosition.y - prev_localPosition.y) * alpha,
    };
    if (!m_Owner || !m_Owner->m_Parent) return localInterp;
    const Transform& p = m_Owner->m_Parent->transform;
    const Vec2  pp = p.RenderPosition(alpha);
    const float pr = p.RenderRotation(alpha);
    const Vec2  ps = p.scale();   // scale interpolation TODO (редко меняется in-frame)
    const Vec2  scaled{ localInterp.x * ps.x, localInterp.y * ps.y };
    const float c = std::cos(pr), s = std::sin(pr);
    return { pp.x + c*scaled.x - s*scaled.y,
             pp.y + s*scaled.x + c*scaled.y };
}

inline float Transform::RenderRotation(float alpha) const {
    const float localInterp =
        prev_localRotation + (localRotation - prev_localRotation) * alpha;
    if (!m_Owner || !m_Owner->m_Parent) return localInterp;
    return m_Owner->m_Parent->transform.RenderRotation(alpha) + localInterp;
}

} // namespace Fire2D
