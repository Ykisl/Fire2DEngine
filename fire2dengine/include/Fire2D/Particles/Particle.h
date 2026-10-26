#pragma once

#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Math/Vec2.h"

#include <cstdint>

namespace Fire2D::Particles {

// POD-state одной частицы. ParticleSystem хранит pool из них в плотном
// vector<Particle>; dead slots используются alive-индекс'ом + swap-and-pop
// при смерти (никаких free-list'ов, плотный массив для кэша).
//
// Размер: 8 floats + 1 int = 36 байт. На capacity=1024 - 36 KB на систему.
struct Particle {
    Math::Vec2     position;      // world-space
    Math::Vec2     velocity;      // world-space, units/sec
    Fire2D::Color  startColor;    // умножается на ColorOverLifetime.Evaluate(t)
    float          startSize;     // умножается на SizeOverLifetime.Evaluate(t)
    float          rotation;      // радианы
    float          angularVel;    // rad/sec
    float          age;           // секунды с рождения
    float          lifetime;      // секунды до смерти
    uint16_t       spriteIndex;   // индекс в RenderModule::sprites; 0 если 1 sprite
    uint16_t       seed;          // per-particle RNG (для NoiseField / per-particle phase)
};

} // namespace Fire2D::Particles
