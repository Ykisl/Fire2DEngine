// Демонстрация Rigidbody2D + collision response. 20 шариков падают сверху,
// сталкиваются друг с другом и стенками. Гравитация, restitution (bounce),
// linear drag - всё работает через PhysicsWorld.
//
// Управление:
//   ЛКМ - спавнит новый шарик в позиции мыши.
//   R   - сбрасывает сцену.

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
            const float dist = std::sqrt(dx * dx + dy * dy) / cx;
            const float a = Clamp(1.0f - dist, 0.0f, 1.0f);
            const uint8_t ai = (uint8_t)(a * 255.0f);
            px[y * N + x] = ((uint32_t)ai << 24) | 0x00FFFFFFu;
        }
    }
    return Graphics::Texture::FromPixels(px.data(), N, N, RHI::PixelFormat::RGBA8, Graphics::TextureOptions{});
}

// Box-текстура - квадрат с тёмным крестом, чтобы было видно вращение.
std::shared_ptr<Graphics::Texture> MakeBoxTex() {
    constexpr int N = 64;
    std::vector<uint32_t> px(N * N);
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const bool edge = (x == 0 || y == 0 || x == N - 1 || y == N - 1);
            const bool cross = (std::abs(x - y) < 2) || (std::abs(x + y - (N - 1)) < 2);
            uint32_t c = 0xFFFFFFFFu;
            if (cross)            c = 0xFF202028u;
            if (edge)             c = 0xFF000000u;
            px[y * N + x] = c;
        }
    }
    return Graphics::Texture::FromPixels(px.data(), N, N, RHI::PixelFormat::RGBA8, Graphics::TextureOptions{});
}

// Единая плотность всех динамических тел (кг на м² мира). Mass = area *
// density - крупный объект тяжелее, столкновения выглядят физично
// (мелкий мяч не расталкивает большой ящик).
constexpr float kDensity = 1.5f;

// Стенка - static collider (без Rigidbody2D). Используется для bounds.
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

// Шарик - динамическое тело.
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
        col->friction  = 0.3f;     // среднее трение - круги катятся, но замедляются

        auto* rb = AddComponent<Rigidbody2D>();
        rb->mass        = Pi * m_Radius * m_Radius * kDensity;   // area * density
        rb->restitution = 0.6f;     // меньше bounce - drama от вращения, не от прыжков
        rb->linearDrag  = 0.02f;
        rb->angularDrag = 0.05f;    // вращение тоже затухает
        rb->gravity     = { 0.0f, -25.0f };
    }

    // Реакция на collision - flash цвет на короткое время.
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

// Convex polygon body - пентагон / гексагон, демонстрирует PolygonCollider.
// Visualized через Debug::DrawLine (outline), без sprite.
class Polygon : public GameObject {
public:
    Polygon(Vec2 pos, int sides, float radius, Color color)
        : m_Pos(pos), m_Sides(sides), m_Radius(radius), m_Color(color) {}

    void OnInit() override {
        transform.SetPosition(m_Pos);

        auto* col = AddComponent<PolygonCollider>(
            PolygonCollider::Regular(m_Sides, m_Radius));
        col->isTrigger = false;
        col->friction  = 0.5f;

        auto* rb = AddComponent<Rigidbody2D>();
        // Area ≈ π·r² для regular polygon (close approx).
        rb->mass        = Pi * m_Radius * m_Radius * kDensity;
        rb->restitution = 0.25f;
        rb->linearDrag  = 0.03f;
        rb->angularDrag = 0.08f;
        rb->gravity     = { 0.0f, -25.0f };
    }

    // OnLateUpdate (after all updates + physics) - дёргает Debug:: overlay,
    // который флашится последним в Scene::Render.
    void OnLateUpdate(float) override {
        auto* col = GetComponent<PolygonCollider>();
        if (!col) return;
        const auto wv = col->WorldVertices();
        // Closed polyline с Miter join - чистые углы вместо рваных сегментов.
        Debug::DrawPolyline(wv.data(), wv.size(), m_Color, 0.06f, /*closed=*/true);
    }

private:
    Vec2  m_Pos;
    int   m_Sides;
    float m_Radius;
    Color m_Color;
};

