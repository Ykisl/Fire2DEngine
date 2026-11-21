#include "Fire2D/Scene/VolumeManager.h"

#include "Fire2D/Graphics/Volume/VolumeStack.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/Volume.h"

#include <algorithm>
#include <vector>

namespace Fire2D {

void VolumeManager::Evaluate(Graphics::VolumeStack& stack, Math::Vec3 position, RenderLayerMask layerMask) {
    stack.Reset();
    Compact();
    std::vector<const Volume*> volumes;
    volumes.reserve(m_Active.size());
    for (const Volume* v : m_Active) {
        if (!v || !v->profile || !v->IsActiveAndEnabled() || !v->gameObject->IsAlive()) continue;
        if (!layerMask.Includes(v->layer)) continue;
        volumes.push_back(v);
    }
    std::stable_sort(volumes.begin(), volumes.end(),
                     [](const Volume* a, const Volume* b) { return a->priority < b->priority; });
    for (const Volume* v : volumes) {
        const float w = v->WeightAt(position);
        if (w > 0.0f) stack.Apply(*v->profile, w);
    }
}

} // namespace Fire2D
