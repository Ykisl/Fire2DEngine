#include "Fire2D/Scene/Component.h"

#include "Fire2D/Scene/GameObject.h"

namespace Fire2D {

std::shared_ptr<const ObjectLifetime> Component::Lifetime() const {
    if (!m_Life) {
        m_Life = std::make_shared<ObjectLifetime>();
        m_Life->alive = !gameObject || gameObject->IsAlive();   // объект уже уничтожен - сразу мёртв
    }
    return m_Life;
}

} // namespace Fire2D
