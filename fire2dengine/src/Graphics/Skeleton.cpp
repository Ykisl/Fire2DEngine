#include "Fire2D/Graphics/Skeleton.h"

#include "Fire2D/IO/Mesh/Fmesh.h"

namespace Fire2D::Graphics {

int Skeleton::FindBone(std::string_view name) const {
    for (size_t i = 0; i < bones.size(); ++i)
        if (bones[i].name == name) return int(i);
    return -1;
}

Skeleton Skeleton::FromFmesh(const IO::FmeshView& view) {
    Skeleton s;
    s.bones.resize(view.header.boneCount);
    for (uint32_t i = 0; i < view.header.boneCount; ++i) {
        const IO::FmeshBone b = view.Bone(i);
        SkeletonBone& dst = s.bones[i];
        dst.name          = std::string(view.String(b.nameOffset, b.nameLength));
        dst.parent        = b.parent;
        dst.localPosition = { b.position[0], b.position[1], b.position[2] };
        dst.localRotation = { b.rotation[0], b.rotation[1], b.rotation[2], b.rotation[3] };
        dst.localScale    = { b.scale[0], b.scale[1], b.scale[2] };
    }
    return s;
}

} // namespace Fire2D::Graphics
