// Action<Args...> - делегат как в C#: функции, методы (свои, const, базового класса),
// лямбды; += / -= (последнее вхождение, список целиком), копия без последующих
// подписок, замена и очистка; изменения во время вызова (добавленный не вызывается,
// снятый - тоже); аргументы по ссылке без копий; подписка компонента в OnEnable и
// отписка в OnDisable (как в Unity).

#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Core/Action.h>
#include <Fire2D/Scene/Behaviour.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/Scene.h>

#include <string>
#include <type_traits>

using namespace Fire2D;

namespace {

std::string g_Log;
int         g_Sum = 0;

void Add(int v)           { g_Sum += v; }
void LogA()               { g_Log += 'A'; }
void LogB()               { g_Log += 'B'; }
void LogC()               { g_Log += 'C'; }
int  AddAndReturn(int v)  { g_Sum += v; return g_Sum; }

struct Counter {
    int  total = 0;
    void Add(int v)            { total += v; }
    void Twice(int v)          { total += 2 * v; }
    void Peek(int v) const     { g_Sum += v + total; }
};

struct Base {
    int  hits = 0;
    void Hit(int)              { ++hits; }
};
struct Derived : Base {};

struct Probe {
    const std::string* seen = nullptr;
    void See(const std::string& s) { seen = &s; }
};

// Подписка в OnEnable, отписка в OnDisable - как в Unity (OnDisable приходит и при
// SetEnabled(false), и при удалении объекта).
struct Listener : Behaviour {
    explicit Listener(Action<int>& s) : source(s) {}
    Action<int>& source;
    int          total = 0;
    void OnEnable() override  { source += { this, &Listener::OnValue }; }
    void OnDisable() override { source -= { this, &Listener::OnValue }; }
    void OnValue(int v)       { total += v; }
};

// Сигнатуры проверяются при компиляции.
static_assert(std::is_constructible_v<Action<int>, void (*)(int)>);
static_assert(std::is_constructible_v<Action<int>, void (*)(const int&)>);
static_assert(!std::is_constructible_v<Action<int>, void (*)(std::string)>, "wrong argument type");
static_assert(!std::is_constructible_v<Action<int>, void (*)(int, int)>, "wrong argument count");
static_assert(!std::is_constructible_v<Action<std::string>, void (*)(std::string&&)>,
              "a handler cannot take the argument by rvalue: every handler gets the same one");
static_assert(std::is_constructible_v<Action<int>, Counter*, void (Counter::*)(int)>);
static_assert(!std::is_constructible_v<Action<int>, Counter*, void (Counter::*)(std::string)>);
static_assert(!std::is_constructible_v<Action<int>, const Counter*, void (Counter::*)(int)>,
              "a non-const method of a const object");
static_assert(std::is_constructible_v<Action<int>, const Counter*, void (Counter::*)(int) const>);

} // namespace

