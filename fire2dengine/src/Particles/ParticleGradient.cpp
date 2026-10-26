#include "Fire2D/Particles/ParticleGradient.h"

#include <algorithm>

namespace Fire2D::Particles {

ParticleGradient::ParticleGradient(std::initializer_list<ParticleColorKey> keys)
    : m_Keys(keys) {
    std::sort(m_Keys.begin(), m_Keys.end(),
              [](const ParticleColorKey& a, const ParticleColorKey& b) {
                  return a.time < b.time;
              });
}

ParticleGradient ParticleGradient::Constant(const Fire2D::Color& c) {
    ParticleGradient g;
    g.AddKey(0.0f, c);
    g.AddKey(1.0f, c);
    return g;
}

ParticleGradient ParticleGradient::Linear(const Fire2D::Color& start,
                                           const Fire2D::Color& end) {
    ParticleGradient g;
    g.AddKey(0.0f, start);
    g.AddKey(1.0f, end);
    return g;
}

ParticleGradient ParticleGradient::FadeOut(const Fire2D::Color& c) {
    ParticleGradient g;
    g.AddKey(0.0f, c);
    Fire2D::Color end = c;
    end.a = 0.0f;
    g.AddKey(1.0f, end);
    return g;
}

void ParticleGradient::AddKey(float time, const Fire2D::Color& color) {
    auto it = std::lower_bound(
        m_Keys.begin(), m_Keys.end(), time,
        [](const ParticleColorKey& k, float t) { return k.time < t; });
    m_Keys.insert(it, ParticleColorKey{ time, color });
}

Fire2D::Color ParticleGradient::Evaluate(float t) const {
    if (m_Keys.empty()) return Fire2D::Color::White();
    if (m_Keys.size() == 1) return m_Keys.front().color;
    if (t <= m_Keys.front().time) return m_Keys.front().color;
    if (t >= m_Keys.back().time)  return m_Keys.back().color;

    auto it = std::upper_bound(
        m_Keys.begin(), m_Keys.end(), t,
        [](float v, const ParticleColorKey& k) { return v < k.time; });
    const auto& b = *it;
    const auto& a = *(it - 1);
    const float span = b.time - a.time;
    if (span <= 0.0f) return a.color;
    const float u = (t - a.time) / span;
    return Fire2D::Color::Lerp(a.color, b.color, u);
}

} // namespace Fire2D::Particles
