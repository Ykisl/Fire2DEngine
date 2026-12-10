#include "Fire2D/Scene/Serialization/SceneTypeRegistry.h"

#include <utility>

namespace Fire2D {

SceneTypeRegistry& SceneTypeRegistry::Instance() {
    static SceneTypeRegistry registry;
    return registry;
}

bool SceneTypeRegistry::Register(SceneTypeInfo info) {
    std::lock_guard lock(m_Mutex);
    if (info.id == 0) return Fail("scene type id 0 is reserved");
    if (info.name.empty()) return Fail("scene type name must not be empty");
    if (!info.runtimeType) return Fail("scene type '" + info.name + "' has no runtime type");
    if (info.kind == SceneTypeKind::Component && !info.createComponent)
        return Fail("component '" + info.name + "' has no factory");
    if (info.kind == SceneTypeKind::GameObject && !info.createGameObject)
        return Fail("GameObject type '" + info.name + "' has no factory");

    for (const auto& [id, current] : m_Types) {
        if (id != info.id && *current->runtimeType == *info.runtimeType)
            return Fail("C++ type '" + info.name + "' is already registered with another id");
    }

    auto& slot = m_Types[info.id];
    if (!slot) {
        slot = std::make_unique<SceneTypeInfo>(std::move(info));
        return true;
    }
    if (slot->kind != info.kind || slot->name != info.name)
        return Fail("scene type id collision for '" + info.name + "'");
    if (*slot->runtimeType != *info.runtimeType)
        return Fail("scene type id '" + info.name + "' is used by different C++ types");
    return true;
}

const SceneTypeInfo* SceneTypeRegistry::Find(TypeId id) const {
    std::lock_guard lock(m_Mutex);
    const auto it = m_Types.find(id);
    return it == m_Types.end() ? nullptr : it->second.get();
}

const SceneTypeInfo* SceneTypeRegistry::Find(const std::type_info& type) const {
    std::lock_guard lock(m_Mutex);
    for (const auto& [id, info] : m_Types) {
        if (*info->runtimeType == type) return info.get();
    }
    return nullptr;
}

std::vector<SceneTypeInfo> SceneTypeRegistry::RegisteredTypes() const {
    std::lock_guard lock(m_Mutex);
    std::vector<SceneTypeInfo> result;
    result.reserve(m_Types.size());
    for (const auto& [id, info] : m_Types) result.push_back(*info);
    return result;
}

std::string SceneTypeRegistry::LastError() const {
    std::lock_guard lock(m_Mutex);
    return m_LastError;
}

bool SceneTypeRegistry::Fail(std::string message) {
    m_LastError = std::move(message);
    return false;
}

} // namespace Fire2D
