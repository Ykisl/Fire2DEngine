#pragma once

// Скелет, веса вершин, шейпкеи и второй UV скинированной модели - по сваренным
// вершинам MeshWriter'а, сразу в IO::ModelData.

#include "ImportScene.h"

#include "Fire2D/IO/Mesh/ModelData.h"

#include <vector>

namespace Fire2D::Meshc {

// sources[i] - исходная вершина, сварившаяся в вершину i.
void BuildSkinSections(const ImportScene& scene, const std::vector<const ImportVertex*>& sources,
                       IO::ModelData& out);

} // namespace Fire2D::Meshc