// Bullet - маленький быстрый CCD-body. Без CCD проскочил бы сквозь стену
// между fixed-step'ами. С CCD sweep'ится по пути, bounce'ается на restitution.
class Bullet : public GameObject {
public:
    Bullet(Vec2 pos, Vec2 vel, Color color)
        : m_Pos(pos), m_Vel(vel), m_Color(color) {}

    void OnInit() override {
        transform.SetPosition(m_Pos);
        auto* sr = AddComponent<SpriteRenderer>();
        sr->texture = MakeCircleTex();
        sr->size    = { 0.18f, 0.18f };  // тонкая пуля - без CCD точно бы tunnel'ила
        sr->color   = m_Color;

        auto* col = AddComponent<CircleCollider>(0.09f);
        col->isTrigger = false;
        col->friction  = 0.0f;

        auto* rb = AddComponent<Rigidbody2D>();
        rb->mass        = Pi * 0.09f * 0.09f * kDensity;   // area * density (~0.04)
        rb->restitution = 0.95f;       // высокий bounce - пуля прыгает
        rb->linearDrag  = 0.0f;        // никакого drag - летим вечно
        rb->useGravity  = false;       // bullet'ы не падают
        rb->velocity    = m_Vel;

        // CCD: чтобы пуля на 80+ м/с не tunnel'ила.
        rb->useCCD      = true;
        rb->ccdMinSpeed = 20.0f;       // ниже - обычный teleport (дешевле)
    }
private:
    Vec2  m_Pos;
    Vec2  m_Vel;
    Color m_Color;
    std::shared_ptr<Graphics::Texture> m_Tex;
};

// Box body - динамический box, заметно вращается от off-center hits.
class Box : public GameObject {
public:
    Box(Vec2 pos, Vec2 size, Color color, float initialAngle = 0.0f)
        : m_Pos(pos), m_Size(size), m_Color(color), m_Angle(initialAngle) {}

    void OnInit() override {
        transform.SetPosition(m_Pos);
        transform.SetRotation2D(m_Angle);

        auto* sr = AddComponent<SpriteRenderer>();
        sr->texture = MakeBoxTex();
        sr->size    = m_Size;
        sr->color   = m_Color;

        auto* col = AddComponent<BoxCollider>(m_Size);
        col->isTrigger = false;
        col->friction  = 0.6f;     // выше чем у мячиков - для красивого stacking

        auto* rb = AddComponent<Rigidbody2D>();
        rb->mass        = m_Size.x * m_Size.y * kDensity;  // area * density
        rb->restitution = 0.2f;     // боксы не прыгают
        rb->linearDrag  = 0.05f;
        rb->angularDrag = 0.1f;
        rb->gravity     = { 0.0f, -25.0f };
        // inertia auto-computed по m, w, h на первом Step через RecomputeInertia.
    }

private:
    Vec2  m_Pos;
    Vec2  m_Size;
    Color m_Color;
    float m_Angle;
};

