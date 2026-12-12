#pragma once

#include <cmath>

namespace Fire2D::detail {

class FixedStepAccumulator {
public:
    // Шаг фиксируем на весь кадр, даже если его изменят из FixedUpdate.
    // Возвращаем сглаженный dt до ограничения догона симуляции.
    float Advance(float dt, float step, float maxDt) {
        m_Step = step;
        // Более широкий допуск ошибочно округлял 3 кадра при 165 Гц
        // (18.18 мс) до 20 мс, ускоряя физику.
        const float n = std::round(dt / step);
        if (n > 0.0f && std::abs(dt - n * step) < 0.0005f)
            dt = n * step;
        m_Accum += maxDt > 0.0f && dt > maxDt ? maxDt : dt;
        return dt;
    }

    bool ConsumeStep() {
        if (m_Accum < m_Step) return false;
        m_Accum -= m_Step;
        return true;
    }

    float Alpha() const { return m_Accum / m_Step; }

private:
    float m_Accum = 0.0f;
    float m_Step = 0.02f;
};

} // namespace Fire2D::detail
