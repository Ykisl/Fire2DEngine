// SkinningTests - скинированные модели без GPU:
//   * .fmesh v2 из настоящего Fire2DMeshc (tests/EngineTests/meshes/Skinned.fbx):
//     скелет (кости без весов тоже), поза покоя == привязка, веса, шейпкей,
//     второй UV, фильтры --include / --exclude-shape;
//   * ParseFmesh отвергает битые секции скелета / весов / шейпкеев;
//   * Skeleton::FromFmesh, CPU-скиннинг (SkinVertices) и шейпкеи (ApplyBlendShape).
// GPU-часть (SkinnedMeshRenderer, Mesh::FromFmesh) - в RenderTests.

#include "TestHarness.h"
#include "Suites.h"

#include "Fire2D/Graphics/Skeleton.h"
#include "Fire2D/Graphics/Skinning.h"
#include "Fire2D/IO/Mesh/Fmesh.h"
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

std::vector<Math::Mat4> WorldMatrices(const Graphics::Skeleton& s) {
    std::vector<Math::Mat4> w(s.bones.size());
    for (size_t i = 0; i < s.bones.size(); ++i)
        w[i] = s.bones[i].parent < 0 ? LocalMatrix(s.bones[i])
                                     : w[size_t(s.bones[i].parent)] * LocalMatrix(s.bones[i]);
    return w;
}

Math::Mat4 InverseBind(const IO::FmeshView& v, uint32_t bone) {
    Math::Mat4 m;
    std::memcpy(m.m, v.Bone(bone).inverseBind, sizeof m.m);
    return m;
}

double MaxDeviationFromIdentity(const Math::Mat4& m) {
    double d = 0.0;
    for (int i = 0; i < 16; ++i) d = std::fmax(d, std::fabs(m.m[i] - ((i % 5 == 0) ? 1.0 : 0.0)));
    return d;
}

uint32_t FindVertex(const IO::FmeshView& v, float x, float y) {
    for (uint32_t i = 0; i < v.header.vertexCount; ++i) {
        const IO::FmeshVertex fv = v.Vertex(i);
        if (std::fabs(fv.position[0] - x) < 1e-5f && std::fabs(fv.position[1] - y) < 1e-5f) return i;
    }
    return ~0u;
}

std::vector<Graphics::VertexLit> Vertices(const IO::FmeshView& v) {
    std::vector<Graphics::VertexLit> out(v.header.vertexCount);
    std::memcpy(out.data(), v.vertices, out.size() * sizeof(Graphics::VertexLit));
    return out;
}

