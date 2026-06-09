#include "Fire2D/Particles/ParticleCurve.h"

#include <algorithm>

namespace Fire2D::Particles {

ParticleCurve::ParticleCurve(std::initializer_list<ParticleKey> keys)
    : m_Keys(keys) {
    std::sort(m_Keys.begin(), m_Keys.end(),
              [](const ParticleKey& a, const ParticleKey& b) {
                  return a.time < b.time;
              });
}

ParticleCurve ParticleCurve::Constant(float v) {
    ParticleCurve c;
    c.AddKey(0.0f, v);
    c.AddKey(1.0f, v);
    return c;
}

ParticleCurve ParticleCurve::Linear(float start, float end) {
    ParticleCurve c;
    c.AddKey(0.0f, start);
    c.AddKey(1.0f, end);
    return c;
}

void ParticleCurve::AddKey(float time, float value) {
    // Insert при сохранении сортировки по time.
    auto it = std::lower_bound(
        m_Keys.begin(), m_Keys.end(), time,
        [](const ParticleKey& k, float t) { return k.time < t; });
    m_Keys.insert(it, ParticleKey{ time, value });
}

float ParticleCurve::Evaluate(float t) const {
    if (m_Keys.empty()) return 1.0f;
    if (m_Keys.size() == 1) return m_Keys.front().value;
    if (t <= m_Keys.front().time) return m_Keys.front().value;
    if (t >= m_Keys.back().time)  return m_Keys.back().value;

    // Найти segment [i, i+1] такой что keys[i].time <= t < keys[i+1].time.
    auto it = std::upper_bound(
        m_Keys.begin(), m_Keys.end(), t,
        [](float v, const ParticleKey& k) { return v < k.time; });
    const ParticleKey& b = *it;
    const ParticleKey& a = *(it - 1);
    const float span = b.time - a.time;
    if (span <= 0.0f) return a.value;
    const float u = (t - a.time) / span;
    return a.value + (b.value - a.value) * u;
}

} // namespace Fire2D::Particles
