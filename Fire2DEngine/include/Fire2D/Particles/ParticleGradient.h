#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"
#include <vector>

namespace Fire2D::Particles {

// Multi-key gradient. Keys отсортированы по time∈[0,1], color = RGBA.
// Используется для ColorOverLifetime. Линейная интерполяция компонентов
// (предполагается линейное RGB-пространство — Fire2D::Color уже линейный).
//
// Eval(t) для пустого gradient возвращает белый (identity множитель —
// рендер умножит на per-particle color).
struct ParticleColorKey {
    float          time;
    Fire2D::Color  color;
};

class FIRE2D_EXPORT ParticleGradient {
public:
    ParticleGradient() = default;
    ParticleGradient(std::initializer_list<ParticleColorKey> keys);

    static ParticleGradient Constant(const Fire2D::Color& c);
    // start → end.
    static ParticleGradient Linear(const Fire2D::Color& start,
                                    const Fire2D::Color& end);
    // Типичный fade-out — color остаётся, alpha 1→0.
    static ParticleGradient FadeOut(const Fire2D::Color& c);

    void AddKey(float time, const Fire2D::Color& color);
    void Clear() { m_Keys.clear(); }

    Fire2D::Color Evaluate(float t) const;

    bool Empty() const { return m_Keys.empty(); }
    const std::vector<ParticleColorKey>& Keys() const { return m_Keys; }

private:
    std::vector<ParticleColorKey> m_Keys;
};

} // namespace Fire2D::Particles
