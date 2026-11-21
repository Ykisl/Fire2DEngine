#include "Fire2D/Scene/Volume.h"

#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/Scene.h"
#include "Fire2D/Scene/VolumeManager.h"

#include <algorithm>
#include <cmath>

namespace Fire2D {

namespace {

float SafeScale(float s) { return std::abs(s) > 1e-6f ? s : (s < 0.0f ? -1e-6f : 1e-6f); }

} // namespace

Volume* Volume::CreateGlobal(Scene& scene, std::shared_ptr<Graphics::VolumeProfile> profile) {
    auto* go = scene.Instantiate<GameObject>();
    go->name = "Global Volume";
    auto* v = go->AddComponent<Volume>();
    v->profile = profile ? std::move(profile) : std::make_shared<Graphics::VolumeProfile>();
    return v;
}

Volume* Volume::CreateBox(Scene& scene, Math::Vec3 position, Math::Vec3 size, float blendDistance,
                          std::shared_ptr<Graphics::VolumeProfile> profile) {
    auto* go = scene.Instantiate<GameObject>();
    go->name = "Volume";
    go->transform.SetPosition(position);
    auto* v = go->AddComponent<Volume>();
    v->isGlobal      = false;
    v->shape         = VolumeShape::Box;
    v->size          = size;
    v->blendDistance = blendDistance;
    v->profile = profile ? std::move(profile) : std::make_shared<Graphics::VolumeProfile>();
    return v;
}

float Volume::DistanceTo(Math::Vec3 p) const {
    if (isGlobal || !gameObject) return 0.0f;
    const Math::Vec3 pos = gameObject->transform.position();
    const Math::Quat rot = gameObject->transform.rotation();
    const Math::Vec3 sc  = gameObject->transform.scale();
    if (shape == VolumeShape::Sphere) {
        const float s = std::max({ std::abs(sc.x), std::abs(sc.y), std::abs(sc.z) });
        const Math::Vec3 c = pos + rot * (sc * center);
        return std::max(Math::Length(p - c) - std::max(radius, 0.0f) * s, 0.0f);
    }
    // Коробка: точка - в пространство объекта, ближайшая точка коробки - обратно в
    // мир (расстояние честное и при неравномерном масштабе).
    const Math::Vec3 safe{ SafeScale(sc.x), SafeScale(sc.y), SafeScale(sc.z) };
    const Math::Vec3 r     = rot.Conjugate() * (p - pos);
    const Math::Vec3 local = { r.x / safe.x, r.y / safe.y, r.z / safe.z };
    const Math::Vec3 half  = { std::abs(size.x) * 0.5f, std::abs(size.y) * 0.5f, std::abs(size.z) * 0.5f };
    const Math::Vec3 q = { std::clamp(local.x, center.x - half.x, center.x + half.x),
                           std::clamp(local.y, center.y - half.y, center.y + half.y),
                           std::clamp(local.z, center.z - half.z, center.z + half.z) };
    if (q.x == local.x && q.y == local.y && q.z == local.z) return 0.0f;
    return Math::Length(pos + rot * (sc * q) - p);
}

float Volume::WeightAt(Math::Vec3 p) const {
    const float w = std::clamp(weight, 0.0f, 1.0f);
    if (isGlobal) return w;
    const float d = DistanceTo(p);
    if (d <= 0.0f) return w;
    if (blendDistance <= 0.0f || d >= blendDistance) return 0.0f;
    return w * (1.0f - d / blendDistance);
}

bool Volume::IsActiveAndEnabled() const {
    return m_Enabled && gameObject && gameObject->IsActiveInHierarchy();
}

void Volume::OnAttach() {
    Component::OnAttach();
    if (m_Enabled && gameObject && gameObject->IsActiveInHierarchy()) RegisterIntoManager();
}

void Volume::SetEnabled(bool v) {
    if (v == m_Enabled) return;
    m_Enabled = v;
    if (!gameObject || !gameObject->IsActiveInHierarchy()) return;   // подождёт SetActive(true)
    if (v) RegisterIntoManager();
    else   UnregisterFromManager();
}

void Volume::OnHierarchyActivityChanged(bool nowActive) {
    if (!m_Enabled) return;
    if (nowActive) RegisterIntoManager();
    else           UnregisterFromManager();
}

void Volume::RegisterIntoManager() {
    if (m_Registered) return;
    Scene* sc = gameObject ? gameObject->GetScene() : nullptr;
    if (!sc) return;
    sc->VolumeMgr().Register(this);
    m_Registered = true;
}

void Volume::UnregisterFromManager() {
    if (!m_Registered) return;
    Scene* sc = gameObject ? gameObject->GetScene() : nullptr;
    if (sc) sc->VolumeMgr().Unregister(this);
    m_Registered = false;
}

} // namespace Fire2D
