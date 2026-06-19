// ShapesDemo - production vector graphics через ShapeRenderer.
//
// Демонстрирует:
//   - Cubic / quadratic Bezier с разной segments-плотностью
//   - Centripetal Catmull-Rom spline через подвижные точки (анимация)
//   - Closed polyline с разными join modes (Miter / Bevel / Round)
//   - Circle / Box / OBB с тонкими stroke'ами
//   - Local-space shapes - крутятся / двигаются вместе с GameObject

#include <Fire2D/Fire2D.h>
#include <Fire2D/Scene/ShapeRenderer.h>
#include <Fire2D/Graphics/Shape.h>

#include <cmath>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;
using namespace Fire2D::Graphics;

namespace {

// Процедурная "верёвка" - тёмные/светлые полосы поперёк (V), tiled по U.
std::shared_ptr<Graphics::Texture> MakeRopeTex() {
    constexpr int W = 32;
    constexpr int H = 16;
    std::vector<uint32_t> px(W * H);
    for (int y = 0; y < H; ++y) {
        // Across-thickness: brighter в центре, темнее по краям.
        const float vy = std::abs((y + 0.5f) / H - 0.5f) * 2.0f;
        const uint8_t shade = (uint8_t)(255 * (1.0f - vy * vy * 0.6f));
        for (int x = 0; x < W; ++x) {
            // Along-length: диагональные полоски (twist visual)
            const int diag = (x + y * 2) % 6;
            const uint8_t dark = diag < 2 ? (uint8_t)(shade * 0.6f) : shade;
            px[y * W + x] = (0xFFu << 24) | (dark << 16) | (dark << 8) | dark;
        }
    }
    Graphics::TextureOptions opts;
    opts.wrapU = RHI::TextureWrap::Repeat;
    opts.wrapV = RHI::TextureWrap::ClampToEdge;
    return Graphics::Texture::FromPixels(px.data(), W, H,
        RHI::PixelFormat::RGBA8, opts);
}

// Анимированный owner - крутится, чтобы было видно local-space transform.
class Spinner : public GameObject {
public:
    explicit Spinner(float speed) : m_Speed(speed) {}
    void OnUpdate(float dt) override {
        m_T += dt * m_Speed;
        transform.SetRotation2D(m_T);
    }
private:
    float m_T = 0.0f;
    float m_Speed;
};

// Catmull-Rom через bobbing points'ы - показывает плавную кривую.
class WigglyCurve : public GameObject {
public:
    void OnInit() override {
        m_Sr = AddComponent<ShapeRenderer>();
        // Initial placeholder - обновляется в OnUpdate.
        m_Sr->AddCatmullRom({ {-4,0}, {-2,0}, {0,0}, {2,0}, {4,0} }, /*closed=*/false, 24,
            Stroke{ .color = { 0.4f, 0.9f, 1.0f, 1.0f }, .thickness = 0.08f });
    }
    void OnUpdate(float dt) override {
        m_T += dt;
        // Перебиваем единственный shape (на самом деле через прямой доступ).
        auto& shp = m_Sr->shapes[0];
        shp.points.clear();
        for (int i = -4; i <= 4; ++i) {
            const float x = static_cast<float>(i);
            const float y = std::sin(m_T * 1.5f + x * 0.8f) * 0.6f;
            shp.points.push_back({ x, y });
        }
    }
private:
    ShapeRenderer* m_Sr = nullptr;
    float m_T = 0.0f;
};

class DemoScene : public Scene {
public:
    void OnLoad() override {
        auto* camGO = Instantiate<GameObject>();
        auto* cam = camGO->AddComponent<Camera>(12.0f);
        cam->backgroundColor = { 0.05f, 0.06f, 0.10f, 1.0f };
        cam->MakeMain();

        // ---- Cubic Bezier - гладкая S-кривая, neon-cyan -------------------
        {
            auto* go = Instantiate<GameObject>();
            go->transform.SetPosition({ -6, 3 });
            auto* sr = go->AddComponent<ShapeRenderer>();
            sr->AddBezier({ 0, 0 }, { 1, 2 }, { 3, -2 }, { 4, 0 }, 32,
                Stroke{ .color = Color{ 0.3f, 1.0f, 0.9f, 1.0f }, .thickness = 0.08f });
        }

        // ---- Quadratic Bezier - arc -------------------------------------
        {
            auto* go = Instantiate<GameObject>();
            go->transform.SetPosition({ 1, 3 });
            auto* sr = go->AddComponent<ShapeRenderer>();
            sr->AddQuadBezier({ 0, 0 }, { 2, 3 }, { 4, 0 }, 24,
                Stroke{ .color = Color{ 1.0f, 0.7f, 0.3f, 1.0f }, .thickness = 0.07f });
        }

        // ---- Catmull-Rom - анимированный wiggly trail --------------------
        {
            auto* go = Instantiate<WigglyCurve>();
            go->transform.SetPosition({ 0, -3 });
        }

        // ---- Closed polyline в трёх join modes ----------------------------
        // Острый угол чтобы разница была видна. Pentagram-like спираль.
        const std::vector<Vec2> spiral = {
            { -1.0f, -0.6f }, { 0.0f, 1.0f }, { 1.0f, -0.6f },
            { -0.9f, 0.4f }, { 0.9f, 0.4f },
        };

        {   // Miter (default)
            auto* go = Instantiate<GameObject>();
            go->transform.SetPosition({ -6, -1 });
            auto* sr = go->AddComponent<ShapeRenderer>();
            sr->AddPolyline(spiral, /*closed=*/true,
                Stroke{ .color = Color::White(), .thickness = 0.10f,
                        .join = LineJoin::Miter, .miterLimit = 8.0f });
        }
        {   // Bevel
            auto* go = Instantiate<GameObject>();
            go->transform.SetPosition({ -2, -1 });
            auto* sr = go->AddComponent<ShapeRenderer>();
            sr->AddPolyline(spiral, /*closed=*/true,
                Stroke{ .color = Color{ 1, 0.6f, 0.2f, 1 }, .thickness = 0.10f,
                        .join = LineJoin::Bevel });
        }
        {   // Round
            auto* go = Instantiate<GameObject>();
            go->transform.SetPosition({ 2, -1 });
            auto* sr = go->AddComponent<ShapeRenderer>();
            sr->AddPolyline(spiral, /*closed=*/true,
                Stroke{ .color = Color{ 0.5f, 0.7f, 1.0f, 1 }, .thickness = 0.10f,
                        .join = LineJoin::Round, .roundSegments = 8 });
        }

        // ---- Крутящийся "магический круг" - Circle + OBB + дополн.детали --
        {
            auto* go = Instantiate<Spinner>(0.7f);
            go->transform.SetPosition({ 6, -1 });
            auto* sr = go->AddComponent<ShapeRenderer>();
            // Большой outer circle
            sr->AddCircle({ 0, 0 }, 1.5f, 64,
                Stroke{ .color = Color{ 0.9f, 0.3f, 1.0f, 1 }, .thickness = 0.06f });
            // Inner circle
            sr->AddCircle({ 0, 0 }, 0.9f, 48,
                Stroke{ .color = Color{ 0.7f, 0.4f, 1.0f, 1 }, .thickness = 0.04f });
            // Внутренний треугольник
            sr->AddPolyline(
                { { 0, 1.2f }, { 1.04f, -0.6f }, { -1.04f, -0.6f } },
                /*closed=*/true,
                Stroke{ .color = Color{ 1.0f, 0.5f, 1.0f, 1 }, .thickness = 0.05f,
                        .join = LineJoin::Round, .roundSegments = 6 });
            // Точки-лучи на orbit'е
            for (int i = 0; i < 8; ++i) {
                const float a = static_cast<float>(i) * 0.785398f;  // π/4
                sr->AddCircle({ std::cos(a) * 1.5f, std::sin(a) * 1.5f }, 0.06f, 12,
                    Stroke{ .color = Color::Yellow(), .thickness = 0.04f });
            }
        }

        // ---- Большая closed Catmull-Rom - органичная capsule shape ------
        {
            auto* go = Instantiate<Spinner>(-0.3f);
            go->transform.SetPosition({ 6, 3 });
            auto* sr = go->AddComponent<ShapeRenderer>();
            sr->AddCatmullRom(
                { { 0, 1.2f }, { 1.0f, 0.6f }, { 1.2f, -0.6f },
                  { 0, -1.2f }, { -1.2f, -0.6f }, { -1.0f, 0.6f } },
                /*closed=*/true, 24,
                Stroke{ .color = Color{ 1.0f, 0.95f, 0.5f, 1 }, .thickness = 0.07f });
        }

        // ---- Поясняющий header сверху через простые линии ----------------
        {
            auto* go = Instantiate<GameObject>();
            go->transform.SetPosition({ 0, 5.5f });
            auto* sr = go->AddComponent<ShapeRenderer>();
            // Декоративная линия под "header"
            sr->AddLine({ -10, 0 }, { 10, 0 },
                Stroke{ .color = Color{ 0.3f, 0.3f, 0.4f, 1 }, .thickness = 0.02f });
        }

        // ---- Tiled rope - Catmull-Rom + rope texture (tileLength) -------
        {
            auto ropeTex = MakeRopeTex();
            auto* go = Instantiate<GameObject>();
            go->transform.SetPosition({ -10, 4.5f });
            auto* sr = go->AddComponent<ShapeRenderer>();
            // Подвешенная "цепь" из 6 точек - slight catenary sag
            sr->AddCatmullRom(
                { { 0.0f, 0.0f }, { 1.5f, -0.4f }, { 3.0f, -0.7f },
                  { 4.5f, -0.7f }, { 6.0f, -0.4f }, { 7.5f, 0.0f } },
                /*closed=*/false, /*segmentsPerSpan=*/24,
                Stroke{ .color      = Color::White(),
                        .endColor   = Color::White(),
                        .thickness  = 0.25f,
                        .join       = LineJoin::Miter,
                        .texture    = ropeTex,
                        .tileLength = 0.4f });   // повтор каждые 0.4 world units
        }

        // ---- Color gradient вдоль линии - laser-like (без texture) ------
        {
            auto* go = Instantiate<GameObject>();
            go->transform.SetPosition({ -10, 1.5f });
            auto* sr = go->AddComponent<ShapeRenderer>();
            sr->AddLine({ 0, 0 }, { 8, 0.5f },
                Stroke{ .color    = Color{ 1.0f, 0.2f, 0.8f, 1.0f },  // start magenta
                        .endColor = Color{ 0.2f, 1.0f, 1.0f, 1.0f },  // end cyan
                        .thickness = 0.15f });
        }
    }

    void OnUnload() override {}
};

class Game : public Application {
public:
    Game() : Application({ "Fire2D - Vector Shapes (Bezier / CatmullRom / Joins)", 1280, 720 }) {}
    void OnInit() override { LoadScene(std::make_unique<DemoScene>()); }
};

} // namespace

int main() { Game{}.Run(); return 0; }
