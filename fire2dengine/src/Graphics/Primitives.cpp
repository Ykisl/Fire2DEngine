#include "Fire2D/Graphics/Primitives.h"

#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/Vertex.h"
#include "Fire2D/Graphics/VertexLit.h"
#include "Fire2D/IO/Mesh/MeshTangents.h"
#include "Fire2D/Math/Constants.h"
#include "Fire2D/Math/Math.h"

#include <array>
#include <cmath>
#include <vector>

namespace Fire2D::Graphics::Primitives {
using namespace Math;

std::unique_ptr<Mesh> Triangle(
    Vec2 p0, Fire2D::Color c0,
    Vec2 p1, Fire2D::Color c1,
    Vec2 p2, Fire2D::Color c2)
{
    std::array<Vertex, 3> v{ {
        { { p0.x, p0.y, 0.0f }, { 0.0f, 0.0f }, c0 },
        { { p1.x, p1.y, 0.0f }, { 1.0f, 0.0f }, c1 },
        { { p2.x, p2.y, 0.0f }, { 0.5f, 1.0f }, c2 },
    } };
    return Mesh::Create(std::span{ v }, RHI::BufferAccess::Static, "primitive.triangle");
}

std::unique_ptr<Mesh> Quad(const Rect& r, Fire2D::Color color) {
    // V - в соглашении текстур бэкенда: GL (IsYFlipped) - 0 внизу, D3D12 - 0 вверху.
    // Текстура на квадре стоит прямо, а полноэкранный проход сэмплит render target
    // своим i.uv без переворота на любом бэкенде.
    auto* device = CurrentDevice();
    const float vBottom = (!device || device->IsYFlipped()) ? 0.0f : 1.0f;
    const float vTop    = 1.0f - vBottom;
    std::array<Vertex, 4> v{ {
        { { r.Left(),  r.Bottom(), 0.0f }, { 0.0f, vBottom }, color },
        { { r.Right(), r.Bottom(), 0.0f }, { 1.0f, vBottom }, color },
        { { r.Right(), r.Top(),    0.0f }, { 1.0f, vTop    }, color },
        { { r.Left(),  r.Top(),    0.0f }, { 0.0f, vTop    }, color },
    } };
    std::array<uint16_t, 6> idx{ 0, 1, 2, 0, 2, 3 };
    return Mesh::CreateIndexed(std::span{ v }, std::span{ idx },
                               RHI::BufferAccess::Static, "primitive.quad");
}

namespace {

// Общая финализация освещаемых примитивов - те же правила, что у .fmesh
// (Mesh::Create(MeshData)): top-down UV переворачиваются на бэкенде с IsYFlipped,
// цвет вершин - в render-space; bounds - по вершинам.
std::shared_ptr<Mesh> MakeLitMesh(std::vector<VertexLit>& v, const std::vector<uint16_t>& idx,
                                  const char* name) {
    // Тангенты MikkTSpace - по top-down UV, до переворота под бэкенд.
    const std::vector<uint32_t> idx32(idx.begin(), idx.end());
    IO::RecalculateTangents(v, idx32);
    auto* device = CurrentDevice();
    const bool flipV  = device && device->IsYFlipped();
    const bool linear = ColorPipeline::LinearEnabled();
    Bounds b = Bounds::FromMinMax(v[0].position, v[0].position);
    for (auto& x : v) {
        if (flipV)  x.uv.y  = 1.0f - x.uv.y;
        if (linear) x.color = ColorPipeline::ToRender(x.color);
        b.Encapsulate(x.position);
    }
    auto mesh = Mesh::CreateIndexed(std::span{ v }, std::span{ idx },
                                    RHI::BufferAccess::Static, name);
    if (!mesh) return nullptr;
    mesh->SetBounds(b);
    return std::shared_ptr<Mesh>(mesh.release());
}

} // namespace

std::shared_ptr<Mesh> LitCube(Vec3 hs, Fire2D::Color color) {
    const float x = hs.x, y = hs.y, z = hs.z;
    struct Face { Vec3 n; Vec3 c[4]; };   // углы CCW снаружи: BL, BR, TR, TL
    const Face faces[6] = {
        { { +1, 0, 0 }, { { +x, -y, +z }, { +x, -y, -z }, { +x, +y, -z }, { +x, +y, +z } } },
        { { -1, 0, 0 }, { { -x, -y, -z }, { -x, -y, +z }, { -x, +y, +z }, { -x, +y, -z } } },
        { { 0, +1, 0 }, { { -x, +y, +z }, { +x, +y, +z }, { +x, +y, -z }, { -x, +y, -z } } },
        { { 0, -1, 0 }, { { -x, -y, -z }, { +x, -y, -z }, { +x, -y, +z }, { -x, -y, +z } } },
        { { 0, 0, +1 }, { { -x, -y, +z }, { +x, -y, +z }, { +x, +y, +z }, { -x, +y, +z } } },
        { { 0, 0, -1 }, { { +x, -y, -z }, { -x, -y, -z }, { -x, +y, -z }, { +x, +y, -z } } },
    };
    const Vec2 uv[4] = { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } };   // top-down
    std::vector<VertexLit> v;
    std::vector<uint16_t>  idx;
    for (const Face& f : faces) {
        const auto base = uint16_t(v.size());
        for (int k = 0; k < 4; ++k) v.push_back({ f.c[k], f.n, uv[k], color });
        idx.insert(idx.end(), { base, uint16_t(base + 1), uint16_t(base + 2),
                                base, uint16_t(base + 2), uint16_t(base + 3) });
    }
    return MakeLitMesh(v, idx, "primitive.litcube");
}

