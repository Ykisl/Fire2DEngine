#include "Fire2D/Scene/ShapeRenderer.h"

#include "Fire2D/Graphics/LineBatch.h"
#include "Fire2D/Graphics/RenderContext.h"
#include "Fire2D/Scene/GameObject.h"

#include <algorithm>
#include <cmath>

namespace Fire2D {
using namespace Math;

namespace {

// --- Curve evaluators -------------------------------------------------------

Vec2 EvalCubicBezier(float t, Vec2 p0, Vec2 c1, Vec2 c2, Vec2 p3) {
    const float u = 1.0f - t;
    const float uu = u * u, uuu = uu * u;
    const float tt = t * t, ttt = tt * t;
    return { uuu * p0.x + 3.0f * uu * t * c1.x + 3.0f * u * tt * c2.x + ttt * p3.x,
             uuu * p0.y + 3.0f * uu * t * c1.y + 3.0f * u * tt * c2.y + ttt * p3.y };
}

Vec2 EvalQuadBezier(float t, Vec2 p0, Vec2 c1, Vec2 p2) {
    const float u = 1.0f - t;
    return { u * u * p0.x + 2.0f * u * t * c1.x + t * t * p2.x,
             u * u * p0.y + 2.0f * u * t * c1.y + t * t * p2.y };
}

// Centripetal Catmull-Rom (α=0.5) - стандартная формула. Возвращает
// интерполированную точку на сегменте [p1, p2] для t ∈ [0, 1].
Vec2 EvalCatmullRom(float t, Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3) {
    constexpr float alpha = 0.5f;
    auto nextT = [&](float ti, Vec2 a, Vec2 b) -> float {
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float dist2 = dx * dx + dy * dy;
        return std::pow(std::max(dist2, 1e-12f), 0.5f * alpha) + ti;
    };
    const float t0 = 0.0f;
    const float t1 = nextT(t0, p0, p1);
    const float t2 = nextT(t1, p1, p2);
    const float t3 = nextT(t2, p2, p3);
    if (t2 - t1 < 1e-6f) return p1;
    const float u = t1 + (t2 - t1) * t;

    auto lerp = [](float u, float ta, float tb, Vec2 a, Vec2 b) -> Vec2 {
        const float s = (u - ta) / (tb - ta);
        return { (1.0f - s) * a.x + s * b.x, (1.0f - s) * a.y + s * b.y };
    };

    const Vec2 A1 = lerp(u, t0, t1, p0, p1);
    const Vec2 A2 = lerp(u, t1, t2, p1, p2);
    const Vec2 A3 = lerp(u, t2, t3, p2, p3);
    const Vec2 B1 = lerp(u, t0, t2, A1, A2);
    const Vec2 B2 = lerp(u, t1, t3, A2, A3);
    return lerp(u, t1, t2, B1, B2);
}

// --- Tessellation -----------------------------------------------------------
// Заполняет out полилинией в LOCAL-space. outClosed = true для замкнутых форм.

void TessellateLocal(const Graphics::Shape& s,
                      std::vector<Vec2>& out, bool& outClosed)
{
    outClosed = false;
    out.clear();
    using K = Graphics::Shape::Kind;
    switch (s.kind) {
        case K::Line:
            out.push_back(s.a);
            out.push_back(s.b);
            break;

        case K::Polyline:
            out = s.points;
            outClosed = s.closed;
            break;

        case K::Box:
            out.push_back({ s.rect.Left(),  s.rect.Bottom() });
            out.push_back({ s.rect.Right(), s.rect.Bottom() });
            out.push_back({ s.rect.Right(), s.rect.Top()    });
            out.push_back({ s.rect.Left(),  s.rect.Top()    });
            outClosed = true;
            break;

        case K::OBB: {
            const float cR = std::cos(s.rotation), sR = std::sin(s.rotation);
            auto rot = [&](Vec2 p) -> Vec2 {
                return { s.center.x + cR * p.x - sR * p.y,
                         s.center.y + sR * p.x + cR * p.y };
            };
            out.push_back(rot({ -s.halfSize.x, -s.halfSize.y }));
            out.push_back(rot({  s.halfSize.x, -s.halfSize.y }));
            out.push_back(rot({  s.halfSize.x,  s.halfSize.y }));
            out.push_back(rot({ -s.halfSize.x,  s.halfSize.y }));
            outClosed = true;
            break;
        }

        case K::Circle: {
            const int N = std::max(3, s.segments);
            const float step = 6.28318530718f / static_cast<float>(N);
            out.reserve(static_cast<size_t>(N));
            for (int i = 0; i < N; ++i) {
                const float a = step * static_cast<float>(i);
                out.push_back({ s.center.x + std::cos(a) * s.radius,
                                 s.center.y + std::sin(a) * s.radius });
            }
            outClosed = true;
            break;
        }

        case K::Bezier: {
            const int N = std::max(2, s.segments);
            out.reserve(static_cast<size_t>(N + 1));
            const float inv = 1.0f / static_cast<float>(N);
            for (int i = 0; i <= N; ++i) {
                out.push_back(EvalCubicBezier(static_cast<float>(i) * inv,
                                               s.a, s.b, s.c, s.d));
            }
            break;
        }

        case K::QuadBezier: {
            const int N = std::max(2, s.segments);
            out.reserve(static_cast<size_t>(N + 1));
            const float inv = 1.0f / static_cast<float>(N);
            for (int i = 0; i <= N; ++i) {
                out.push_back(EvalQuadBezier(static_cast<float>(i) * inv,
                                              s.a, s.b, s.c));
            }
            break;
        }

        case K::CatmullRom: {
            const auto& pts = s.points;
            if (pts.size() < 2) return;
            const int N = std::max(2, s.segments);
            const float inv = 1.0f / static_cast<float>(N);

            if (s.closed) {
                const size_t n = pts.size();
                out.reserve(n * static_cast<size_t>(N));
                for (size_t i = 0; i < n; ++i) {
                    const Vec2 p0 = pts[(i + n - 1) % n];
                    const Vec2 p1 = pts[i];
                    const Vec2 p2 = pts[(i + 1) % n];
                    const Vec2 p3 = pts[(i + 2) % n];
                    for (int j = 0; j < N; ++j) {
                        out.push_back(EvalCatmullRom(static_cast<float>(j) * inv,
                                                     p0, p1, p2, p3));
                    }
                }
                outClosed = true;
            } else {
                const size_t n = pts.size();
                out.reserve((n - 1) * static_cast<size_t>(N) + 1);
                for (size_t i = 0; i + 1 < n; ++i) {
                    // Ghost endpoints reflect first/last для open ends.
                    const Vec2 p0 = (i == 0)
                        ? Vec2{ 2.0f * pts[0].x - pts[1].x, 2.0f * pts[0].y - pts[1].y }
                        : pts[i - 1];
                    const Vec2 p1 = pts[i];
                    const Vec2 p2 = pts[i + 1];
                    const Vec2 p3 = (i + 2 < n)
                        ? pts[i + 2]
                        : Vec2{ 2.0f * pts[n - 1].x - pts[n - 2].x,
                                2.0f * pts[n - 1].y - pts[n - 2].y };
                    for (int j = 0; j < N; ++j) {
                        out.push_back(EvalCatmullRom(static_cast<float>(j) * inv,
                                                     p0, p1, p2, p3));
                    }
                }
                out.push_back(pts.back());
            }
            break;
        }
    }
}

} // namespace

void ShapeRenderer::RenderTo(Graphics::LineBatch& batch) const {
    if (!IsEnabled() || shapes.empty() || !gameObject) return;

    const Vec2  pos   = gameObject->transform.position();
    const Vec2  scale = gameObject->transform.scale();
    const float rot   = gameObject->transform.Rotation2D();
    const float cR    = std::cos(rot), sR = std::sin(rot);

    auto toWorld = [&](Vec2 local) -> Vec2 {
        const float sx = local.x * scale.x;
        const float sy = local.y * scale.y;
        return { pos.x + cR * sx - sR * sy,
                 pos.y + sR * sx + cR * sy };
    };

    std::vector<Vec2> local;
    std::vector<Vec2> world;

    for (const auto& shape : shapes) {
        bool closed = false;
        TessellateLocal(shape, local, closed);
        if (local.size() < 2) continue;

        world.clear();
        world.reserve(local.size());
        for (const Vec2& p : local) world.push_back(toWorld(p));

        // Stroke-overload - поддерживает gradient/texture/material/tileLength.
        batch.AddPolyline(world.data(), world.size(), shape.stroke, closed);
    }
}

void ShapeRenderer::Render(Graphics::RenderContext& ctx) {
    if (!IsEnabled() || shapes.empty()) return;
    RenderTo(ctx.Lines());   // мировой line-batch (вперемешку со спрайтами)
}

Math::Rect ShapeRenderer::WorldBounds() const {
    // Loose world AABB (v1; cull-хук отложен). Радиус = макс. дистанция контрол-
    // точки от локального origin × scale + полутолщина штриха; круг вокруг world-
    // позиции - rotation-safe (вращение вокруг origin сохраняет дистанцию).
    if (shapes.empty() || !gameObject) return Math::Rect{};
    float maxR2 = 0.0f, maxThick = 0.0f;
    auto consider = [&](Vec2 p) { maxR2 = std::max(maxR2, p.x * p.x + p.y * p.y); };
    for (const auto& s : shapes) {
        maxThick = std::max(maxThick, s.stroke.thickness);
        for (const Vec2& p : s.points) consider(p);
        consider(s.a); consider(s.b); consider(s.c); consider(s.d);
        const float rr = s.radius + std::max(std::abs(s.halfSize.x), std::abs(s.halfSize.y));
        consider({ s.center.x + rr, s.center.y + rr });
        consider({ s.center.x - rr, s.center.y - rr });
    }
    const Vec3 wp = gameObject->transform.position();
    const Vec2 ws = gameObject->transform.scale();
    const float sc = std::max(std::abs(ws.x), std::abs(ws.y));
    const float r  = std::sqrt(maxR2) * sc + maxThick * 0.5f;
    return Math::Rect{ wp.x - r, wp.y - r, 2.0f * r, 2.0f * r };
}

} // namespace Fire2D
