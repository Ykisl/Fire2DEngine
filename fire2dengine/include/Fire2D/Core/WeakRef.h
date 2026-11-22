#pragma once

#include "Fire2D/Core/ObjectLifetime.h"

#include <cstddef>
#include <memory>
#include <type_traits>

namespace Fire2D {

// WeakRef<T> - ссылка на объект сцены (GameObject, Component и их наследники), которая
// сама становится пустой, когда объект уничтожен (как UE TWeakObjectPtr; в Unity
// уничтоженный объект == null). Указатель на чужой объект, который может уйти раньше
// тебя (цель пули, преследуемый игрок, выбранная кнопка), держи так, а не голым T*:
// голый указатель после конца кадра висит.
//
//   WeakRef<Enemy> m_Target = enemy;
//   if (Enemy* e = m_Target.Get()) e->TakeDamage(10);   // nullptr сразу после Destroy()
//   if (m_Target) m_Target->Stun();
//   m_Target = nullptr;
//
// - Пустая сразу после Destroy() (как GetComponent и поиск по сцене), а не только после
//   освобождения памяти в конце кадра. Компонент уходит вместе со своим объектом.
// - Сравнение - по объекту: `ref == ptr`, `ref == nullptr` (уничтоженный == nullptr).
// - T в объявлении поля может быть неполным типом; создание из T* требует полного.
// - Цена: копия shared_ptr на флаг объекта (флаг заводится при первой ссылке на объект).
template <typename T>
class WeakRef {
public:
    WeakRef() = default;
    WeakRef(std::nullptr_t) {}
    WeakRef(T* object) : m_Object(object) {
        if (object) m_Life = object->Lifetime();
    }
    template <typename U>
        requires std::is_convertible_v<U*, T*>
    WeakRef(const WeakRef<U>& other) : m_Object(other.m_Object), m_Life(other.m_Life) {}

    T* Get() const { return m_Life && m_Life->alive ? m_Object : nullptr; }
    T* operator->() const { return Get(); }
    T& operator*() const { return *Get(); }
    explicit operator bool() const { return Get() != nullptr; }

    friend bool operator==(const WeakRef& a, const WeakRef& b) { return a.Get() == b.Get(); }
    friend bool operator==(const WeakRef& a, const T* b) { return a.Get() == b; }
    friend bool operator==(const WeakRef& a, std::nullptr_t) { return a.Get() == nullptr; }

private:
    template <typename> friend class WeakRef;

    T*                                    m_Object = nullptr;
    std::shared_ptr<const ObjectLifetime> m_Life;
};

} // namespace Fire2D
