#pragma once

#include "Fire2D/Fire2DExport.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Fire2D::Particles {

class ParticleSystem;

// SubEmitter events:
//   Birth   - fires при spawn'е каждой частицы (создаёт лишний spawn-burst
//             в подсистеме на каждую новую частицу).
//   Death   - fires когда частица умирает (классический эффект: rocket
//             dies → spark burst; raindrop hits floor → splash; leaf
//             lands → dust puff).
//   Trigger - manual fire через ParticleSystem::TriggerSubEmitters(tag).
//             Используется когда game-code хочет дёрнуть chain эффектов.
enum class SubEmitterEvent : uint8_t {
    Birth   = 0,
    Death   = 1,
    Trigger = 2,
};

// SubEmitter - описывает chain в другую ParticleSystem. `target` - указатель
// на disabled ParticleSystem в сцене (создаётся как обычный GameObject с
// playOnAwake=false; subsystem.Stop() в OnInit). При событии target'у
// вызывается EmitAt(emitCount, parentParticle.pos, inheritVelocity *
// parentParticle.velocity).
//
// Lifetime: target должен жить дольше parent'а. Обычно - оба создаются в
// OnLoad сцены, target первым.
struct SubEmitter {
    ParticleSystem* target       = nullptr;
    SubEmitterEvent event        = SubEmitterEvent::Death;
    int             emitCount    = 5;
    float           probability  = 1.0f;
    std::string     tag;                  // matching tag для Trigger event'а
    float           inheritVelocity = 0.0f;
};

struct SubEmitterModule {
    bool                    enabled = false;
    std::vector<SubEmitter> emitters;
};

} // namespace Fire2D::Particles