std::vector<Graphics::BoneWeight> Weights(const IO::FmeshView& v) {
    std::vector<Graphics::BoneWeight> out(v.header.vertexCount);
    for (uint32_t i = 0; i < v.header.vertexCount; ++i) {
        const IO::FmeshSkin s = v.Skin(i);
        std::memcpy(out[i].boneIndex, s.bones, sizeof s.bones);
        std::memcpy(out[i].weight, s.weights, sizeof s.weights);
    }
    return out;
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
    // ---------- Fire2DMeshc: Skinned.fbx -> .fmesh v2 ----------
    auto blob = ReadBytes(Out("Skinned.fmesh"));
    IO::FmeshView v;
    const char* why = nullptr;
    CHECK_MSG(IO::ParseFmesh(blob.data(), blob.size(), v, &why), why ? why : "Skinned.fmesh");
    if (blob.empty() || !IO::ParseFmesh(blob.data(), blob.size(), v)) return;

    CHECK(v.header.vertexCount == 4);   // Hidden (невидимый) не импортирован
    CHECK(v.header.indexCount == 6);
    CHECK(v.header.boneCount == 4);
    const Graphics::Skeleton sk = Graphics::Skeleton::FromFmesh(v);
    CHECK(sk.bones.size() == 4);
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
        const auto world = WorldMatrices(sk);
        double dev = 0.0;
        for (uint32_t i = 0; i < 4; ++i) dev = std::fmax(dev, MaxDeviationFromIdentity(world[i] * InverseBind(v, i)));
        CHECK_NEAR(dev, 0.0, 1e-5);

        // Веса: низ - Root (1), верх - Tip (2).
        const uint32_t bottom = FindVertex(v, 1, 0), top = FindVertex(v, 1, 2), topLeft = FindVertex(v, 0, 2);
        CHECK(bottom != ~0u && top != ~0u && topLeft != ~0u);
        if (bottom != ~0u && top != ~0u && topLeft != ~0u) {
            const IO::FmeshSkin sb = v.Skin(bottom), st = v.Skin(top);
            CHECK(sb.bones[0] == 1 && std::fabs(sb.weights[0] - 1.0f) < 1e-6f && sb.weights[1] == 0.0f);
            CHECK(st.bones[0] == 2 && std::fabs(st.weights[0] - 1.0f) < 1e-6f);

            // Шейпкей Smile: два верхних, +0.5 по Z.
            CHECK(v.header.blendShapeCount == 1 && v.header.blendShapeDeltaCount == 2);
            if (v.header.blendShapeCount == 1) {
                const IO::FmeshBlendShape bs = v.BlendShape(0);
                CHECK(v.String(bs.nameOffset, bs.nameLength) == "Smile");
                CHECK(bs.deltaCount == 2);
                for (uint32_t k = 0; k < bs.deltaCount; ++k) {
                    const IO::FmeshBlendShapeDelta d = v.BlendShapeDelta(bs.deltaStart + k);
                    CHECK(d.vertex == top || d.vertex == topLeft);
                    CHECK_NEAR(d.position[2], 0.5, 1e-6);
                }
            }

            // Второй UV: top-down (v -> 1 - v), за пределами 0..1 - как есть.
            CHECK(v.HasUv1());
            if (v.HasUv1()) {
                float a[2], c[2];
                v.Uv1(FindVertex(v, 0, 0), a);
                v.Uv1(top, c);
                CHECK_NEAR(a[0], 0.5, 1e-6); CHECK_NEAR(a[1], 0.5, 1e-6);
                CHECK_NEAR(c[0], 1.5, 1e-6); CHECK_NEAR(c[1], -0.5, 1e-6);
            }

            // Скиннинг: Tip повёрнут на 90° вокруг Z у своего начала (0, 1, 0).
            auto world2 = world;
            world2[2] = world[1] * Math::Mat4::Translation({ 0, 1, 0 })
                      * Math::Quat::AngleAxis(90.0f, { 0, 0, 1 }).ToMat4();
            std::vector<Math::Mat4> skin(4);
            for (uint32_t i = 0; i < 4; ++i) skin[i] = world2[i] * InverseBind(v, i);
            auto in = Vertices(v), out = in;
            Graphics::SkinVertices(in, Weights(v), skin, out);
            CHECK(Near(out[top].position, { -1, 2, 0 }));      // (1,2) -> (-1,2)
            CHECK(Near(out[topLeft].position, { -1, 1, 0 }));  // (0,2) -> (-1,1)
            CHECK(Near(out[bottom].position, { 1, 0, 0 }));
            CHECK(Near(out[top].normal, { 0, 0, 1 }));
        }
    }

    // --include называет и невидимый меш; --exclude-shape убирает шейпкей.
    {
        auto hb = ReadBytes(Out("Skinned_hidden.fmesh"));
        IO::FmeshView h;
        CHECK(IO::ParseFmesh(hb.data(), hb.size(), h));
        if (!hb.empty() && IO::ParseFmesh(hb.data(), hb.size(), h)) {
            CHECK(h.header.vertexCount == 7);
            const uint32_t hidden = FindVertex(h, 6, 0);   // меш без скина и не под костью
            CHECK(hidden != ~0u);
            if (hidden != ~0u) {
                const IO::FmeshSkin hs = h.Skin(hidden);
                CHECK(hs.weights[0] == 0.0f && hs.weights[1] == 0.0f);
            }
        }
        auto nb = ReadBytes(Out("Skinned_noshape.fmesh"));
        IO::FmeshView n;
        CHECK(IO::ParseFmesh(nb.data(), nb.size(), n));
        if (!nb.empty() && IO::ParseFmesh(nb.data(), nb.size(), n)) {
            CHECK(n.header.blendShapeCount == 0 && n.header.blendShapeDeltaCount == 0);
            CHECK(n.header.boneCount == 4);
        }
    }

    // --weights-from Collar=Strip: вершина у полосы берёт её веса (интерполяция
    // по треугольнику), вершина на своей кости (End, у полосы нет) и дальняя -
    // со своими.
    {
        auto wb = ReadBytes(Out("Skinned_weights.fmesh"));
        IO::FmeshView w;
        CHECK(IO::ParseFmesh(wb.data(), wb.size(), w));
        if (!wb.empty() && IO::ParseFmesh(wb.data(), wb.size(), w)) {
            auto boneIndex = [&](std::string_view name) {
                for (uint32_t i = 0; i < w.header.boneCount; ++i) {
                    const IO::FmeshBone b = w.Bone(i);
                    if (w.String(b.nameOffset, b.nameLength) == name) return int(i);
                }
                return -1;
            };
            auto weightOf = [](const IO::FmeshSkin& s, int bone) {
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k) if (s.weights[k] > 0.0f && s.bones[k] == bone) sum += s.weights[k];
                return sum;
            };
            const int root = boneIndex("Root"), tip = boneIndex("Tip"), end = boneIndex("End");
            CHECK(root >= 0 && tip >= 0 && end >= 0);
            const uint32_t nearV = FindVertex(w, 0.5f, 1.0f);    // 5 мм перед центром полосы
            const uint32_t ownV  = FindVertex(w, 0.25f, 1.5f);   // 5 мм, но на End
            const uint32_t farV  = FindVertex(w, 0.5f, 0.5f);    // 0.5 м
            CHECK(nearV != ~0u && ownV != ~0u && farV != ~0u);
            if (nearV != ~0u && ownV != ~0u && farV != ~0u) {
                const IO::FmeshSkin n = w.Skin(nearV);
                CHECK_NEAR(weightOf(n, root), 0.5, 1e-4);   // центр квада: середина диагонали Root - Tip
                CHECK_NEAR(weightOf(n, tip), 0.5, 1e-4);
                CHECK_NEAR(weightOf(w.Skin(ownV), end), 1.0, 1e-6);
                CHECK(w.Skin(farV).weights[0] == 0.0f);
            }
            const uint32_t strip = FindVertex(w, 1.0f, 2.0f);   // сама полоса не тронута
            CHECK(strip != ~0u && weightOf(w.Skin(strip), tip) > 0.999f);
        }
    }

    // ---------- ParseFmesh: битые секции v2 ----------
    {
        auto patched = [&](auto patch) {
            std::vector<uint8_t> b = blob;
            patch(b);
            IO::FmeshView pv;
            return IO::ParseFmesh(b.data(), b.size(), pv);
        };
        const IO::FmeshHeader& h = v.header;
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
