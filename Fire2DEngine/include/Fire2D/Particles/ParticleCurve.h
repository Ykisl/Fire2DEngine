#pragma once

#include "Fire2D/Fire2DExport.h"
#include <vector>

namespace Fire2D::Particles {

// Multi-key piecewise-linear curve. Keys отсортированы по time∈[0,1],
// value - произвольный float. Используется для VelocityOverLifetime
// (scale-множитель), SizeOverLifetime, RotationOverLifetime.
//
// Eval(t) - линейная интерполяция между соседними keys; вне диапазона
// clamp'ится к крайним. Пустая curve возвращает 1.0 (identity множитель).
//
// Конструкторы: либо AddKey(t, v) в порядке роста t, либо передать
// vector keys в ctor'е (он сортируется автоматически).
struct ParticleKey {
    float time;
    float value;
};

class FIRE2D_EXPORT ParticleCurve {
public:
    ParticleCurve() = default;
    ParticleCurve(std::initializer_list<ParticleKey> keys);

    // Constant curve - все значения = v.
    static ParticleCurve Constant(float v);
    // Линейная - start → end.
    static ParticleCurve Linear(float start, float end);

    void AddKey(float time, float value);
    void Clear() { m_Keys.clear(); }

    // t ∈ [0,1] - за пределами clamp. Возвращает 1.0 если curve пуста.
    float Evaluate(float t) const;

    bool Empty() const { return m_Keys.empty(); }
    const std::vector<ParticleKey>& Keys() const { return m_Keys; }

private:
    std::vector<ParticleKey> m_Keys;
};

} // namespace Fire2D::Particles
