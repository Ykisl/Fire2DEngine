#pragma once

#include "Fire2D/Graphics/BlendShape.h"
#include "Fire2D/Graphics/BlendShapeDelta.h"
#include "Fire2D/Graphics/BoneWeight.h"
#include "Fire2D/Graphics/SubMesh.h"
#include "Fire2D/Graphics/VertexLit.h"
#include "Fire2D/IO/Mesh/MeshTangents.h"
#include "Fire2D/Math/Bounds.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Math/Vec2.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

// Меш на CPU - геометрия ассета без устройства (Unity Mesh.MeshData / данные
// Mesh): вершины, индексы, сабмеши, границы, второй UV, скин и шейпкеи. Её читает
// IO::ReadModelData (запечённая модель), собирает импортёр (Fire2DMeshc) или код;
// из неё создаётся Graphics::Mesh::Create. Строится на любом потоке.
//
//   IO::MeshData d;
//   d.vertices = { ... };  d.indices = { 0, 1, 2 };   // UV сверху вниз, цвет - author
//   d.RecalculateBounds();
//   auto mesh = Graphics::Mesh::Create(d);
//
// Соглашения движка (как у текстур): UV сверху вниз (v = 0 - верх картинки),
// цвет вершин - author-значения (sRGB). Mesh::Create сам переводит под бэкенд
// (переворот v на GL) и в рабочее цветовое пространство.

namespace Fire2D::IO {

struct MeshData {
    std::vector<Graphics::VertexLit>       vertices;
    std::vector<uint32_t>                  indices;      // треугольники
    std::vector<Graphics::SubMesh>         subMeshes;    // пусто - один сабмеш на все индексы
    Math::Bounds                           bounds;       // в пространстве меша (RecalculateBounds)
    std::vector<Math::Vec2>                uv2;          // второй UV (TEXCOORD1), по вершине; пусто - нет

    // Скин (Unity bindposes / boneWeights): bindpose переводит вершину из
    // пространства меша в пространство кости в позе привязки. Пусто - без скина.
    std::vector<Math::Mat4>                bindposes;    // по кости
    std::vector<Graphics::BoneWeight>      boneWeights;  // по вершине

    // Шейпкеи: диапазоны в общей таблице смещений (по возрастанию вершины).
    std::vector<Graphics::BlendShape>      blendShapes;
    std::vector<Graphics::BlendShapeDelta> blendShapeDeltas;

    void RecalculateBounds() {
        if (vertices.empty()) { bounds = {}; return; }
        Math::Vec3 lo{  std::numeric_limits<float>::max(),  std::numeric_limits<float>::max(),
                        std::numeric_limits<float>::max() };
        Math::Vec3 hi{ -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(),
                       -std::numeric_limits<float>::max() };
        for (const auto& v : vertices) {
            lo = { std::min(lo.x, v.position.x), std::min(lo.y, v.position.y), std::min(lo.z, v.position.z) };
            hi = { std::max(hi.x, v.position.x), std::max(hi.y, v.position.y), std::max(hi.z, v.position.z) };
        }
        bounds = Math::Bounds::FromMinMax(lo, hi);
    }

    // Тангенты MikkTSpace по позициям, нормалям и UV (Unity Mesh.RecalculateTangents) -
    // для карт нормалей у процедурного меша; модели их получают из Fire2DMeshc.
    void RecalculateTangents() { IO::RecalculateTangents(vertices, indices); }

    // Индексы и сабмеши в пределах, массивы по вершинам / костям - нужной длины,
    // смещения шейпкеев - на существующие вершины. false - причина в error.
    bool IsValid(std::string* error = nullptr) const {
        auto fail = [&](const char* why) {
            if (error) *error = why;
            return false;
        };
        const std::size_t vc = vertices.size();
        if (vc == 0 || indices.empty())       return fail("empty mesh");
        if (indices.size() % 3 != 0)          return fail("index count is not a multiple of 3");
        for (uint32_t i : indices)
            if (i >= vc)                      return fail("index out of vertex range");
        for (const auto& s : subMeshes)
            if (s.indexCount == 0 || s.indexCount % 3 != 0 || s.indexStart > indices.size() ||
                s.indexCount > indices.size() - s.indexStart)
                                              return fail("submesh range out of index buffer");
        if (!uv2.empty() && uv2.size() != vc) return fail("uv2 does not match the vertex count");
        if (!boneWeights.empty() && boneWeights.size() != vc)
                                              return fail("bone weights do not match the vertex count");
        if (!boneWeights.empty() && bindposes.empty())
                                              return fail("bone weights without bindposes");
        for (const auto& w : boneWeights)
            for (int k = 0; k < 4; ++k) {
                if (!(w.weight[k] >= 0.0f && w.weight[k] <= 1.0001f)) return fail("bone weight out of range");
                if (w.weight[k] > 0.0f && w.boneIndex[k] >= bindposes.size())
                                              return fail("bone index out of range");
            }
        for (const auto& s : blendShapes)
            if (uint64_t(s.deltaStart) + s.deltaCount > blendShapeDeltas.size())
                                              return fail("blend shape deltas out of range");
        for (const auto& d : blendShapeDeltas)
            if (d.vertex >= vc)               return fail("blend shape vertex out of range");
        return true;
    }
};

} // namespace Fire2D::IO
