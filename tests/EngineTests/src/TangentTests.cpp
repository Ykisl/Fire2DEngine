// Тангенты MikkTSpace (IO::ComputeMikkTangents - своя реализация) против эталона Blender
// (mesh.calc_tangents, фикстура meshes/MikkTangents.bin из MikkTangents.py): плоский куб,
// гладкая сфера со швом и полюсами, Сюзанна, цилиндр, зеркальная развёртка (знак
// битангента), треугольники без площади в UV. Плюс аналитика: квад (тангент +X, битангент
// "вверх" по картинке), зеркальный UV, RecalculateTangents (единичные, ортогональны
// нормали), скиннинг поворачивает тангент.

#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Graphics/BoneWeight.h>
#include <Fire2D/Graphics/Skinning.h>
#include <Fire2D/IO/Mesh/MeshData.h>
#include <Fire2D/IO/Mesh/MeshTangents.h>
#include <Fire2D/Math/Mat4.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace Fire2D;
using Math::Vec2;
using Math::Vec3;
using Math::Vec4;

namespace {

struct MikkCase {
    std::string       name;
    std::vector<Vec3> positions, normals;
    std::vector<Vec2> uvs;
    std::vector<Vec4> tangents;   // эталон Blender
};

bool ReadCases(const std::string& path, std::vector<MikkCase>& out) {
    std::ifstream f(path, std::ios::binary);
    const std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    size_t at = 0;
    auto u32 = [&](uint32_t& v) {
        if (at + 4 > b.size()) return false;
        std::memcpy(&v, b.data() + at, 4); at += 4; return true;
    };
    if (b.size() < 8 || std::memcmp(b.data(), "MIKK", 4) != 0) return false;
    at = 4;
    uint32_t count = 0;
    if (!u32(count)) return false;
    for (uint32_t m = 0; m < count; ++m) {
        MikkCase c;
        uint32_t len = 0, corners = 0;
        if (!u32(len) || at + len > b.size()) return false;
        c.name.assign(reinterpret_cast<const char*>(b.data() + at), len);
        at += len;
        if (!u32(corners) || at + size_t(corners) * 48 > b.size()) return false;
        for (uint32_t i = 0; i < corners; ++i) {
            float v[12];
            std::memcpy(v, b.data() + at, sizeof v); at += sizeof v;
            c.positions.push_back({ v[0], v[1], v[2] });
            c.normals.push_back({ v[3], v[4], v[5] });
            c.uvs.push_back({ v[6], v[7] });
            c.tangents.push_back({ v[8], v[9], v[10], v[11] });
        }
        out.push_back(std::move(c));
    }
    return true;
}

Vec3 Xyz(Vec4 v) { return { v.x, v.y, v.z }; }

} // namespace

void RunTangentTests() {
    Test::Suite suite("Tangents");

    // ---------- Квад XY, нормаль +Z: тангент +X, битангент - вверх по картинке (+Y) ----------
    {
        // UV сверху вниз: верх квада (y = +1) - v = 0.
        const Vec3 p[6] = { { -1, -1, 0 }, { 1, -1, 0 }, { 1, 1, 0 }, { -1, -1, 0 }, { 1, 1, 0 }, { -1, 1, 0 } };
        const Vec2 uv[6] = { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 0, 0 } };
        const Vec3 n[6] = { { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 } };
        Vec4 t[6];
        IO::ComputeMikkTangents(p, n, uv, t);
        bool ok = true;
        for (const Vec4& x : t) ok = ok && std::fabs(x.x - 1.0f) < 1e-5f && std::fabs(x.y) < 1e-5f && x.w == 1.0f;
        CHECK_MSG(ok, "quad: tangent +X, w = +1 (B = cross(N, T) = +Y - image up)");

        // Зеркальная развёртка (U растёт к -X): тангент -X, знак битангента -1, B всё равно вверх.
        Vec2 mirrored[6];
        for (int i = 0; i < 6; ++i) mirrored[i] = { 1.0f - uv[i].x, uv[i].y };
        IO::ComputeMikkTangents(p, n, mirrored, t);
        ok = true;
        for (const Vec4& x : t) {
            const Vec3 b = Math::Cross({ 0, 0, 1 }, Xyz(x)) * x.w;
            ok = ok && std::fabs(x.x + 1.0f) < 1e-5f && x.w == -1.0f && b.y > 0.999f;
        }
        CHECK_MSG(ok, "mirrored UV: tangent -X, w = -1, bitangent still image-up");
    }

    // ---------- Эталон Blender ----------
