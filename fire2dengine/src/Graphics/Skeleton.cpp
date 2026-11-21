#include "Fire2D/Graphics/Skeleton.h"

namespace Fire2D::Graphics {

int Skeleton::FindBone(std::string_view name) const {
    for (size_t i = 0; i < bones.size(); ++i)
        if (bones[i].name == name) return int(i);
    return -1;
}

} // namespace Fire2D::Graphics
