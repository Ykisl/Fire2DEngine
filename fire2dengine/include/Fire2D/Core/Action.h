#pragma once

#include "Fire2D/Core/Log.h"
#include "Fire2D/Core/ObjectLifetime.h"
#include "Fire2D/Fire2DExport.h"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace Fire2D {

template <typename... Args>
class Action;

namespace detail {

// Номер подписки: два одинаковых обработчика в одном списке различимы - снятый во
// время вызова пропускается точно, даже если такой же подписан ещё раз. Один счётчик
// на процесс (в движке): номера не повторяются и между игрой и движком в DLL-сборке.
FIRE2D_EXPORT std::uint64_t NextActionHandlerId();

// Функция, статический метод, лямбда, функтор: вызывается с аргументами делегата.
template <typename F, typename Self, typename... Args>
concept ActionHandler =
    !std::is_same_v<std::remove_cvref_t<F>, Self> &&
    !std::is_same_v<std::remove_cvref_t<F>, std::nullptr_t> &&
    !std::is_member_object_pointer_v<std::decay_t<F>> &&
    std::is_invocable_v<std::decay_t<F>&, Args&...>;

// Метод объекта T.
template <typename T, typename M, typename... Args>
concept ActionMethod =
    std::is_member_function_pointer_v<M> && std::is_invocable_v<M, T*, Args&...>;

// Объект с флагом жизни (GameObject, Component и наследники - см. ObjectLifetime).
template <typename T>
concept HasObjectLifetime = requires(const T* t) {
    { t->Lifetime() } -> std::convertible_to<std::shared_ptr<const ObjectLifetime>>;
};

} // namespace detail

// Action<Args...> - делегат как в C# (System.Action, Action<T1>, Action<T1, T2> ...):
// список обработчиков, вызываются по порядку подписки одной строкой.
//
//   Action<>          onDeath;                    // C# Action (без параметров - <>)
//   Action<int>       onDamage;                   // C# Action<int>
//   Action<int, Vec2> onHit;                      // C# Action<int, Vector2>
//
//   onDamage += &PlaySound;                       // свободная функция / статический метод
//   onDamage += { this, &HealthBar::OnDamage };   // метод объекта (C#: += bar.OnDamage)
//   onDamage += [this](int d) { m_Hp -= d; };     // лямбда / функтор
//   onDamage -= { this, &HealthBar::OnDamage };   // снять (последнее вхождение, как в C#)
//   onDamage(10);  onDamage.Invoke(10);           // вызвать всех
//   if (onDamage) { ... }                         // есть подписчики (C#: onDamage != null)
//   onDamage = &PlaySound;                        // заменить всех одним
//   onDamage = nullptr;                           // снять всех
//
// - Обработчик - всё, что вызывается с аргументами делегата: `void f(int)`,
//   `void f(const int&)`, метод базового класса; результат отбрасывается. Неподходящая
//   сигнатура - ошибка компиляции. Аргументы `Action<T&&>` запрещены (один аргумент
//   получают все обработчики - бери T или const T&).
// - Снятие - по равенству (C# Delegate.Remove): функция - по адресу, метод - объект +
//   метод, лямбда - только тот же экземпляр делегата: `Action<int> h = [](int) {};
//   ev += h; ev -= h;` (новая лямбда в `-=` ничего не снимет, как в C#). Делегат справа
//   от `+=` / `-=` - весь его список (снимается последнее вхождение подряд).
// - Копия дешёвая: список общий и неизменяемый, `+=` / `-=` строят новый. `auto saved =
//   ev; ev += x;` - в saved x нет (как в C#).
// - Во время вызова: обработчик, добавленный в этот вызов, не попадает (как в C#);
//   снятый, до которого очередь ещё не дошла, не вызывается (в C# вызывается - там
//   сборщик мусора; здесь снятый обработчик часто значит удалённый объект).
// - Методы объектов сцены (GameObject, Component и наследники) защищены: после Destroy()
//   объекта метод больше не вызывается - и в этом кадре, и после освобождения памяти,
//   даже если объект не отписался (Count / bool / == его не считают; запись уходит при
//   следующем `+=` / `-=`). Отписываться всё равно правильно - как в Unity, подписка в
//   OnEnable, отписка в OnDisable (Behaviour; приходит и при удалении объекта).
//   Лямбды и методы прочих объектов не отслеживаются: лямбда с `this` компонента
//   переживёт компонент - бери метод `{ this, &T::M }` или отписывайся.
// - Удалять сам делегат из его же обработчика нельзя (делегат на объекте сцены - можно:
//   память живёт до конца кадра).
// - Один поток: подписка и вызов из разных потоков одновременно - гонка.
template <typename... Args>
class Action {
    static_assert((!std::is_rvalue_reference_v<Args> && ...),
                  "Action<T&&>: every handler gets the same arguments - take T or const T&");

public:
    Action() = default;
    Action(std::nullptr_t) {}

