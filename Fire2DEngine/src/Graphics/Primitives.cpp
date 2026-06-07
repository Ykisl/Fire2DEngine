#include "Fire2D/Graphics/Primitives.h"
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

} // namespace Fire2D::Graphics::Primitives
