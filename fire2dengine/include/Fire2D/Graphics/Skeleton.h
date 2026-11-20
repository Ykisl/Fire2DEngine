#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/SkeletonBone.h"

#include <string_view>
#include <vector>

namespace Fire2D::IO { struct FmeshView; }

namespace Fire2D::Graphics {

// Скелет импортированной модели (то, что в Unity - иерархия Transform'ов
// префаба FBX): кости в позе покоя, родитель раньше ребёнка. Индекс кости
// совпадает с индексом bindpose меша. SkinnedMeshRenderer::SetModel создаёт
// по нему объекты-кости.
class FIRE2D_EXPORT Skeleton {
public:
    std::vector<SkeletonBone> bones;

    // Индекс кости по имени, -1 - нет (у одинаковых имён - первая).
    int FindBone(std::string_view name) const;

    // Из разобранного .fmesh; пустой скелет - у модели нет костей.
    static Skeleton FromFmesh(const IO::FmeshView& view);
};

} // namespace Fire2D::Graphics