void RunActionTests() {
    Test::Suite suite("Action");

    // ---------- Пустой ----------
    {
        Action<int> a;
        CHECK(!a && a.Count() == 0 && a == nullptr);
        a(5);                     // без подписчиков - ничего
        a.Invoke(5);
        Action<> fromNull = nullptr;
        CHECK(!fromNull);
        void (*none)(int) = nullptr;
        Action<int> fromNullPointer = none;
        CHECK_MSG(!fromNullPointer, "a null function pointer subscribes nothing");
    }

    // ---------- Функции, методы, лямбды ----------
    {
        g_Sum = 0;
        Action<int> a;
        a += &Add;
        a += Add;                 // без & - тоже функция
        a(3);
        CHECK(g_Sum == 6 && a.Count() == 2 && a);

        Counter c1, c2;
        Action<int> m;
        m += { &c1, &Counter::Add };
        m += { &c2, &Counter::Twice };
        m.Invoke(5);
        CHECK_MSG(c1.total == 5 && c2.total == 10, "each method is called on its own object");

        g_Sum = 0;
        const Counter frozen{ 100 };
        Action<int> k = { &frozen, &Counter::Peek };
        k(1);
        CHECK_MSG(g_Sum == 101, "const method of a const object");

        Derived d;
        Action<int> b = { &d, &Base::Hit };
        b(0); b(0);
        CHECK_MSG(d.hits == 2, "a base-class method through a derived pointer");

        int calls = 0;
        Action<int> l = [&calls](int v) { calls += v; };
        Action<int> counter = [n = 0](int) mutable { ++n; g_Sum = n; };
        l(2); l(3);
        counter(0); counter(0); counter(0);
        CHECK(calls == 5);
        CHECK_MSG(g_Sum == 3, "a mutable lambda keeps its state between calls");

        g_Sum = 0;
        Action<int> r = &AddAndReturn;
        r(4);
        CHECK_MSG(g_Sum == 4, "the handler's result is discarded");

        Counter open;
        Action<Counter&, int> o = &Counter::Add;   // метод без объекта: объект - первый аргумент
        o(open, 7);
        CHECK(open.total == 7);
    }

    // ---------- Порядок, повторы, снятие ----------
    {
        g_Log.clear();
        Action<> a;
        a += &LogA; a += &LogB; a += &LogA;
        a();
        CHECK_MSG(g_Log == "ABA", "called in subscription order, a repeat is called again");

        g_Log.clear();
        a -= &LogA;
        a();
        CHECK_MSG(g_Log == "AB", "-= removes the last occurrence (C# Delegate.Remove)");

        a -= &LogC;
        CHECK_MSG(a.Count() == 2, "removing what is not subscribed changes nothing");
        a -= &LogA; a -= &LogB;
        CHECK_MSG(!a && a == nullptr, "the last removal leaves the delegate empty");

        Counter c1, c2;
        Action<int> m;
        m += { &c1, &Counter::Add };
        m -= { &c2, &Counter::Add };
        CHECK_MSG(m.Count() == 1, "same method of another object is a different handler");
        m -= { &c1, &Counter::Twice };
        CHECK_MSG(m.Count() == 1, "another method of the same object is a different handler");
        m -= { &c1, &Counter::Add };
        CHECK(!m);

        int calls = 0;
        Action<> l;
        l += [&calls] { ++calls; };
        l -= [&calls] { ++calls; };
        CHECK_MSG(l.Count() == 1, "a new lambda in -= removes nothing (C#)");
        Action<> h = [&calls] { ++calls; };
        l += h;
        l -= h;
        CHECK_MSG(l.Count() == 1, "the same delegate instance is removed");
    }

    // ---------- Делегат справа: весь список ----------
    {
        g_Log.clear();
        Action<> ab = Action<>(&LogA) + &LogB;
        Action<> all;
        all += ab; all += &LogC; all += ab;
        all();
        CHECK(g_Log == "ABCAB" && all.Count() == 5);

        g_Log.clear();
        all -= ab;
        all();
        CHECK_MSG(g_Log == "ABC", "the last run of the whole list is removed");

        Action<> ba = Action<>(&LogB) + &LogA;
        Action<> x = all - ba;
        CHECK_MSG(x == all, "a list that is not a contiguous run removes nothing");
        CHECK(all - Action<>(&LogC) == ab);
    }

    // ---------- Копия, замена, равенство ----------
    {
        g_Log.clear();
        Action<> a = &LogA;
        Action<> saved = a;
        a += &LogB;
        saved();
        CHECK_MSG(g_Log == "A" && saved.Count() == 1, "a copy does not see later subscriptions (C#)");
        CHECK(a != saved);
        CHECK(saved == Action<>(&LogA));

        g_Log.clear();
        a = &LogC;
        a();
        CHECK_MSG(g_Log == "C" && a.Count() == 1, "assignment replaces all handlers");
        a = nullptr;
        CHECK(!a);

        Counter c;
        Action<int> m1 = { &c, &Counter::Add };
        Action<int> m2 = { &c, &Counter::Add };
        CHECK_MSG(m1 == m2, "equal: same object and method");
        Action<int> l1 = [](int) {};
        Action<int> l2 = l1;
        CHECK(l1 == l2);
        CHECK(l1 != Action<int>([](int) {}));
    }

    // ---------- Изменения во время вызова ----------
    {
        g_Log.clear();
        Action<> a;
        a += [&a] { g_Log += '1'; a += &LogB; };
        a += &LogA;
        a();
        CHECK_MSG(g_Log == "1A", "a handler added during the call is not called this time");
        CHECK(a.Count() == 3);

        g_Log.clear();
        Action<> b;
        b += [&b] { g_Log += '1'; b -= &LogA; };
        b += &LogA;
        b += &LogB;
        b();
        CHECK_MSG(g_Log == "1B", "a handler removed before its turn is not called");

        g_Log.clear();
        Action<> c;
        c += &LogA;
        c += [&c] { g_Log += '1'; c -= &LogA; };
        c += &LogA;
        c();
        CHECK_MSG(g_Log == "A1", "the removed one of two equal handlers is skipped exactly");

        g_Log.clear();
        Action<> d;
        d += [&d] { g_Log += '1'; d = nullptr; };
        d += &LogA;
        d();
        CHECK_MSG(g_Log == "1" && !d, "clearing during the call stops it");

        g_Log.clear();
        Action<> e;
        e += [&e] { g_Log += '1'; e = &LogC; };
        e += &LogA;
        e();
        CHECK_MSG(g_Log == "1", "replaced handlers are not called");

        g_Log.clear();
        Action<int> f;
        f += [&f](int depth) { g_Log += char('0' + depth); if (depth < 2) f(depth + 1); };
        f(0);
        CHECK_MSG(g_Log == "012", "a delegate may be invoked from its own handler");

        g_Log.clear();
        Action<> self;
        Action<> me = [&self, &me] { g_Log += 'S'; self -= me; };
        self += me;
        self += &LogA;
        self();
        self();
        CHECK_MSG(g_Log == "SAA", "a handler may remove itself");
    }

    // ---------- Аргументы ----------
    {
        const std::string text = "hello";
        Probe p;
        Action<const std::string&> s = { &p, &Probe::See };
        s(text);
        CHECK_MSG(p.seen == &text, "Action<const T&> passes the argument without copies");

        std::string got;
        Action<std::string> v = [&got](const std::string& t) { got += t; };
        v += [&got](std::string t) { got += t; };
        v(std::string("ab"));
        CHECK(got == "abab");

        int value = 1;
        Action<int&> out;
        out += [](int& x) { x += 1; };
        out += [](int& x) { x *= 10; };
        out(value);
        CHECK_MSG(value == 20, "Action<T&> - handlers change the caller's variable in turn");

        g_Sum = 0;
        Action<int, int, int> three = [](int a, int b, int c) { g_Sum = a * 100 + b * 10 + c; };
        three(1, 2, 3);
        CHECK(g_Sum == 123);
    }

    // ---------- Компонент: подписка в OnEnable, отписка в OnDisable ----------
    {
        Action<int> onValue;
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        auto* listener = go->AddComponent<Listener>(onValue);
        CHECK(onValue.Count() == 1);
        onValue(4);
        CHECK(listener->total == 4);

        listener->SetEnabled(false);
        CHECK(!onValue);
        listener->SetEnabled(true);
        CHECK(onValue.Count() == 1);

        go->Destroy();
        onValue(1);
        CHECK_MSG(listener->total == 4 && !onValue,
                  "after Destroy() the method is not called (the object no longer ticks either)");
        scene.Update(0.016f);   // PurgeDestroyed -> OnDisable -> отписка
        CHECK_MSG(!onValue, "the component unsubscribed in OnDisable");
        onValue(1);
    }
}
