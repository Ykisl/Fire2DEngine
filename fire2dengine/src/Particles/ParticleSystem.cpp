#include "Fire2D/Particles/ParticleSystem.h"

#include "Fire2D/Graphics/RenderContext.h"
#include "Fire2D/Graphics/Sprite.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Math/Math.h"
#include "Fire2D/Scene/Renderer.h"

#include <algorithm>
#include <cmath>

namespace Fire2D::Particles {

using namespace Math;

namespace {

// Внутренний Renderer-компонент. Не-батчируемый: ParticleSystem рисует
// собственным SpriteBatch (per-system - разные текстуры/blend между системами),
// дренит scene-батчи перед своим draw'ом.
class ParticleSystemRenderer : public Renderer {
public:
    ParticleSystem* system = nullptr;

    // Границ живых частиц нет (рисует свой батч) - система не отсекается.
    std::optional<Math::Bounds> WorldBounds() const override { return std::nullopt; }

    void Render(Graphics::RenderContext& ctx) override {
        if (!IsEnabled() || !system) return;
        ctx.FlushBatches();
        system->RenderParticles();
    }
};

} // namespace

// --- Helpers ----------------------------------------------------------------

float ParticleSystem::Rand01() {
    // mt19937 → [0, 1) uniformly. /UINT32_MAX даёт 32-bit precision (хватает).
    return static_cast<float>(m_Rng()) * (1.0f / 4294967296.0f);
}

float ParticleSystem::RandRange(float a, float b) {
    if (a == b) return a;
    return a + (b - a) * Rand01();
}

namespace {

Color LerpColor(const Color& a, const Color& b, float t) {
    return { a.r + (b.r - a.r) * t,
             a.g + (b.g - a.g) * t,
             a.b + (b.b - a.b) * t,
             a.a + (b.a - a.a) * t };
}

} // namespace

// --- Lifecycle --------------------------------------------------------------

void ParticleSystem::OnInit() {
    // Регистрируемся в общий sorted-проход через Renderer-компонент. Заменяет
    // legacy OnRender override на GameObject. Material null - default queue
    // 3000 (Transparent), что и нужно для частиц.
    auto* r = AddComponent<ParticleSystemRenderer>();
    r->system = this;
}

void ParticleSystem::OnStart() {
    if (playOnAwake) Play();
}

void ParticleSystem::OnDestroy() {
    m_Particles.clear();
    m_State = State::Stopped;
}

void ParticleSystem::OnUpdate(float dt) {
    if (m_State == State::Paused) return;
    // dt-clamp - большие dt (alt-tab, breakpoint) дают teleport. Capping
    // защищает particles от провала в gravity сквозь весь мир.
    if (dt > 0.1f) dt = 0.1f;

    AdvanceParticles(dt);

    if (m_State == State::Playing) {
        ProcessEmission(dt);

        // Tick m_Time + handle loop / duration end.
        m_Time += dt;
        if (duration > 0.0f && m_Time >= duration) {
            if (loop) {
                m_Time -= duration;
                // Reset burst fired-flags для нового цикла.
                for (auto& b : emission.bursts) b.fired = false;
            } else {
                // Done emitting; existing particles still live out.
                m_State = State::Stopped;
            }
        }
    }
}

// --- Runtime control --------------------------------------------------------

void ParticleSystem::Play() {
    m_State = State::Playing;
    m_Time  = 0.0f;
    m_EmitAccumulator = 0.0f;
    for (auto& b : emission.bursts) b.fired = false;
}

void ParticleSystem::Stop() {
    m_State = State::Stopped;
}

void ParticleSystem::Pause() {
    m_State = State::Paused;
}

void ParticleSystem::Emit(int count) {
    for (int i = 0; i < count; ++i) SpawnOne();
}

void ParticleSystem::EmitAt(int count, Vec2 worldPos, Vec2 inheritVel) {
    for (int i = 0; i < count; ++i) {
        SpawnOneAt(worldPos, inheritVel);
    }
}

void ParticleSystem::TriggerSubEmitters(std::string_view tag) {
    if (!subEmitters.enabled) return;
    // Эмулируем "родительскую частицу" в позиции своего GameObject'а.
    Particle fake{};
    fake.position = transform.position();
    fake.velocity = { 0, 0 };
    for (const auto& sub : subEmitters.emitters) {
        if (sub.event != SubEmitterEvent::Trigger) continue;
        if (sub.target == nullptr) continue;
        if (sub.tag != tag) continue;
        if (sub.probability < 1.0f && Rand01() > sub.probability) continue;
        sub.target->EmitAt(sub.emitCount, fake.position,
                            fake.velocity * sub.inheritVelocity);
    }
}

// --- Emission ---------------------------------------------------------------

void ParticleSystem::ProcessEmission(float dt) {
    if (!emission.enabled) return;

    // Continuous rate.
    if (emission.ratePerSecond > 0.0f) {
        m_EmitAccumulator += emission.ratePerSecond * dt;
        while (m_EmitAccumulator >= 1.0f) {
            m_EmitAccumulator -= 1.0f;
            SpawnOne();
        }
    }

    // Bursts - fire'ятся когда m_Time проходит через time'у burst'а.
    for (auto& burst : emission.bursts) {
        if (burst.fired) continue;
        if (m_Time >= burst.time) {
            if (burst.probability >= 1.0f || Rand01() < burst.probability) {
                for (int i = 0; i < burst.count; ++i) SpawnOne();
            }
            burst.fired = true;
        }
    }
}

// --- Spawn ------------------------------------------------------------------

void ParticleSystem::SpawnOne() {
    // World spawn position = emitter transform + shape offset.
    const Vec2 emitterPos = transform.position();
    Vec2 spawnOffset{ 0, 0 };
    Vec2 spawnDir{ 0, 1 };   // default up (для Cone)
    bool useShapeDir = false;

    switch (shape.shape) {
        case EmitterShape::Point:
            break;
        case EmitterShape::Circle: {
            // Uniform внутри disk: sqrt(rand) для равномерности по area.
            const float r = std::sqrt(Rand01()) * shape.radius;
            const float a = Rand01() * 6.28318530718f;
            spawnOffset = { std::cos(a) * r, std::sin(a) * r };
            break;
        }
        case EmitterShape::Box:
            spawnOffset.x = (Rand01() * 2.0f - 1.0f) * shape.halfSize.x;
            spawnOffset.y = (Rand01() * 2.0f - 1.0f) * shape.halfSize.y;
            break;
        case EmitterShape::Cone: {
            const float angOffset = (Rand01() * 2.0f - 1.0f) * shape.coneAngle;
            const float a = shape.coneDirection + angOffset;
            spawnDir = { std::cos(a), std::sin(a) };
            useShapeDir = true;
            break;
        }
    }

    Vec2 worldSpawn = emitterPos + spawnOffset;

    // Compute initial velocity.
    const float speed = RandRange(init.speedMin, init.speedMax);
    Vec2 vel{ 0, 0 };
    if (speed != 0.0f) {
        if (useShapeDir) {
            vel = spawnDir * speed;
        } else if (init.speedRandomDirection) {
            const float a = Rand01() * 6.28318530718f;
            vel = { std::cos(a) * speed, std::sin(a) * speed };
        } else {
            // Default direction = up (cone direction = π/2).
            vel = { std::cos(shape.coneDirection) * speed,
                    std::sin(shape.coneDirection) * speed };
        }
    }

    SpawnOneAt(worldSpawn, vel);
}

void ParticleSystem::SpawnOneAt(Vec2 worldPos, Vec2 velocityOverride) {
    if (static_cast<int>(m_Particles.size()) >= capacity) return;

    Particle p{};
    p.position    = worldPos;
    p.velocity    = velocityOverride;
    p.age         = 0.0f;
    p.lifetime    = RandRange(init.lifetimeMin, init.lifetimeMax);
    p.startSize   = RandRange(init.sizeMin, init.sizeMax);
    p.rotation    = RandRange(init.rotationMin, init.rotationMax);
    p.angularVel  = RandRange(init.angularVelMin, init.angularVelMax);

    // Color - interp между min/max покомпонентно.
    const float ct = Rand01();
    p.startColor = LerpColor(init.colorMin, init.colorMax, ct);

    // Sprite pick.
    if (!render.textures.empty() && render.randomSprite && render.textures.size() > 1) {
        const uint32_t idx = m_Rng() % render.textures.size();
        p.spriteIndex = static_cast<uint16_t>(idx);
    } else {
        p.spriteIndex = 0;
    }

    // Per-particle seed для sin-wind разнообразия.
    p.seed = static_cast<uint16_t>(m_Rng() & 0xFFFF);

    m_Particles.push_back(p);

    // Birth subemitters.
    FireSubEmittersForEvent(SubEmitterEvent::Birth, m_Particles.back());
}

// --- Update -----------------------------------------------------------------

void ParticleSystem::AdvanceParticles(float dt) {
    const bool useVOL = velocityOverLifetime.enabled;
    const bool useRot = rotationOverLifetime.enabled;
    const float dragFactor = drag > 0.0f ? std::max(0.0f, 1.0f - drag * dt) : 1.0f;

    // Backward iterate для swap-and-pop при смерти.
    for (size_t i = m_Particles.size(); i > 0; ) {
        --i;
        Particle& p = m_Particles[i];

        p.age += dt;
        if (p.age >= p.lifetime) {
            // Death - fire subemitters, swap-and-pop.
            FireSubEmittersForEvent(SubEmitterEvent::Death, p);
            if (i + 1 != m_Particles.size())
                m_Particles[i] = m_Particles.back();
            m_Particles.pop_back();
            continue;
        }

        // Apply gravity.
        p.velocity = p.velocity + gravity * dt;

        // Apply VelocityOverLifetime force + sin-wind.
        if (useVOL) {
            p.velocity = p.velocity + velocityOverLifetime.force * dt;

            if (velocityOverLifetime.sinAmplitude != 0.0f) {
                const float phase = (static_cast<float>(p.seed) * 0.0001f);
                const float boost = velocityOverLifetime.sinAmplitude *
                    std::sin(phase + velocityOverLifetime.sinFrequency * p.age);
                p.velocity.x += boost * dt;
            }
        }

        // Drag.
        if (drag > 0.0f) {
            p.velocity.x *= dragFactor;
            p.velocity.y *= dragFactor;
        }

        // Speed-multiplier curve (применяется к величине velocity).
        if (useVOL && !velocityOverLifetime.speedMultiplier.Empty()) {
            const float t = p.age / p.lifetime;
            const float mult = velocityOverLifetime.speedMultiplier.Evaluate(t);
            p.velocity.x *= mult;
            p.velocity.y *= mult;
        }

        // Integrate position.
        p.position = p.position + p.velocity * dt;

        // Rotation.
        float omega = p.angularVel;
        if (useRot) {
            const float t = p.age / p.lifetime;
            omega += rotationOverLifetime.angularVel.Evaluate(t);
        }
        p.rotation += omega * dt;
    }
}

// --- SubEmitter dispatch ----------------------------------------------------

void ParticleSystem::FireSubEmittersForEvent(SubEmitterEvent ev, const Particle& p) {
    if (!subEmitters.enabled) return;
    for (const auto& sub : subEmitters.emitters) {
        if (sub.event != ev) continue;
        if (sub.target == nullptr) continue;
        if (sub.probability < 1.0f && Rand01() > sub.probability) continue;
        const Vec2 inherited = p.velocity * sub.inheritVelocity;
        sub.target->EmitAt(sub.emitCount, p.position, inherited);
    }
}

// --- Render -----------------------------------------------------------------

void ParticleSystem::RenderParticles() {
    if (m_Particles.empty()) return;
    if (render.textures.empty())  return;

    const bool useColor = colorOverLifetime.enabled;
    const bool useSize  = sizeOverLifetime.enabled;

    m_Batch.Begin();
    for (const Particle& p : m_Particles) {
        const float t = p.lifetime > 0.0f ? p.age / p.lifetime : 0.0f;

        Color finalColor = p.startColor;
        if (useColor) {
            const Color over = colorOverLifetime.gradient.Evaluate(t);
            finalColor = { finalColor.r * over.r,
                           finalColor.g * over.g,
                           finalColor.b * over.b,
                           finalColor.a * over.a };
        }

        float finalSize = p.startSize;
        if (useSize) finalSize *= sizeOverLifetime.curve.Evaluate(t);

        // Sprite pick.
        const size_t idx = p.spriteIndex < render.textures.size()
            ? p.spriteIndex : 0;
        auto tex = render.textures[idx];
        if (!tex) continue;

        Graphics::Sprite s;
        s.texture  = tex;
        s.position = Math::Vec3{ p.position };   // explicit Vec2→Vec3 (z=0)
        s.size     = { finalSize, finalSize };
        s.origin   = { 0.5f, 0.5f };
        // Particle.rotation - 2D Z-axis float, в Quat-Sprite через pure-Z fast path.
        s.rotation = Math::Quat::FromAxisAngle(Math::Vec3{ 0.0f, 0.0f, 1.0f }, p.rotation);
        s.color    = finalColor;
        m_Batch.Draw(s);
    }
    m_Batch.End();
}

} // namespace Fire2D::Particles
