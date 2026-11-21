#include "SkinWriter.h"

#include <algorithm>
#include <cstring>

namespace Fire2D::Meshc {

void BuildSkinSections(const ImportScene& scene, const std::vector<const ImportVertex*>& sources,
                       IO::ModelData& out) {
    IO::MeshData& mesh = out.mesh;
    for (const ImportBone& ib : scene.bones) {
        Graphics::SkeletonBone b;
        b.name          = ib.name;
        b.parent        = ib.parent;
        b.localPosition = { ib.position[0], ib.position[1], ib.position[2] };
        b.localRotation = { ib.rotation[0], ib.rotation[1], ib.rotation[2], ib.rotation[3] };
        b.localScale    = { ib.scale[0], ib.scale[1], ib.scale[2] };
        out.bones.push_back(std::move(b));
        Math::Mat4 bind;
        std::memcpy(bind.m, ib.inverseBind, sizeof bind.m);
        mesh.bindposes.push_back(bind);
    }
    if (!scene.bones.empty()) {
        mesh.boneWeights.reserve(sources.size());
        for (const ImportVertex* v : sources) {
            Graphics::BoneWeight w;
            std::memcpy(w.boneIndex, v->bones,   sizeof w.boneIndex);
            std::memcpy(w.weight,    v->weights, sizeof w.weight);
            mesh.boneWeights.push_back(w);
        }
    }
    if (scene.hasUv1) {
        mesh.uv2.reserve(sources.size());
        for (const ImportVertex* v : sources) mesh.uv2.push_back({ v->uv1[0], v->uv1[1] });
    }
    if (scene.blendShapes.empty()) return;

    // Точка -> сваренные вершины (у точки их несколько: швы UV/нормалей).
    uint32_t pointCount = 0;
    for (const ImportVertex* v : sources) pointCount = std::max(pointCount, v->point + 1);
    std::vector<uint32_t> first(size_t(pointCount) + 1, 0), list(sources.size());
    for (const ImportVertex* v : sources) ++first[v->point + 1];
    for (size_t p = 0; p < pointCount; ++p) first[p + 1] += first[p];
    std::vector<uint32_t> fill(first.begin(), first.end() - 1);
    for (uint32_t i = 0; i < sources.size(); ++i) list[fill[sources[i]->point]++] = i;

    std::vector<Graphics::BlendShapeDelta> deltas;
    for (const ImportBlendShape& shape : scene.blendShapes) {
        deltas.clear();
        for (const ImportBlendShapeDelta& d : shape.deltas) {
            if (d.point >= pointCount) continue;   // точка без треугольников
            for (uint32_t k = first[d.point]; k < first[d.point + 1]; ++k)
                deltas.push_back({ list[k], { d.position[0], d.position[1], d.position[2] },
                                            { d.normal[0],   d.normal[1],   d.normal[2] } });
        }
        std::sort(deltas.begin(), deltas.end(),
                  [](const auto& a, const auto& b) { return a.vertex < b.vertex; });
        Graphics::BlendShape bs;
        bs.name       = shape.name;
        bs.deltaStart = uint32_t(mesh.blendShapeDeltas.size());
        for (const auto& d : deltas) {
            // Одна вершина дважды - смещения складываются.
            if (mesh.blendShapeDeltas.size() > bs.deltaStart && mesh.blendShapeDeltas.back().vertex == d.vertex) {
                auto& last = mesh.blendShapeDeltas.back();
                last.deltaPosition = last.deltaPosition + d.deltaPosition;
                last.deltaNormal   = last.deltaNormal + d.deltaNormal;
            } else {
                mesh.blendShapeDeltas.push_back(d);
            }
        }
        bs.deltaCount = uint32_t(mesh.blendShapeDeltas.size()) - bs.deltaStart;
        mesh.blendShapes.push_back(std::move(bs));
    }
}

} // namespace Fire2D::Meshc