    // Функция, статический метод, лямбда, функтор. Нулевой указатель на функцию - пустой.
    template <typename F>
        requires detail::ActionHandler<F, Action, Args...>
    Action(F&& handler) {
        using D = std::decay_t<F>;
        Handler h;
        if constexpr (std::is_pointer_v<D> || std::is_member_function_pointer_v<D>) {
            const D pointer = handler;
            if (pointer == nullptr) return;
            Store(h, pointer);
            h.invoke = &CallPointer<D>;
            h.equal  = &SamePointer<D>;
        } else {
            h.functor = std::make_shared<D>(std::forward<F>(handler));
            h.invoke  = &CallFunctor<D>;
            h.equal   = &SameFunctor;
        }
        m_List = Single(std::move(h));
    }

    // Метод объекта: `{ this, &Player::OnHit }`. const-объект - const-метод.
    template <typename T, typename M>
        requires detail::ActionMethod<T, M, Args...>
    Action(T* target, M method) {
        if (target == nullptr || method == nullptr) {
            FIRE2D_ERROR("Action: method of a null object (or a null method) - nothing subscribed");
            return;
        }
        Handler h;
        h.target = target;
        if constexpr (detail::HasObjectLifetime<T>) h.life = target->Lifetime();
        Store(h, method);
        h.invoke = &CallMethod<T, M>;
        h.equal  = &SamePointer<M>;
        m_List = Single(std::move(h));
    }

    // Добавить обработчики `other` в конец (C# Delegate.Combine).
    Action& operator+=(const Action& other) {
        if (!other.m_List) return *this;
        if (!m_List) {
            m_List = other.m_List;   // список неизменяемый - можно делить
            return *this;
        }
        auto list = std::make_shared<List>(Alive(*m_List));
        for (const Handler& h : *other.m_List) {
            if (!h.Alive()) continue;
            list->push_back(h);
            list->back().id = detail::NextActionHandlerId();
        }
        Assign(std::move(list));
        return *this;
    }

    // Снять последнее вхождение списка `other` подряд (C# Delegate.Remove); нет - без изменений.
    Action& operator-=(const Action& other) {
        if (!m_List || !other.m_List) return *this;
        const List mine   = Alive(*m_List);
        const List theirs = Alive(*other.m_List);
        if (theirs.empty() || theirs.size() > mine.size()) return *this;
        for (std::size_t start = mine.size() - theirs.size() + 1; start-- > 0;) {
            if (!MatchesAt(mine, start, theirs)) continue;
            auto list = std::make_shared<List>();
            list->reserve(mine.size() - theirs.size());
            list->insert(list->end(), mine.begin(), mine.begin() + start);
            list->insert(list->end(), mine.begin() + start + theirs.size(), mine.end());
            Assign(std::move(list));
            return *this;
        }
        return *this;
    }

    friend Action operator+(Action a, const Action& b) { a += b; return a; }
    friend Action operator-(Action a, const Action& b) { a -= b; return a; }

    // Те же обработчики в том же порядке (C# равенство делегатов). `ev == nullptr` - пустой.
    friend bool operator==(const Action& a, const Action& b) {
        if (a.m_List == b.m_List) return true;
        const List x = a.m_List ? Alive(*a.m_List) : List{};
        const List y = b.m_List ? Alive(*b.m_List) : List{};
        if (x.size() != y.size()) return false;
        for (std::size_t i = 0; i < x.size(); ++i)
            if (!Same(x[i], y[i])) return false;
        return true;
    }

