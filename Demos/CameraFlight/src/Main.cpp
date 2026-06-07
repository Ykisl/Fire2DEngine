// Демо «CameraFlight» — WASD-полёт камеры по миру спрайтов.
//
// Управление:
//   WASD        — движение камеры в её локальных осях
//   Q / E       — вращение камеры
//   Колесо мыши — zoom
//   R           — сброс позиции/вращения/zoom

#include <Fire2D/Fire2D.h>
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
    o.flipY     = false;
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
        if (IsKeyDown(Key::Q)) m_Cam.rotation += kRotSpeed * dt;
        if (IsKeyDown(Key::E)) m_Cam.rotation -= kRotSpeed * dt;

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
            const float c = std::cos(m_Cam.rotation), s = std::sin(m_Cam.rotation);
            const Vec2 worldDir{ c * localDir.x - s * localDir.y,
                                 s * localDir.x + c * localDir.y };
            m_Cam.position = m_Cam.position + worldDir * (moveSpeed * dt);
        }

        if (Input::IsKeyPressed(Key::R)) {
            m_Cam.position = {};
            m_Cam.rotation = 0.0f;
            m_Cam.zoom     = 1.0f;
        }
    }

private:
    Graphics::Camera2D m_Cam;
};

// Система частиц: обновляет и рисует 10 000 спрайтов вручную.
class ParticleSystem : public GameObject {
public:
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

    void OnRender() override {
        m_Batch.Begin();
        for (const auto& p : m_Particles) {
            Graphics::Sprite s;
            s.texture  = m_Texture;
            s.position = p.pos;
            s.size     = { p.size, p.size };
            s.rotation = p.rotation;
            s.color    = p.color;
            m_Batch.Draw(s);
        }
        m_Batch.End();
    }

private:
    std::shared_ptr<Graphics::Texture> m_Texture;
    Graphics::SpriteBatch              m_Batch{ 8192 };
    std::vector<Particle>              m_Particles;
};

// --- Приложение -------------------------------------------------------------

class CameraFlightDemo : public Application {
public:
    CameraFlightDemo()
        : Application(WindowDesc{ "Fire2D — Camera Flight (WASD)", 1280, 720 }) {}

    void OnInit() override {
        GetScene().clearColor = { 0.05f, 0.08f, 0.1f, 1.0f };
        Instantiate<CameraController>();
        Instantiate<ParticleSystem>();
    }
};

int main(int, char**) {
    CameraFlightDemo demo;
    demo.Run();
    return 0;
}
