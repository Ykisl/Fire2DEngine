#include "Fire2D/Graphics/Primitives.h"
#include "Fire2D/Graphics/Vertex3D.h"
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
    std::array<Vertex2D, 3> v{ {
        { p0, { 0.0f, 0.0f }, c0 },
        { p1, { 1.0f, 0.0f }, c1 },
        { p2, { 0.5f, 1.0f }, c2 },
    } };
    return Mesh::Create(std::span{ v }, RHI::BufferAccess::Static, "primitive.triangle");
}

std::unique_ptr<Mesh> Quad(const Rect& r, Fire2D::Color color) {
    std::array<Vertex2D, 4> v{ {
        { { r.Left(),  r.Bottom() }, { 0.0f, 0.0f }, color },
        { { r.Right(), r.Bottom() }, { 1.0f, 0.0f }, color },
        { { r.Right(), r.Top()    }, { 1.0f, 1.0f }, color },
        { { r.Left(),  r.Top()    }, { 0.0f, 1.0f }, color },
    } };
    std::array<uint16_t, 6> idx{ 0, 1, 2, 0, 2, 3 };
    return Mesh::CreateIndexed(std::span{ v }, std::span{ idx },
                               RHI::BufferAccess::Static, "primitive.quad");
}

std::unique_ptr<Mesh> Quad3D(const Rect& r, Fire2D::Color color) {
    // Идентично Quad, но Vec3 position (z=0) - совместимо с built-in vec3
    // шейдерами (Line/Sprite/Standard3D) после Phase 1 vertex-layout миграции.
    std::array<Vertex3D, 4> v{ {
        { { r.Left(),  r.Bottom(), 0.0f }, { 0.0f, 0.0f }, color },
        { { r.Right(), r.Bottom(), 0.0f }, { 1.0f, 0.0f }, color },
        { { r.Right(), r.Top(),    0.0f }, { 1.0f, 1.0f }, color },
        { { r.Left(),  r.Top(),    0.0f }, { 0.0f, 1.0f }, color },
    } };
    std::array<uint16_t, 6> idx{ 0, 1, 2, 0, 2, 3 };
    return Mesh::CreateIndexed(std::span{ v }, std::span{ idx },
                               RHI::BufferAccess::Static, "primitive.quad3d");
}

std::unique_ptr<Mesh> Circle(Vec2 center, float radius, int segments, Fire2D::Color color) {
    if (segments < 3) segments = 3;

    std::vector<Vertex2D> verts;
    verts.reserve((size_t)segments + 1);
    verts.push_back({ center, { 0.5f, 0.5f }, color });
    for (int i = 0; i < segments; ++i) {
        const float t = (float)i / (float)segments * Tau;
        const float cx = std::cos(t), sy = std::sin(t);
        verts.push_back({
            { center.x + cx * radius, center.y + sy * radius },
            { 0.5f + cx * 0.5f,       0.5f + sy * 0.5f       },
            color,
        });
    }

    std::vector<uint16_t> idx;
    idx.reserve((size_t)segments * 3);
    for (int i = 0; i < segments; ++i) {
        idx.push_back(0);
        idx.push_back((uint16_t)(1 + i));
        idx.push_back((uint16_t)(1 + (i + 1) % segments));
    }

    return Mesh::CreateIndexed(std::span<Vertex2D>{verts},
                               std::span<uint16_t>{idx},
                               RHI::BufferAccess::Static, "primitive.circle");
}

std::shared_ptr<Mesh> Cube3D(Vec3 hs, Fire2D::Color base) {
    // 24 уникальных вершины: каждая грань (6) имеет 4 свои вершины - так
    // UV на грань полная [0,1]×[0,1] (atlas-friendly), а baked face-color
    // не размывается через shared corners.
    //
    // Face-direction tint: верх ярче, низ темнее, бока средние - имитирует
    // ambient-occlusion без шейдера, удерживает 3D-структуру читаемой.
    const Fire2D::Color cTop = { base.r * 1.00f, base.g * 1.00f, base.b * 1.00f, base.a };
    const Fire2D::Color cMid = { base.r * 0.85f, base.g * 0.85f, base.b * 0.85f, base.a };
    const Fire2D::Color cBot = { base.r * 0.70f, base.g * 0.70f, base.b * 0.70f, base.a };

    const float x = hs.x, y = hs.y, z = hs.z;

    // 6 faces × 4 verts. Каждый блок - CCW (front face), winding согласован
    // с CullMode::Back при default frontFace=CCW. UV: (0,0) bottom-left.
    std::array<Vertex3D, 24> v {{
        // +X (right) - normal facing +X
        { { +x, -y, +z }, { 0, 0 }, cMid }, // 0 BL
        { { +x, -y, -z }, { 1, 0 }, cMid }, // 1 BR
        { { +x, +y, -z }, { 1, 1 }, cMid }, // 2 TR
        { { +x, +y, +z }, { 0, 1 }, cMid }, // 3 TL
        // -X (left)
        { { -x, -y, -z }, { 0, 0 }, cMid }, // 4
        { { -x, -y, +z }, { 1, 0 }, cMid }, // 5
        { { -x, +y, +z }, { 1, 1 }, cMid }, // 6
        { { -x, +y, -z }, { 0, 1 }, cMid }, // 7
        // +Y (top) - brightest
        { { -x, +y, +z }, { 0, 0 }, cTop }, // 8
        { { +x, +y, +z }, { 1, 0 }, cTop }, // 9
        { { +x, +y, -z }, { 1, 1 }, cTop }, // 10
        { { -x, +y, -z }, { 0, 1 }, cTop }, // 11
        // -Y (bottom) - darkest
        { { -x, -y, -z }, { 0, 0 }, cBot }, // 12
        { { +x, -y, -z }, { 1, 0 }, cBot }, // 13
        { { +x, -y, +z }, { 1, 1 }, cBot }, // 14
        { { -x, -y, +z }, { 0, 1 }, cBot }, // 15
        // +Z (front)
        { { -x, -y, +z }, { 0, 0 }, cMid }, // 16
        { { +x, -y, +z }, { 1, 0 }, cMid }, // 17
        { { +x, +y, +z }, { 1, 1 }, cMid }, // 18
        { { -x, +y, +z }, { 0, 1 }, cMid }, // 19
        // -Z (back)
        { { +x, -y, -z }, { 0, 0 }, cMid }, // 20
        { { -x, -y, -z }, { 1, 0 }, cMid }, // 21
        { { -x, +y, -z }, { 1, 1 }, cMid }, // 22
        { { +x, +y, -z }, { 0, 1 }, cMid }, // 23
    }};

    // 6 faces × 2 tris × 3 indices = 36. Каждая face: (0,1,2, 0,2,3) - quad split.
    std::array<uint16_t, 36> idx {{
        0,1,2,    0,2,3,    // +X
        4,5,6,    4,6,7,    // -X
        8,9,10,   8,10,11,  // +Y
        12,13,14, 12,14,15, // -Y
        16,17,18, 16,18,19, // +Z
        20,21,22, 20,22,23, // -Z
    }};

    return std::shared_ptr<Mesh>(
        Mesh::CreateIndexed(std::span{ v }, std::span{ idx },
                            RHI::BufferAccess::Static, "primitive.cube3d")
            .release());
}

} // namespace Fire2D::Graphics::Primitives