    // Вызвать обработчики по порядку подписки. Пустой - ничего (без C# NullReferenceException).
    void Invoke(Args... args) const {
        const std::shared_ptr<const List> list = m_List;   // снимок: обработчики могут менять делегат
        if (!list) return;
        for (const Handler& h : *list) {
            if (!h.Alive()) continue;                                   // объект метода уничтожен
            if (m_List != list && !Contains(m_List, h.id)) continue;   // снят во время вызова
            h.invoke(h, args...);
        }
    }
    void operator()(Args... args) const { Invoke(args...); }

    explicit operator bool() const { return Count() > 0; }

    // Обработчики, которые будут вызваны (C# GetInvocationList().Length).
    std::size_t Count() const {
        std::size_t n = 0;
        if (m_List)
            for (const Handler& h : *m_List) n += h.Alive() ? 1 : 0;
        return n;
    }

private:
    // Указатель на метод у MSVC - до 24 байт (класс с виртуальным наследованием).
    static constexpr std::size_t kPointerSize = 4 * sizeof(void*);

    struct Handler {
        void (*invoke)(const Handler&, Args&...)      = nullptr;
        bool (*equal)(const Handler&, const Handler&) = nullptr;   // равенство + тип сохранённого
        const void*                           target = nullptr;    // объект метода
        std::shared_ptr<const ObjectLifetime> life;                // флаг объекта сцены
        alignas(void*) unsigned char pointer[kPointerSize] = {};   // функция / метод
        std::shared_ptr<void>                 functor;             // лямбда / функтор
        std::uint64_t                         id = 0;

        bool Alive() const { return !life || life->alive; }
    };
    using List = std::vector<Handler>;

    template <typename P>
    static void Store(Handler& h, P p) {
        static_assert(sizeof(P) <= kPointerSize && std::is_trivially_copyable_v<P>);
        std::memcpy(h.pointer, &p, sizeof(P));
    }
    template <typename P>
    static P Load(const Handler& h) {
        P p;
        std::memcpy(&p, h.pointer, sizeof(P));
        return p;
    }

    template <typename P>
    static void CallPointer(const Handler& h, Args&... args) {
        std::invoke(Load<P>(h), args...);
    }
    template <typename T, typename M>
    static void CallMethod(const Handler& h, Args&... args) {
        std::invoke(Load<M>(h), static_cast<T*>(const_cast<void*>(h.target)), args...);
    }
    template <typename F>
    static void CallFunctor(const Handler& h, Args&... args) {
        std::invoke(*static_cast<F*>(h.functor.get()), args...);
    }

    template <typename P>
    static bool SamePointer(const Handler& a, const Handler& b) {
        return a.target == b.target && Load<P>(a) == Load<P>(b);
    }
    static bool SameFunctor(const Handler& a, const Handler& b) { return a.functor == b.functor; }
    static bool Same(const Handler& a, const Handler& b) { return a.equal == b.equal && a.equal(a, b); }

    // Без обработчиков уничтоженных объектов: адрес объекта может достаться новому, и
    // мёртвая запись не должна совпасть с его подпиской.
    static List Alive(const List& list) {
        List out;
        out.reserve(list.size());
        for (const Handler& h : list)
            if (h.Alive()) out.push_back(h);
        return out;
    }
    static bool MatchesAt(const List& list, std::size_t start, const List& part) {
        for (std::size_t i = 0; i < part.size(); ++i)
            if (!Same(list[start + i], part[i])) return false;
        return true;
    }
    static bool Contains(const std::shared_ptr<const List>& list, std::uint64_t id) {
        if (!list) return false;
        for (const Handler& h : *list)
            if (h.id == id) return true;
        return false;
    }
    static std::shared_ptr<const List> Single(Handler h) {
        h.id = detail::NextActionHandlerId();
        auto list = std::make_shared<List>();
        list->push_back(std::move(h));
        return list;
    }
    void Assign(std::shared_ptr<List> list) {
        if (list->empty()) m_List.reset();
        else               m_List = std::move(list);
    }

    std::shared_ptr<const List> m_List;   // null - пусто
};

} // namespace Fire2D
