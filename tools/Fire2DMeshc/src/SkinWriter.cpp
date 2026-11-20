#include "SkinWriter.h"

#include <algorithm>
#include <cstring>

namespace Fire2D::Meshc {

void BuildSkinSections(const ImportScene& scene, const std::vector<const ImportVertex*>& sources,
                       std::string& strings, SkinSections& out) {
    auto addString = [&](const std::string& s, uint32_t& off, uint32_t& len) {
        off = uint32_t(strings.size()); len = uint32_t(s.size());
        strings.append(s);
    };

    for (const ImportBone& ib : scene.bones) {
        IO::FmeshBone b{};
        addString(ib.name, b.nameOffset, b.nameLength);
        b.parent = ib.parent;
        std::memcpy(b.position,    ib.position,    sizeof b.position);
        std::memcpy(b.rotation,    ib.rotation,    sizeof b.rotation);
        std::memcpy(b.scale,       ib.scale,       sizeof b.scale);
        std::memcpy(b.inverseBind, ib.inverseBind, sizeof b.inverseBind);
        out.bones.push_back(b);
    }
    if (!scene.bones.empty()) {
        out.skin.reserve(sources.size());
        for (const ImportVertex* v : sources) {
            IO::FmeshSkin s{};
            std::memcpy(s.bones,   v->bones,   sizeof s.bones);
            std::memcpy(s.weights, v->weights, sizeof s.weights);
            out.skin.push_back(s);
        }
    }
    if (scene.hasUv1) {
        out.uv1.reserve(sources.size() * 2);
        for (const ImportVertex* v : sources) { out.uv1.push_back(v->uv1[0]); out.uv1.push_back(v->uv1[1]); }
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

    std::vector<IO::FmeshBlendShapeDelta> deltas;
    for (const ImportBlendShape& shape : scene.blendShapes) {
        deltas.clear();
        for (const ImportBlendShapeDelta& d : shape.deltas) {
            if (d.point >= pointCount) continue;   // точка без треугольников
            for (uint32_t k = first[d.point]; k < first[d.point + 1]; ++k) {
                IO::FmeshBlendShapeDelta fd{};
                fd.vertex = list[k];
                std::memcpy(fd.position, d.position, sizeof fd.position);
                std::memcpy(fd.normal,   d.normal,   sizeof fd.normal);
                deltas.push_back(fd);
            }
        }
        std::sort(deltas.begin(), deltas.end(),
                  [](const auto& a, const auto& b) { return a.vertex < b.vertex; });
        IO::FmeshBlendShape bs{};
        addString(shape.name, bs.nameOffset, bs.nameLength);
        bs.deltaStart = uint32_t(out.deltas.size());
        for (const auto& d : deltas) {
            // Одна вершина дважды - смещения складываются.
            if (out.deltas.size() > bs.deltaStart && out.deltas.back().vertex == d.vertex) {
                auto& last = out.deltas.back();
                for (int c = 0; c < 3; ++c) { last.position[c] += d.position[c]; last.normal[c] += d.normal[c]; }
            } else {
                out.deltas.push_back(d);
            }
        }
        bs.deltaCount = uint32_t(out.deltas.size()) - bs.deltaStart;
        out.blendShapes.push_back(bs);
    }
}

} // namespace Fire2D::Meshc