#if defined(FIRE2D_TEST_MESH_SRC)
    {
        std::vector<MikkCase> cases;
        CHECK_MSG(ReadCases(std::string(FIRE2D_TEST_MESH_SRC) + "/MikkTangents.bin", cases) && cases.size() == 6,
                  "MikkTangents.bin read");
        for (const MikkCase& c : cases) {
            std::vector<Vec4> ours(c.positions.size());
            IO::ComputeMikkTangents(c.positions, c.normals, c.uvs, ours);
            int wrongDir = 0, wrongSign = 0;
            size_t first = SIZE_MAX;
            for (size_t i = 0; i < ours.size(); ++i) {
                const bool dir  = Math::Dot(Xyz(ours[i]), Xyz(c.tangents[i])) > 0.9999f;   // < ~0.8 градуса
                const bool sign = ours[i].w == c.tangents[i].w;
                wrongDir  += dir ? 0 : 1;
                wrongSign += sign ? 0 : 1;
                if ((!dir || !sign) && first == SIZE_MAX) first = i;
            }
            const std::string what = c.name + ": every corner matches Blender's MikkTSpace";
            CHECK_MSG(wrongDir == 0 && wrongSign == 0, what.c_str());
            if (first != SIZE_MAX)
                std::printf("      %s: %d direction / %d sign mismatches of %zu; corner %zu: ours (%.4f %.4f %.4f %+.0f), "
                            "Blender (%.4f %.4f %.4f %+.0f)\n", c.name.c_str(), wrongDir, wrongSign, ours.size(), first,
                            ours[first].x, ours[first].y, ours[first].z, ours[first].w, c.tangents[first].x,
                            c.tangents[first].y, c.tangents[first].z, c.tangents[first].w);
        }
    }
#endif

    // ---------- RecalculateTangents: единичные, ортогональны нормали ----------
    {
        IO::MeshData m;
        for (int i = 0; i < 4; ++i) {
            Graphics::VertexLit v;
            const float x = (i == 1 || i == 2) ? 1.0f : -1.0f, y = i >= 2 ? 1.0f : -1.0f;
            v.position = { x, y, 0.3f * x };
            v.normal   = Math::Normalize(Vec3{ -0.3f, 0.0f, 1.0f });
            v.uv       = { x * 0.5f + 0.5f, 0.5f - y * 0.5f };
            v.tangent  = { 0, 0, 0, 0 };
            m.vertices.push_back(v);
        }
        m.indices = { 0, 1, 2, 0, 2, 3 };
        m.RecalculateTangents();
        bool ok = true;
        for (const auto& v : m.vertices) {
            const Vec3 t = Xyz(v.tangent);
            ok = ok && std::fabs(Math::Length(t) - 1.0f) < 1e-4f && std::fabs(Math::Dot(t, v.normal)) < 1e-4f
                    && t.x > 0.9f && v.tangent.w == 1.0f;
        }
        CHECK_MSG(ok, "RecalculateTangents: unit, orthogonal to the normal, along +U");
    }

    // ---------- Скиннинг поворачивает тангент вместе с вершиной ----------
    {
        Graphics::VertexLit v;
        v.normal  = { 0, 0, 1 };
        v.tangent = { 1, 0, 0, -1 };
        Graphics::BoneWeight w{};
        w.boneIndex[0] = 0;
        w.weight[0]    = 1.0f;
        const Math::Mat4 rot = Math::Mat4::RotationZ(1.5707963f);
        Graphics::VertexLit out;
        Graphics::SkinVertices({ &v, 1 }, { &w, 1 }, { &rot, 1 }, { &out, 1 });
        CHECK_MSG(std::fabs(out.tangent.y - 1.0f) < 1e-5f && std::fabs(out.tangent.x) < 1e-5f && out.tangent.w == -1.0f,
                  "skinned tangent: rotated by the bone, sign kept");
    }
}
