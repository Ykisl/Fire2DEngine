#include "Fire2D/Graphics/Volume/VolumeStack.h"

#include "Fire2D/Graphics/Volume/VolumeProfile.h"

#include <algorithm>

namespace Fire2D::Graphics {

VolumeStack::VolumeStack()  = default;
VolumeStack::~VolumeStack() = default;
VolumeStack::VolumeStack(VolumeStack&&) noexcept            = default;
VolumeStack& VolumeStack::operator=(VolumeStack&&) noexcept = default;

VolumeStack::VolumeStack(const VolumeStack& other) { *this = other; }

VolumeStack& VolumeStack::operator=(const VolumeStack& other) {
    if (this == &other) return *this;
    m_Components.clear();
    for (const auto& [type, src] : other.m_Components) {
        Entry& e = Ensure(type, src.create);
        const auto dst = e.current->Parameters();
        const auto from = src.current->Parameters();
        for (std::size_t i = 0; i < dst.size() && i < from.size(); ++i) {
            dst[i]->SetValue(*from[i]);
            dst[i]->overrideState = from[i]->overrideState;
        }
    }
    return *this;
}

VolumeStack::Entry& VolumeStack::Ensure(std::type_index type, std::unique_ptr<VolumeComponent> (*create)()) const {
    auto it = m_Components.find(type);
    if (it != m_Components.end()) return it->second;
    Entry e;
    e.current  = create();
    e.defaults = create();
    e.create   = create;
    return m_Components.emplace(type, std::move(e)).first->second;
}

void VolumeStack::Reset() {
    for (auto& [type, e] : m_Components) {
        const auto dst = e.current->Parameters();
        const auto src = e.defaults->Parameters();
        for (std::size_t i = 0; i < dst.size() && i < src.size(); ++i) {
            dst[i]->SetValue(*src[i]);
            dst[i]->overrideState = false;
        }
    }
}

void VolumeStack::Apply(const VolumeProfile& profile, float weight) {
    weight = std::clamp(weight, 0.0f, 1.0f);
    if (!(weight > 0.0f)) return;   // и NaN
    for (const auto& c : profile.Components()) {
        if (!c || !c->active || !c->m_Create) continue;
        const VolumeComponent& source = *c;
        Entry& e = Ensure(typeid(source), c->m_Create);
        const auto dst = e.current->Parameters();
        const auto src = source.Parameters();
        for (std::size_t i = 0; i < dst.size() && i < src.size(); ++i) {
            if (!src[i]->overrideState) continue;
            dst[i]->overrideState = true;
            dst[i]->Interp(*src[i], weight);
        }
    }
}

} // namespace Fire2D::Graphics
