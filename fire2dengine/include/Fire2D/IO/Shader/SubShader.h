#pragma once

#include "Fire2D/IO/Shader/ShaderPass.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Fire2D::IO {

// SubShader (Unity): теги (`"Queue" = "Transparent"`) + pass'ы.
struct SubShader {
    std::vector<std::pair<std::string, std::string>> tags;   // в порядке файла
    std::vector<ShaderPass>                          passes;

    // Значение тега; nullptr - тега нет.
    const std::string* FindTag(std::string_view key) const {
        for (const auto& [k, v] : tags)
            if (k == key) return &v;
        return nullptr;
    }
};

} // namespace Fire2D::IO
