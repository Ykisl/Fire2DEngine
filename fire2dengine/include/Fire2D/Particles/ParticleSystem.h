#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/SpriteBatch.h"
#include "Fire2D/Particles/ColorOverLifetime.h"
#include "Fire2D/Particles/EmissionModule.h"
#include "Fire2D/Particles/Particle.h"
#include "Fire2D/Particles/ParticleInitModule.h"
#include "Fire2D/Particles/RenderModule.h"
#include "Fire2D/Particles/RotationOverLifetime.h"
#include "Fire2D/Particles/ShapeModule.h"
#include "Fire2D/Particles/SizeOverLifetime.h"
#include "Fire2D/Particles/SubEmitterModule.h"
#include "Fire2D/Particles/VelocityOverLifetime.h"
#include "Fire2D/Scene/GameObject.h"

#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace Fire2D::Particles {

// ParticleSystem - GameObject, как Canvas/Tilemap. Owns pool частиц
// (плотный vector, swap-and-pop при смерти), tick'ает на OnUpdate
// (variable dt), рендерится через внутренний ParticleSystemRenderer-компонент
// (transparent queue 3000) в общем sorted-проходе Scene::Render.
//
// Создание: `Instantiate<ParticleSystem>()` - потом конфигурируй модули
// напрямую (`ps->emission.ratePerSecond = 10;`). Для "trail на движущемся
// объекте" - добавь как child через `SetParent(parentGO)`.
//
// Жизненный цикл:
//   - Play()  - стартует эмиссию (m_State = Playing), сбрасывает таймеры
//   - Stop()  - останавливает эмиссию (живые частицы доигрывают)
//   - Pause() - замораживает всё
//   - Emit(n) - burst на месте (игнорирует state - можно burst'ить когда
//     system не playing, для triggered effects)
//
// Конфигурация: пользователь напрямую правит поля .emission, .shape, .init,
// .velocityOverLifetime и т.д. Все модули - config-structs (см. ParticleModules.h).
//
// Worldspace: частицы хранят position в world coords. Если emitter
// двигается во время эмиссии - старые частицы остаются на своих местах.
// (simulationSpace=Local пока не реализован.)
class FIRE2D_EXPORT ParticleSystem : public GameObject {
public:
    enum class State : uint8_t { Stopped = 0, Playing = 1, Paused = 2 };

    // --- Main config --------------------------------------------------------
    int   capacity     = 256;     // max alive particles
    float duration     = 5.0f;    // emitter duration; -1 = infinite
    bool  loop         = true;
    bool  playOnAwake  = true;

    // --- Modules ------------------------------------------------------------
    EmissionModule        emission;
    ShapeModule           shape;
    ParticleInitModule    init;
    VelocityOverLifetime  velocityOverLifetime;
    SizeOverLifetime      sizeOverLifetime;
    ColorOverLifetime     colorOverLifetime;
    RotationOverLifetime  rotationOverLifetime;
    RenderModule          render;
    SubEmitterModule      subEmitters;

    // --- Global forces ------------------------------------------------------
    Math::Vec2 gravity = { 0, 0 };
    float      drag    = 0.0f;     // linear damping (per-second)

    // --- Lifecycle (GameObject) ---------------------------------------------
    void OnInit()   override;
    void OnStart()  override;
    void OnUpdate(float dt) override;
    void OnDestroy() override;

    // Внутренний рендер - вызывается ParticleSystemRenderer-компонентом из
    // sorted-прохода Scene::Render. Не вызывать вручную.
    void RenderParticles();

    // --- Runtime control ----------------------------------------------------
    void Play();
    void Stop();
    void Pause();
    bool IsPlaying() const { return m_State == State::Playing; }
    bool IsAlive()   const { return !m_Particles.empty(); }
    State GetState() const { return m_State; }

    // Burst - emit N частиц немедленно. Работает в любом state.
    void Emit(int count);
    // Emit с переопределённой позицией (world). Используется SubEmitter'ом.
    void EmitAt(int count, Math::Vec2 worldPos, Math::Vec2 inheritVel);

    // Fire'ит все SubEmitter'ы с event=Trigger и matching tag.
    // (Birth/Death event'ы fire'ятся автоматически по lifecycle частиц.)
    void TriggerSubEmitters(std::string_view tag);

    // Read-only views.
    int  AliveCount() const { return static_cast<int>(m_Particles.size()); }
    const std::vector<Particle>& Particles() const { return m_Particles; }

private:
    // Внутренние методы.
    void   AdvanceParticles(float dt);
    void   ProcessEmission(float dt);
    void   SpawnOne();
    void   SpawnOneAt(Math::Vec2 worldPos, Math::Vec2 inheritVel);
    void   FireSubEmittersForEvent(SubEmitterEvent ev, const Particle& p);
    float  Rand01();
    float  RandRange(float a, float b);

    std::vector<Particle> m_Particles;
    State                 m_State = State::Stopped;
    float                 m_Time  = 0.0f;        // время текущего duration-цикла
    float                 m_EmitAccumulator = 0; // dt-аккумулятор для ratePerSecond

    // Per-system PRNG - детерминированный, fast.
    std::mt19937 m_Rng{ 0x12345 };

    // SpriteBatch - каждая система рисует своим батчем (разные текстуры/blend).
    Graphics::SpriteBatch m_Batch{ 1024 };
};

} // namespace Fire2D::Particles
