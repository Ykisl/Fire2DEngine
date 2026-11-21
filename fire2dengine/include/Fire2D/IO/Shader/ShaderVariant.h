#pragma once

#include "Fire2D/IO/Shader/ShaderProgramBlobs.h"

#include <cstdint>
#include <vector>

namespace Fire2D::IO {

// Вариант pass'а - одна комбинация multi_compile keyword'ов (бит i - keyword i
// pass'а), скомпилированная под все цели.
struct ShaderVariant {
    uint64_t                        keywordMask = 0;
    std::vector<ShaderProgramBlobs> blobsPerTarget;
};

} // namespace Fire2D::IO
