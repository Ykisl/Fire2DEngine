#pragma once

#include "Fire2D/IO/Serialization/Types.h"
#include "Fire2D/Scene/GameObject.h"

#include <functional>
#include <unordered_map>
#include <vector>

namespace Fire2D {

struct SceneWriteContext {
    std::unordered_map<const void*, IO::Serialization::ObjectId> ids;
};

struct SceneReadContext {
    struct Target {
        GameObject* gameObject = nullptr;
        Component* component = nullptr;
    };

    std::unordered_map<IO::Serialization::ObjectId, Target> targets;
    std::vector<std::function<bool(SceneReadContext&, IO::Serialization::Error&)>> pending;
};

} // namespace Fire2D
