// SkinningTests - скинированные модели без GPU:
//   * модель из настоящего Fire2DMeshc (tests/EngineTests/meshes/Skinned.fbx),
//     прочитанная IO::ReadModelData: скелет (кости без весов тоже), поза покоя ==
//     привязка, веса, шейпкей, второй UV, фильтры --include / --exclude-shape;
//     запись -> файл импортёра байт в байт;
//   * ReadModelData отвергает битые секции скелета / весов / шейпкеев;
//   * CPU-скиннинг (SkinVertices) и шейпкеи (ApplyBlendShape).
// GPU-часть (SkinnedMeshRenderer, Mesh::Create) - в RenderTests.

#include "TestHarness.h"
#include "Suites.h"

#include "Fire2D/Graphics/Skeleton.h"
#include "Fire2D/Graphics/Skinning.h"
#include "Fire2D/IO/Mesh/ModelSerialization.h"
#include "Fire2D/Math/Mat4.h"
#include "Fire2D/Math/Quat.h"

#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace Fire2D;

namespace {

std::vector<uint8_t> ReadBytes(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() };
}

#if defined(FIRE2D_TEST_MESH_OUT)
std::string Out(const char* name) { return std::string(FIRE2D_TEST_MESH_OUT) + "/" + name; }
#endif

Math::Mat4 LocalMatrix(const Graphics::SkeletonBone& b) {
    return Math::Mat4::Translation(b.localPosition) * b.localRotation.ToMat4() * Math::Mat4::Scale(b.localScale);
}

std::vector<Math::Mat4> WorldMatrices(const std::vector<Graphics::SkeletonBone>& bones) {
    std::vector<Math::Mat4> w(bones.size());
    for (size_t i = 0; i < bones.size(); ++i)
        w[i] = bones[i].parent < 0 ? LocalMatrix(bones[i]) : w[size_t(bones[i].parent)] * LocalMatrix(bones[i]);
    return w;
}

double MaxDeviationFromIdentity(const Math::Mat4& m) {
    double d = 0.0;
    for (int i = 0; i < 16; ++i) d = std::fmax(d, std::fabs(m.m[i] - ((i % 5 == 0) ? 1.0 : 0.0)));
    return d;
}

uint32_t FindVertex(const IO::MeshData& m, float x, float y) {
    for (uint32_t i = 0; i < m.vertices.size(); ++i) {
        const Math::Vec3 p = m.vertices[i].position;
        if (std::fabs(p.x - x) < 1e-5f && std::fabs(p.y - y) < 1e-5f) return i;
    }
    return ~0u;
}

// Прочитать фикстуру; false - нет файла / битая.
bool Load(const std::vector<uint8_t>& blob, IO::ModelData& m, std::string* why = nullptr) {
    return !blob.empty() && IO::ReadModelData(blob.data(), blob.size(), m, why);
}

bool Near(Math::Vec3 a, Math::Vec3 b, float eps = 1e-5f) {
    return std::fabs(a.x - b.x) < eps && std::fabs(a.y - b.y) < eps && std::fabs(a.z - b.z) < eps;
}

} // namespace

