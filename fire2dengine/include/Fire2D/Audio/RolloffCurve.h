#pragma once

#include <algorithm>
#include <vector>

namespace Fire2D {

// Пользовательская кривая затухания для AudioRolloffMode::Custom. Кусочно-
// линейная: Evaluate(t) для t in [0,1] (0 = на minDistance, 1 = на
// maxDistance). Пустая кривая -> 1.0 (нет затухания).
//
// Самодостаточна намеренно: Audio-слой не зависит от Particles (иначе было бы
// незаконное ребро Audio -> Particles в layering-DAG). Header-only (inline) -
// нет out-of-line символов, через DLL-границу проходит без экспорта.
//
// Thread-model: кривую СТАВИТ game-thread (через AudioSource-компонент до Play)
// и трактует как immutable пока voice прикреплён; audio-thread только читает
// (Evaluate - const). НЕ мутируй кривую во время воспроизведения.
struct RolloffCurve {
    struct Key {
        float t     = 0.0f;   // [0,1]
        float value = 1.0f;   // множитель громкости
    };

    void AddKey(float t, float value) {
        Key k{ t, value };
        auto it = std::lower_bound(m_Keys.begin(), m_Keys.end(), t,
            [](const Key& a, float v) { return a.t < v; });
        m_Keys.insert(it, k);
    }

    float Evaluate(float t) const {
        if (m_Keys.empty())            return 1.0f;
        if (t <= m_Keys.front().t)     return m_Keys.front().value;
        if (t >= m_Keys.back().t)      return m_Keys.back().value;
        for (std::size_t i = 1; i < m_Keys.size(); ++i) {
            if (t <= m_Keys[i].t) {
                const Key& a = m_Keys[i - 1];
                const Key& b = m_Keys[i];
                const float span = b.t - a.t;
                const float f    = span > 1e-6f ? (t - a.t) / span : 0.0f;
                return a.value + (b.value - a.value) * f;
            }
        }
        return m_Keys.back().value;
    }

    bool        Empty() const { return m_Keys.empty(); }
    void        Clear()       { m_Keys.clear(); }
    std::size_t KeyCount() const { return m_Keys.size(); }

private:
    std::vector<Key> m_Keys;  // отсортированы по t (AddKey держит порядок)
};

} // namespace Fire2D