class Spawner : public GameObject {
public:
    void OnUpdate(float /*dt*/) override {
        auto* cam = Graphics::MainCamera();
        if (!cam) return;
        const Vec2 mouseWorld = cam->ScreenToWorld(Input::MousePosition());

        // LMB - спавн шарика.
        if (Input::IsMousePressed(Input::MouseButton::Left)) {
            std::uniform_real_distribution<float> rRad(0.25f, 0.6f);
            std::uniform_real_distribution<float> rCol(0.4f, 1.0f);
            const float r = rRad(m_Rng);
            const Color col{ rCol(m_Rng), rCol(m_Rng), rCol(m_Rng), 1.0f };
            GetScene()->Instantiate<Ball>(mouseWorld, r, col);
        }
        // RMB - спавн box'а (демонстрирует angular dynamics).
        if (Input::IsMousePressed(Input::MouseButton::Right)) {
            std::uniform_real_distribution<float> rSize(0.6f, 1.2f);
            std::uniform_real_distribution<float> rCol(0.4f, 1.0f);
            std::uniform_real_distribution<float> rAng(-Pi * 0.25f, Pi * 0.25f);
            const Vec2  sz{ rSize(m_Rng), rSize(m_Rng) };
            const Color col{ rCol(m_Rng), rCol(m_Rng), rCol(m_Rng), 1.0f };
            GetScene()->Instantiate<Box>(mouseWorld, sz, col, rAng(m_Rng));
        }
        // MMB - спавн polygon'а (пентагон / гексагон / heptagon).
        if (Input::IsMousePressed(Input::MouseButton::Middle)) {
            std::uniform_int_distribution<int>   rSides(5, 7);
            std::uniform_real_distribution<float> rR(0.4f, 0.7f);
            std::uniform_real_distribution<float> rCol(0.4f, 1.0f);
            const Color col{ rCol(m_Rng), rCol(m_Rng), rCol(m_Rng), 1.0f };
            GetScene()->Instantiate<Polygon>(mouseWorld, rSides(m_Rng), rR(m_Rng), col);
        }
        // B - выстрелить CCD-пулю из центра к курсору на 80 м/с.
        // Без CCD пуля проскочила бы стену; с CCD bounce'ается.
        if (Input::IsKeyPressed(Input::Key::B)) {
            const Vec2 dir = mouseWorld.Normalized();
            std::uniform_real_distribution<float> rCol(0.6f, 1.0f);
            const Color col{ 1.0f, rCol(m_Rng), 0.2f, 1.0f };
            GetScene()->Instantiate<Bullet>(Vec2{ 0.0f, 0.0f }, dir * 80.0f, col);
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
        // FixedStep 1/120 даёт устойчивее resolve на быстрых шариках.
        GetApplication()->SetFixedStep(1.0f / 120.0f);

        auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(kWorldHalfH * 2.0f);
        cam->backgroundColor = { 0.05f, 0.07f, 0.12f, 1.0f };
        cam->MakeMain();

        // Стенки - пол, потолок, лево, право.
        const Color wallC = { 0.25f, 0.32f, 0.45f, 1.0f };
        Instantiate<Wall>(Vec2{ 0.0f, -kWorldHalfH },         Vec2{ kWorldHalfW + 1.0f, 0.5f }, wallC);  // floor
        Instantiate<Wall>(Vec2{ 0.0f,  kWorldHalfH },         Vec2{ kWorldHalfW + 1.0f, 0.5f }, wallC);  // ceiling
        Instantiate<Wall>(Vec2{ -kWorldHalfW, 0.0f },         Vec2{ 0.5f, kWorldHalfH }, wallC);        // left
        Instantiate<Wall>(Vec2{  kWorldHalfW, 0.0f },         Vec2{ 0.5f, kWorldHalfH }, wallC);        // right

        std::mt19937 rng{ 12345 };
        std::uniform_real_distribution<float> rx(-kWorldHalfW + 1.5f, kWorldHalfW - 1.5f);
        std::uniform_real_distribution<float> ry(2.0f, kWorldHalfH - 1.0f);
        std::uniform_real_distribution<float> rCol(0.4f, 1.0f);

        // Начальные шарики.
        std::uniform_real_distribution<float> rRad(0.3f, 0.55f);
        for (int i = 0; i < 8; ++i) {
            Instantiate<Ball>(
                Vec2{ rx(rng), ry(rng) },
                rRad(rng),
                Color{ rCol(rng), rCol(rng), rCol(rng), 1.0f });
        }
        // Начальные polygons - пентагоны / гексагоны.
        std::uniform_int_distribution<int> rSides(5, 7);
        std::uniform_real_distribution<float> rPolyR(0.4f, 0.65f);
        for (int i = 0; i < 4; ++i) {
            Instantiate<Polygon>(
                Vec2{ rx(rng), ry(rng) },
                rSides(rng),
                rPolyR(rng),
                Color{ rCol(rng), rCol(rng), rCol(rng), 1.0f });
        }
        // Начальные boxes - большие, вращаются от ударов.
        std::uniform_real_distribution<float> rSize(0.7f, 1.3f);
        std::uniform_real_distribution<float> rAng(-Pi * 0.25f, Pi * 0.25f);
        for (int i = 0; i < 5; ++i) {
            Instantiate<Box>(
                Vec2{ rx(rng), ry(rng) },
                Vec2{ rSize(rng), rSize(rng) },
                Color{ rCol(rng), rCol(rng), rCol(rng), 1.0f },
                rAng(rng));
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
    Game() : Application({ "Fire2D - Rigidbody2D (LMB=ball RMB=box MMB=polygon B=bullet R=reset)", 1280, 720 }) {}
    void OnInit() override { LoadScene(Spawner::MakePhysicsScene()); }
};

} // namespace

int main(int, char**) { Game{}.Run(); return 0; }
