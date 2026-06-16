#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Scene/Behaviour.h"
#include "Fire2D/Scene/ComponentList.h"

namespace Fire2D {

// Менеджер LateUpdate-фазы (после ВСЕХ OnUpdate). Тикает всех
// зарегистрированных Behaviour'ов; OnStart-гейта НЕ применяется
// (matches предыдущее Scene::Update LateUpdate-поведение).
class FIRE2D_EXPORT LateBehaviourManager : public ComponentList<Behaviour> {
public:
    void Tick(float dt);
};

} // namespace Fire2D
