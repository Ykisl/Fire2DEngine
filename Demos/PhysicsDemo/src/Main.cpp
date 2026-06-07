// Демонстрация Rigidbody2D + collision response. 20 шариков падают сверху,
// сталкиваются друг с другом и стенками. Гравитация, restitution (bounce),
// linear drag — всё работает через PhysicsWorld.
//
// Управление:
//   ЛКМ — спавнит новый шарик в позиции мыши.
//   R   — сбрасывает сцену.

#include <Fire2D/Fire2D.h>
#include <Fire2D/Physics/Rigidbody2D.h>
#include <Fire2D/Physics/Contact.h>

#include <cstdint>
#include <random>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

constexpr float kWorldHalfW = 12.0f;
constexpr float kWorldHalfH = 8.0f;

std::shared_ptr<Graphics::Texture> MakeCircleTex() {
    constexpr int N = 64;
    std::vector<uint32_t> px(N * N);
    const float cx = (N - 1) * 0.5f;
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const float dx = x - cx, dy = y - cx;
            const float r = std::sqrt(dx * dx + dy * dy) / cx;
            const float a = Clamp(1.0f - r, 0.0f, 1.0f);
            const uint8_t ai = (uint8_t)(a * 255.0f);
            px[y * N + x] = ((uint32_t)ai << 24) | 0x00FFFFFFu;
        }
    }
    Graphics::TextureOptions o; o.flipY = false;
    return Graphics::Texture::FromPixels(px.data(), N, N, RHI::PixelFormat::RGBA8, o);
}

// Стенка — static collider (без Rigidbody2D). Используется для bounds.
class Wall : public GameObject {
public:
    Wall(Vec2 center, Vec2 halfSize, Color color)
        : m_Center(center), m_HalfSize(halfSize), m_Color(color) {}

    void OnInit() override {
        transform.SetPosition(m_Center);
        auto* sr = AddComponent<SpriteRenderer>();
        sr->texture = Graphics::Texture::White();
        sr->size    = { m_HalfSize.x * 2.0f, m_HalfSize.y * 2.0f };
        sr->color   = m_Color;

        auto* col = AddComponent<BoxCollider>(Vec2{ m_HalfSize.x * 2.0f, m_HalfSize.y * 2.0f });
        col->isTrigger = false;
    }
private:
    Vec2 m_Center, m_HalfSize;
    Color m_Color;
};

// Шарик — динамическое тело.
class Ball : public GameObject {
public:
    Ball(Vec2 pos, float radius, Color color)
        : m_Pos(pos), m_Radius(radius), m_Color(color) {}

    void OnInit() override {
        transform.SetPosition(m_Pos);
        auto* sr = AddComponent<SpriteRenderer>();
        sr->texture = m_Tex ? m_Tex : MakeCircleTex();
        sr->size    = { m_Radius * 2.0f, m_Radius * 2.0f };
        sr->color   = m_Color;

        auto* col = AddComponent<CircleCollider>(m_Radius);
        col->isTrigger = false;

        auto* rb = AddComponent<Rigidbody2D>();
        rb->mass        = 1.0f;
        rb->restitution = 0.85f;    // высокая прыгучесть
        rb->linearDrag  = 0.02f;    // минимальное воздушное трение
        rb->gravity     = { 0.0f, -25.0f };  // экстремальная гравитация для drama
    }

    // Реакция на collision — flash цвет на короткое время.
    void OnCollisionEnter(Collider* /*other*/, const Contact& /*c*/) override {
        auto* sr = GetComponent<SpriteRenderer>();
        if (!sr) return;
        const Color flash{ 1.0f, 1.0f, 1.0f, 1.0f };
        const Color orig = m_Color;
        using namespace Fire2D::Animation;
        sr->color = flash;
        // Tween от white обратно к orig за 0.3с.
        Tween::ColorSR(*sr, orig, 0.3f).SetEase(Easing::OutQuad);
    }

private:
    Vec2  m_Pos;
    float m_Radius;
    Color  m_Color;
    std::shared_ptr<Graphics::Texture> m_Tex;
};

class Spawner : public GameObject {
public:
    void OnUpdate(float /*dt*/) override {
        if (Input::IsMousePressed(Input::MouseButton::Left)) {
            auto* cam = Graphics::MainCamera();
            if (!cam) return;
            const Vec2 mouseWorld = cam->ScreenToWorld(Input::MousePosition());

            // Случайный размер + цвет.
            std::uniform_real_distribution<float> rRad(0.25f, 0.6f);
            std::uniform_real_distribution<float> rCol(0.4f, 1.0f);
            const float r = rRad(m_Rng);
            const Color col{ rCol(m_Rng), rCol(m_Rng), rCol(m_Rng), 1.0f };

            GetScene()->Instantiate<Ball>(mouseWorld, r, col);
        }
        if (Input::IsKeyPressed(Input::Key::R)) {
            GetScene()->GetApplication()->LoadScene(MakePhysicsScene());
        }
    }

    static std::unique_ptr<Scene> MakePhysicsScene();

private:
    std::mt19937 m_Rng{ std::random_device{}() };
};

class PhysicsScene : public Scene {
public:
    void OnLoad() override {
        clearColor = { 0.05f, 0.07f, 0.12f, 1.0f };
        // FixedStep 1/120 даёт устойчивее resolve на быстрых шариках.
        GetApplication()->SetFixedStep(1.0f / 120.0f);

        auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(kWorldHalfH * 2.0f);
        cam->MakeMain();

        // Стенки — пол, потолок, лево, право.
        const Color wallC = { 0.25f, 0.32f, 0.45f, 1.0f };
        Instantiate<Wall>(Vec2{ 0.0f, -kWorldHalfH },         Vec2{ kWorldHalfW + 1.0f, 0.5f }, wallC);  // floor
        Instantiate<Wall>(Vec2{ 0.0f,  kWorldHalfH },         Vec2{ kWorldHalfW + 1.0f, 0.5f }, wallC);  // ceiling
        Instantiate<Wall>(Vec2{ -kWorldHalfW, 0.0f },         Vec2{ 0.5f, kWorldHalfH }, wallC);        // left
        Instantiate<Wall>(Vec2{  kWorldHalfW, 0.0f },         Vec2{ 0.5f, kWorldHalfH }, wallC);        // right

        // Несколько начальных шариков.
        std::mt19937 rng{ 12345 };
        std::uniform_real_distribution<float> rx(-kWorldHalfW + 1.5f, kWorldHalfW - 1.5f);
        std::uniform_real_distribution<float> ry(2.0f, kWorldHalfH - 1.0f);
        std::uniform_real_distribution<float> rRad(0.3f, 0.55f);
        std::uniform_real_distribution<float> rCol(0.4f, 1.0f);
        for (int i = 0; i < 12; ++i) {
            Instantiate<Ball>(
                Vec2{ rx(rng), ry(rng) },
                rRad(rng),
                Color{ rCol(rng), rCol(rng), rCol(rng), 1.0f });
        }

        Instantiate<Spawner>();
    }

    void OnUnload() override {}
};

std::unique_ptr<Scene> Spawner::MakePhysicsScene() {
    return std::make_unique<PhysicsScene>();
}

class Game : public Application {
public:
    Game() : Application({ "Fire2D — Rigidbody2D physics (LMB=spawn, R=reset)", 1280, 720 }) {}
    void OnInit() override { LoadScene(Spawner::MakePhysicsScene()); }
};

} // namespace

int main(int, char**) { Game{}.Run(); return 0; }