std::shared_ptr<Mesh> LitSphere(float radius, uint32_t segments, uint32_t rings, Fire2D::Color color) {
    segments = std::max(segments, 3u);
    rings    = std::max(rings, 2u);
    if ((segments + 1) * (rings + 1) > 65536u) { segments = 255; rings = 254; }
    std::vector<VertexLit> v;
    v.reserve((segments + 1) * (rings + 1));
    for (uint32_t r = 0; r <= rings; ++r) {
        const float theta = Pi * float(r) / float(rings);       // 0 - северный полюс
        for (uint32_t s = 0; s <= segments; ++s) {
            const float phi = Tau * float(s) / float(segments); // 0 - направление +Z
            const Vec3 n{ std::sin(theta) * std::sin(phi), std::cos(theta),
                          std::sin(theta) * std::cos(phi) };
            v.push_back({ n * radius, n,
                          { float(s) / float(segments), float(r) / float(rings) }, color });
        }
    }
    std::vector<uint16_t> idx;
    const uint32_t row = segments + 1;
    for (uint32_t r = 0; r < rings; ++r) {
        for (uint32_t s = 0; s < segments; ++s) {
            const auto a = uint16_t(r * row + s),       b = uint16_t((r + 1) * row + s);
            const auto c = uint16_t((r + 1) * row + s + 1), d = uint16_t(r * row + s + 1);
            // У полюсов квад вырожден в треугольник: на северном a == d,
            // на южном b == c - вырожденную половину пропускаем.
            if (r != rings - 1) idx.insert(idx.end(), { a, b, c });
            if (r != 0)         idx.insert(idx.end(), { a, c, d });
        }
    }
    return MakeLitMesh(v, idx, "primitive.litsphere");
}

std::shared_ptr<Mesh> LitPlane(Vec2 size, Fire2D::Color color, Vec2 tiles) {
    const float x = size.x * 0.5f, z = size.y * 0.5f;
    const Vec3 up{ 0, 1, 0 };
    std::vector<VertexLit> v = {
        { { -x, 0, -z }, up, { 0,       0       }, color },
        { { -x, 0, +z }, up, { 0,       tiles.y }, color },
        { { +x, 0, +z }, up, { tiles.x, tiles.y }, color },
        { { +x, 0, -z }, up, { tiles.x, 0       }, color },
    };
    std::vector<uint16_t> idx = { 0, 1, 2, 0, 2, 3 };
    return MakeLitMesh(v, idx, "primitive.litplane");
}

std::shared_ptr<Mesh> LitQuad(Vec2 size, Fire2D::Color color, Vec2 tiles) {
    const float x = size.x * 0.5f, y = size.y * 0.5f;
    const Vec3 n{ 0, 0, 1 };
    std::vector<VertexLit> v = {
        { { -x, -y, 0 }, n, { 0,       tiles.y }, color },
        { { +x, -y, 0 }, n, { tiles.x, tiles.y }, color },
        { { +x, +y, 0 }, n, { tiles.x, 0       }, color },
        { { -x, +y, 0 }, n, { 0,       0       }, color },
    };
    std::vector<uint16_t> idx = { 0, 1, 2, 0, 2, 3 };
    return MakeLitMesh(v, idx, "primitive.litquad");
}

} // namespace Fire2D::Graphics::Primitives
