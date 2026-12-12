#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Core/ApplicationEvent.h"
#include "Fire2D/Scene/Behaviour.h"
#include "Fire2D/Scene/ComponentList.h"

namespace Fire2D {

// Менеджер Update-фазы. Тикает OnUpdate всех зарегистрированных
// (enabled + attached) Behaviour'ов; OnStart фаерится перед первым OnUpdate.
//
// Re-entrancy: snapshot длины ДО цикла - новые Register'ы тикаются СЛЕДУЮЩИЙ
// кадр (Unity parity). Unregister посреди тика - lazy-null, Compact в конце.
class FIRE2D_EXPORT BehaviourManager : public ComponentList<Behaviour> {
public:
    void Tick(float dt);
    void NotifyApplicationEvent(ApplicationEvent event);
};

} // namespace Fire2D
