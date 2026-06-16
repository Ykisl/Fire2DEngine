#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/Behaviour.h"
#include "Fire2D/Scene/ComponentList.h"

namespace Fire2D {

// Менеджер FixedUpdate-фазы. Тикает только тех Behaviour'ов, которые УЖЕ
// получили OnStart в Update-фазе (Unity-parity: Component'ы, добавленные
// между FlushPending и текущим FixedUpdate без Update-prelude, пропускают
// первый FixedUpdate).
class FIRE2D_EXPORT FixedBehaviourManager : public ComponentList<Behaviour> {
public:
    void Tick(float dt);
};

} // namespace Fire2D
