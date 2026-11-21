#include "Fire2D/Graphics/Volume/VolumeComponent.h"

namespace Fire2D::Graphics {

VolumeParameterBase::VolumeParameterBase(VolumeComponent* owner) {
    if (owner) owner->m_Parameters.push_back(this);
}

VolumeComponent::~VolumeComponent() = default;

void VolumeComponent::SetAllOverridesTo(bool state) {
    for (VolumeParameterBase* p : m_Parameters) p->overrideState = state;
}

bool VolumeComponent::AnyOverride() const {
    for (const VolumeParameterBase* p : m_Parameters)
        if (p->overrideState) return true;
    return false;
}

} // namespace Fire2D::Graphics