void RunSkinningTests() {
    Test::Suite s("Skinning");

    // ---------- CPU-скиннинг: смесь матриц, нормаль, границы ----------
    {
        std::vector<Graphics::VertexLit> in(2), out(2);
        in[0].position = { 1, 0, 0 }; in[0].normal = { 0, 0, 1 };
        in[1].position = { 0, 1, 0 }; in[1].normal = { 1, 0, 0 };
        std::vector<Graphics::BoneWeight> w(2);
        w[0].boneIndex[0] = 0; w[0].weight[0] = 0.5f;   // половина - на месте,
        w[0].boneIndex[1] = 1; w[0].weight[1] = 0.5f;   // половина - сдвиг на 2 по X
        // Вершина 1 без весов - как есть.
        const Math::Mat4 skin[2] = { Math::Mat4::Identity(), Math::Mat4::Translation({ 2, 0, 0 }) };
        Math::Bounds b;
        Graphics::SkinVertices(in, w, skin, out, &b);
        CHECK(Near(out[0].position, { 2, 0, 0 }));
        CHECK(Near(out[0].normal, { 0, 0, 1 }));
        CHECK(Near(out[1].position, { 0, 1, 0 }));
        CHECK(Near(b.Min(), { 0, 0, 0 }) && Near(b.Max(), { 2, 1, 0 }));

        // Масштаб 2 - нормаль остаётся единичной; кость вне таблицы пропускается.
        w[1].boneIndex[0] = 0; w[1].weight[0] = 1.0f;
        w[1].boneIndex[1] = 7; w[1].weight[1] = 0.0f;
        const Math::Mat4 scaled[1] = { Math::Mat4::Scale({ 2, 2, 2 }) };
        Graphics::SkinVertices(in, w, scaled, out);
        CHECK(Near(out[1].position, { 0, 2, 0 }));
        CHECK(Near(out[1].normal, { 1, 0, 0 }));
        w[1].boneIndex[0] = 9;                           // единственная кость - вне таблицы
        Graphics::SkinVertices(in, w, scaled, out);
        CHECK(Near(out[1].position, { 0, 1, 0 }));

        // Шейпкей: доля веса, вершина вне меша игнорируется.
        std::vector<Graphics::VertexLit> m = in;
        const Graphics::BlendShapeDelta d[2] = { { 1, { 0, 0, 0.5f }, { 0, 0.2f, 0 } },
                                                 { 5, { 9, 9, 9 },    { 0, 0, 0 } } };
        Graphics::ApplyBlendShape(m, d, 0.5f);
        CHECK(Near(m[1].position, { 0, 1, 0.25f }));
        CHECK(Near(m[1].normal, { 1, 0.1f, 0 }));
        CHECK(Near(m[0].position, { 1, 0, 0 }));
    }

#if defined(FIRE2D_TEST_MESH_OUT)
    // ---------- Fire2DMeshc: Skinned.fbx -> модель со скелетом ----------
    auto blob = ReadBytes(Out("Skinned.fmesh"));
    IO::ModelData model;
    std::string why;
    CHECK_MSG(Load(blob, model, &why), why.empty() ? "Skinned.fmesh" : why.c_str());
    if (model.mesh.vertices.empty()) return;
    const IO::MeshData& mesh = model.mesh;
    CHECK(IO::WriteModelData(model) == blob);   // запись == кук импортёра байт в байт

    CHECK(mesh.vertices.size() == 4);   // Hidden (невидимый) не импортирован
    CHECK(mesh.indices.size() == 6);
    CHECK(model.bones.size() == 4 && mesh.bindposes.size() == 4);
    Graphics::Skeleton sk;
    sk.bones = model.bones;
    if (sk.bones.size() == 4) {
        // Арматура (Null) и концевая кость без весов - тоже кости.
        CHECK(sk.bones[0].name == "Armature" && sk.bones[0].parent == -1);
        CHECK(sk.bones[1].name == "Root"     && sk.bones[1].parent == 0);
        CHECK(sk.bones[2].name == "Tip"      && sk.bones[2].parent == 1);
        CHECK(sk.bones[3].name == "End"      && sk.bones[3].parent == 2);
        CHECK(Near(sk.bones[2].localPosition, { 0, 1, 0 }));
        CHECK(Near(sk.bones[3].localPosition, { 0, 0.5f, 0 }));
        CHECK(sk.FindBone("Tip") == 2 && sk.FindBone("Nope") == -1);

        // Поза покоя = поза привязки: мир кости * bindpose = единичная.
        const auto world = WorldMatrices(sk.bones);
        double dev = 0.0;
        for (uint32_t i = 0; i < 4; ++i) dev = std::fmax(dev, MaxDeviationFromIdentity(world[i] * mesh.bindposes[i]));
        CHECK_NEAR(dev, 0.0, 1e-5);

        // Веса: низ - Root (1), верх - Tip (2).
        const uint32_t bottom = FindVertex(mesh, 1, 0), top = FindVertex(mesh, 1, 2), topLeft = FindVertex(mesh, 0, 2);
        CHECK(bottom != ~0u && top != ~0u && topLeft != ~0u);
        CHECK(mesh.boneWeights.size() == 4);
        if (bottom != ~0u && top != ~0u && topLeft != ~0u && mesh.boneWeights.size() == 4) {
            const Graphics::BoneWeight& sb = mesh.boneWeights[bottom];
            const Graphics::BoneWeight& st = mesh.boneWeights[top];
            CHECK(sb.boneIndex[0] == 1 && std::fabs(sb.weight[0] - 1.0f) < 1e-6f && sb.weight[1] == 0.0f);
            CHECK(st.boneIndex[0] == 2 && std::fabs(st.weight[0] - 1.0f) < 1e-6f);

            // Шейпкей Smile: два верхних, +0.5 по Z.
            CHECK(mesh.blendShapes.size() == 1 && mesh.blendShapeDeltas.size() == 2);
            if (mesh.blendShapes.size() == 1) {
                const Graphics::BlendShape& bs = mesh.blendShapes[0];
                CHECK(bs.name == "Smile");
                CHECK(bs.deltaCount == 2);
                for (uint32_t k = 0; k < bs.deltaCount; ++k) {
                    const Graphics::BlendShapeDelta& d = mesh.blendShapeDeltas[bs.deltaStart + k];
                    CHECK(d.vertex == top || d.vertex == topLeft);
                    CHECK_NEAR(d.deltaPosition.z, 0.5, 1e-6);
                }
            }

            // Второй UV: top-down (v -> 1 - v), за пределами 0..1 - как есть.
            CHECK(mesh.uv2.size() == 4);
            if (mesh.uv2.size() == 4) {
                const Math::Vec2 a = mesh.uv2[FindVertex(mesh, 0, 0)], c = mesh.uv2[top];
                CHECK_NEAR(a.x, 0.5, 1e-6); CHECK_NEAR(a.y, 0.5, 1e-6);
                CHECK_NEAR(c.x, 1.5, 1e-6); CHECK_NEAR(c.y, -0.5, 1e-6);
            }

            // Скиннинг: Tip повёрнут на 90° вокруг Z у своего начала (0, 1, 0).
            auto world2 = world;
            world2[2] = world[1] * Math::Mat4::Translation({ 0, 1, 0 })
                      * Math::Quat::AngleAxis(90.0f, { 0, 0, 1 }).ToMat4();
            std::vector<Math::Mat4> skin(4);
            for (uint32_t i = 0; i < 4; ++i) skin[i] = world2[i] * mesh.bindposes[i];
            auto out = mesh.vertices;
            Graphics::SkinVertices(mesh.vertices, mesh.boneWeights, skin, out);
            CHECK(Near(out[top].position, { -1, 2, 0 }));      // (1,2) -> (-1,2)
            CHECK(Near(out[topLeft].position, { -1, 1, 0 }));  // (0,2) -> (-1,1)
            CHECK(Near(out[bottom].position, { 1, 0, 0 }));
            CHECK(Near(out[top].normal, { 0, 0, 1 }));
        }
    }

    // --include называет и невидимый меш; --exclude-shape убирает шейпкей.
    {
        IO::ModelData h;
        CHECK(Load(ReadBytes(Out("Skinned_hidden.fmesh")), h));
        CHECK(h.mesh.vertices.size() == 7);
        const uint32_t hidden = FindVertex(h.mesh, 6, 0);   // меш без скина и не под костью
        CHECK(hidden != ~0u && hidden < h.mesh.boneWeights.size());
        if (hidden != ~0u && hidden < h.mesh.boneWeights.size())
            CHECK(h.mesh.boneWeights[hidden].weight[0] == 0.0f && h.mesh.boneWeights[hidden].weight[1] == 0.0f);
        IO::ModelData n;
        CHECK(Load(ReadBytes(Out("Skinned_noshape.fmesh")), n));
        CHECK(n.mesh.blendShapes.empty() && n.mesh.blendShapeDeltas.empty());
        CHECK(n.bones.size() == 4);
    }

    // --weights-from Collar=Strip: вершина у полосы берёт её веса (интерполяция
    // по треугольнику), вершина на своей кости (End, у полосы нет) и дальняя -
    // со своими.
    {
        IO::ModelData w;
        CHECK(Load(ReadBytes(Out("Skinned_weights.fmesh")), w));
        if (!w.mesh.vertices.empty()) {
            Graphics::Skeleton ws;
            ws.bones = w.bones;
            auto weightOf = [](const Graphics::BoneWeight& s, int bone) {
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k) if (s.weight[k] > 0.0f && s.boneIndex[k] == bone) sum += s.weight[k];
                return sum;
            };
            const int root = ws.FindBone("Root"), tip = ws.FindBone("Tip"), end = ws.FindBone("End");
            CHECK(root >= 0 && tip >= 0 && end >= 0);
            const uint32_t nearV = FindVertex(w.mesh, 0.5f, 1.0f);    // 5 мм перед центром полосы
            const uint32_t ownV  = FindVertex(w.mesh, 0.25f, 1.5f);   // 5 мм, но на End
            const uint32_t farV  = FindVertex(w.mesh, 0.5f, 0.5f);    // 0.5 м
            CHECK(nearV != ~0u && ownV != ~0u && farV != ~0u);
            if (nearV != ~0u && ownV != ~0u && farV != ~0u) {
                const Graphics::BoneWeight& n = w.mesh.boneWeights[nearV];
                CHECK_NEAR(weightOf(n, root), 0.5, 1e-4);   // центр квада: середина диагонали Root - Tip
                CHECK_NEAR(weightOf(n, tip), 0.5, 1e-4);
                CHECK_NEAR(weightOf(w.mesh.boneWeights[ownV], end), 1.0, 1e-6);
                CHECK(w.mesh.boneWeights[farV].weight[0] == 0.0f);
            }
            const uint32_t strip = FindVertex(w.mesh, 1.0f, 2.0f);   // сама полоса не тронута
            CHECK(strip != ~0u && weightOf(w.mesh.boneWeights[strip], tip) > 0.999f);
        }
    }

    // ---------- ReadModelData: битые секции скелета / весов / шейпкеев ----------
    {
        IO::FmeshHeader h;
        std::memcpy(&h, blob.data(), sizeof h);
        auto patched = [&](auto patch) {
            std::vector<uint8_t> b = blob;
            patch(b);
            IO::ModelData pm;
            return IO::ReadModelData(b.data(), b.size(), pm);
        };
        CHECK(!patched([&](std::vector<uint8_t>& b) {          // кость - сама себе родитель
            const int32_t self = 1;
            std::memcpy(b.data() + h.boneOffset + sizeof(IO::FmeshBone) + offsetof(IO::FmeshBone, parent), &self, 4);
        }));
        CHECK(!patched([&](std::vector<uint8_t>& b) {          // вес на несуществующую кость
            const uint16_t bad = 4;
            std::memcpy(b.data() + h.skinOffset + offsetof(IO::FmeshSkin, bones), &bad, 2);
        }));
        CHECK(!patched([&](std::vector<uint8_t>& b) {          // смещение вне меша
            const uint32_t bad = 4;
            std::memcpy(b.data() + h.blendShapeDeltaOffset + offsetof(IO::FmeshBlendShapeDelta, vertex), &bad, 4);
        }));
        CHECK(!patched([&](std::vector<uint8_t>& b) {          // шейпкей шире таблицы
            const uint32_t bad = 3;
            std::memcpy(b.data() + h.blendShapeOffset + offsetof(IO::FmeshBlendShape, deltaCount), &bad, 4);
        }));
        CHECK(!patched([&](std::vector<uint8_t>& b) {          // uv1 за концом файла
            const uint32_t bad = uint32_t(b.size()) - 8;
            std::memcpy(b.data() + offsetof(IO::FmeshHeader, uv1Offset), &bad, 4);
        }));
        CHECK(!patched([&](std::vector<uint8_t>& b) {          // старая версия - перекукать
            const uint16_t old = 1;
            std::memcpy(b.data() + offsetof(IO::FmeshHeader, version), &old, 2);
        }));
    }
#endif
}
