#pragma once

// Секции .fmesh v2 скинированной модели: кости, веса вершин, шейпкеи и второй
// UV - по сваренным вершинам MeshWriter'а.

#include "ImportScene.h"

#include "Fire2D/IO/Mesh/FmeshHeader.h"

#include <string>
#include <vector>

namespace Fire2D::Meshc {

struct SkinSections {
    std::vector<IO::FmeshBone>            bones;
    std::vector<IO::FmeshSkin>            skin;      // по вершине (если есть кости)
    std::vector<IO::FmeshBlendShape>      blendShapes;
    std::vector<IO::FmeshBlendShapeDelta> deltas;
    std::vector<float>                    uv1;       // 2 на вершину (если есть)
};

// sources[i] - исходная вершина, сварившаяся в вершину i; имена костей и
// шейпкеев дописываются в strings.
void BuildSkinSections(const ImportScene& scene, const std::vector<const ImportVertex*>& sources,
                       std::string& strings, SkinSections& out);

} // namespace Fire2D::Meshc
