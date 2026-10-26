#pragma once

#include <algorithm>
#include <vector>

namespace Fire2D {

// Шаблон управления коллекцией компонентов, к которым менеджер обращается
// каждый кадр (Unity-like dispatch). Заменяет per-frame dynamic_cast гейтинг
// на физическое отсутствие disabled-компонентов в списке.
//
// Snapshot Tick pattern (для re-entrancy safety):
//   - Unregister - "lazy-null": слот в m_Active зануляется, НЕ erase'ится
//     (иначе мы поломали бы индекс в активном цикле итерации).
//   - Compact() - один-раз-в-конце-Tick erase всех nullptr-слотов (O(N)).
//   - Register - всегда push_back в конец. Если Tick захватил snapshot_len
//     ДО Register, новый компонент обрабатывается в СЛЕДУЮЩЕМ тике.
//
// Не предполагается thread-safe (вся сцена однопоточная по Unity-конвенции).
template<typename T>
class ComponentList {
public:
    // Регистрация компонента. Идемпотентна (дубли не добавляются - редкий
    // случай, когда обёртка Behaviour::SetEnabled вдруг попытается дважды).
    void Register(T* item) {
        if (!item) return;
        // Линейный поиск дублей - O(N), но Register вызывается на
        // SetEnabled(true)/OnAttach транзишене, не на hot path.
        for (T* existing : m_Active) {
            if (existing == item) return;
        }
        m_Active.push_back(item);
    }

    // Lazy-null. Безопасно вызывать во время Tick: текущий цикл увидит
    // nullptr и пропустит элемент.
    void Unregister(T* item) {
        if (!item) return;
        for (auto& slot : m_Active) {
            if (slot == item) { slot = nullptr; return; }
        }
    }

    // Уплотнение - удаляет все nullptr-слоты. Менеджер вызывает в конце
    // своего Tick (или вручную, перед сортировкой - см. RendererManager).
    void Compact() {
        m_Active.erase(
            std::remove(m_Active.begin(), m_Active.end(), static_cast<T*>(nullptr)),
            m_Active.end());
    }

    // Полная очистка (Scene::Clear).
    void Clear() {
        m_Active.clear();
    }

    // Количество живых (non-null) элементов. Для тестов; O(N).
    std::size_t Size() const {
        std::size_t n = 0;
        for (T* p : m_Active) if (p) ++n;
        return n;
    }

    // Сырой доступ - можно содержать nullptr слоты (между Unregister и Compact).
    const std::vector<T*>& Snapshot() const { return m_Active; }

protected:
    std::vector<T*> m_Active;
};

} // namespace Fire2D
