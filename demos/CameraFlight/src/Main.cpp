// Демо «CameraFlight» - WASD-полёт камеры по миру спрайтов.
//
// Управление:
//   WASD        - движение камеры в её локальных осях
//   Q / E       - вращение камеры
//   Колесо мыши - zoom
//   R           - сброс позиции/вращения/zoom

#include <Fire2D/Fire2D.h>
#include <Fire2D/Graphics/RenderContext.h>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

constexpr float kWorldHalfW = 100.0f;
constexpr float kWorldHalfH = 100.0f;

std::shared_ptr<Graphics::Texture> MakeParticleTexture() {
    constexpr int N = 64;
    std::vector<uint32_t> pixels(N * N);
    const float cx = (N - 1) * 0.5f;
    const float cy = (N - 1) * 0.5f;
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const float dx = x - cx, dy = y - cy;
            const float r  = std::sqrt(dx * dx + dy * dy) / cx;
            const float a  = Clamp(1.0f - r, 0.0f, 1.0f);
            const uint32_t alpha = (uint32_t)(a * a * 255.0f);
            pixels[y * N + x] = (alpha << 24) | 0x00FFFFFFu;
        }
    }
    Graphics::TextureOptions o;
    o.minFilter = RHI::TextureFilter::Linear;
    o.magFilter = RHI::TextureFilter::Linear;
    return Graphics::Texture::FromPixels(pixels.data(), N, N, RHI::PixelFormat::RGBA8, o);
}

struct Particle {
    Vec2  pos;
    Vec2  velocity;
    float rotation;
    float angularVel;
    Color  color;
    float size;
};

} // namespace

// --- Объекты ----------------------------------------------------------------

// Управляет камерой: WASD, Q/E, колесо, R-сброс.
class CameraController : public GameObject {
public:
    void OnStart() override {
        m_Cam.SetViewSize(20.0f);
        m_Cam.backgroundColor = { 0.05f, 0.08f, 0.1f, 1.0f };  // фон экрана
        m_Cam.MakeMain();
    }

    void OnUpdate(float dt) override {
        using namespace Input;

        const float scroll = MouseWheel();
        if (scroll != 0.0f) {
            m_Cam.zoom *= std::pow(1.15f, scroll);
            m_Cam.zoom  = Clamp(m_Cam.zoom, 0.05f, 30.0f);
        }

        constexpr float kRotSpeed = Pi;
        if (IsKeyDown(Key::Q)) m_Cam.SetRotation2D(m_Cam.Rotation2D() + kRotSpeed * dt);
        if (IsKeyDown(Key::E)) m_Cam.SetRotation2D(m_Cam.Rotation2D() - kRotSpeed * dt);

        const float viewH     = m_Cam.ViewSize() / m_Cam.zoom;
        const float moveSpeed = viewH * 0.6f;

        Vec2 localDir{};
        if (IsKeyDown(Key::W)) localDir.y += 1.0f;
        if (IsKeyDown(Key::S)) localDir.y -= 1.0f;
        if (IsKeyDown(Key::A)) localDir.x -= 1.0f;
        if (IsKeyDown(Key::D)) localDir.x += 1.0f;

        if (localDir.x != 0.0f || localDir.y != 0.0f) {
            const float len = std::sqrt(localDir.x * localDir.x + localDir.y * localDir.y);
            localDir = localDir * (1.0f / len);
            const float rot = m_Cam.Rotation2D();
            const float c = std::cos(rot), s = std::sin(rot);
            const Vec2 worldDir{ c * localDir.x - s * localDir.y,
                                 s * localDir.x + c * localDir.y };
            m_Cam.SetPosition(Vec2(m_Cam.Position()) + worldDir * (moveSpeed * dt));
        }

        if (Input::IsKeyPressed(Key::R)) {
            m_Cam.SetPosition(Vec2{ 0.0f, 0.0f });
            m_Cam.SetRotation2D(0.0f);
            m_Cam.zoom     = 1.0f;
        }
    }

private:
    Graphics::BaseCamera m_Cam;
};

class FlightParticleSystem;

// Кастом-Renderer: рисует все частицы своей системы в shared SpriteBatch (ctx).
class ParticlesRenderer : public Renderer {
public:
    FlightParticleSystem* owner = nullptr;
    std::optional<Fire2D::Math::Bounds> WorldBounds() const override { return std::nullopt; }
    void Render(Fire2D::Graphics::RenderContext& ctx) override;
};

// Система частиц: обновляет и рисует 10 000 спрайтов через ParticlesRenderer
// (Renderer-компонент) - shared SpriteBatch сцены.
class FlightParticleSystem : public GameObject {
public:
    std::shared_ptr<Graphics::Texture> m_Texture;
    std::vector<Particle>              m_Particles;

    void OnStart() override {
        m_Texture = MakeParticleTexture();

        std::mt19937 rng(42);
        std::uniform_real_distribution<float> ud(-1.0f, 1.0f);
        auto r01 = [&]() { return 0.5f * (ud(rng) + 1.0f); };

        m_Particles.reserve(10000);
        for (int i = 0; i < 10000; ++i) {
            Particle p;
            p.pos        = { ud(rng) * kWorldHalfW, ud(rng) * kWorldHalfH };
            p.velocity   = { ud(rng) * 3.0f, ud(rng) * 3.0f };
            p.rotation   = r01() * Tau;
            p.angularVel = ud(rng) * 2.0f;
            p.color      = { r01(), r01(), r01(), 0.85f };
            p.size       = 0.15f + r01() * 0.4f;
            m_Particles.push_back(p);
        }

        auto* r = AddComponent<ParticlesRenderer>();
        r->owner = this;
    }

    void OnUpdate(float dt) override {
        for (auto& p : m_Particles) {
            p.pos      += p.velocity * dt;
            p.rotation += p.angularVel * dt;

            if (p.pos.x >  kWorldHalfW) { p.pos.x =  kWorldHalfW; p.velocity.x = -std::abs(p.velocity.x); }
            if (p.pos.x < -kWorldHalfW) { p.pos.x = -kWorldHalfW; p.velocity.x =  std::abs(p.velocity.x); }
            if (p.pos.y >  kWorldHalfH) { p.pos.y =  kWorldHalfH; p.velocity.y = -std::abs(p.velocity.y); }
            if (p.pos.y < -kWorldHalfH) { p.pos.y = -kWorldHalfH; p.velocity.y =  std::abs(p.velocity.y); }
        }
    }
};

void ParticlesRenderer::Render(Graphics::RenderContext& ctx) {
    if (!owner || owner->m_Particles.empty()) return;
    auto& batch = ctx.Sprites();
    for (const auto& p : owner->m_Particles) {
        Graphics::Sprite s;
        s.texture  = owner->m_Texture;
        s.position = Math::Vec3{ p.pos };
        s.size     = { p.size, p.size };
        s.rotation = Math::Quat::FromAxisAngle(Math::Vec3{ 0, 0, 1 }, p.rotation);
        s.color    = p.color;
        batch.Draw(s);
    }
}

// --- Приложение -------------------------------------------------------------

class CameraFlightDemo : public Application {
public:
    CameraFlightDemo()
        : Application(WindowDesc{ "Fire2D - Camera Flight (WASD)", 1280, 720 }) {}

    void OnInit() override {
        Instantiate<CameraController>();
        Instantiate<FlightParticleSystem>();
    }
};

int main(int, char**) {
    CameraFlightDemo demo;
    demo.Run();
    return 0;
}
