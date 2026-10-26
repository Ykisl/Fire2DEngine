// ParticlesDemo - три эффекта в одной сцене:
//
// 1. Падающие листья (continuous) - emitter растянут по верху экрана,
//    низкая gravity, sin-ветер по X, rotation, fade-out gradient,
//    4 цветных варианта sprite'а.
//
// 2. Фонтан со splash через SubEmitter - emitter снизу в центре, Cone
//    направлен вверх, высокая начальная скорость, gravity. На событии
//    Death каждая капля spawn'ит mini-splash через SubEmitter (5 капелек
//    в стороны, очень короткая lifetime).
//
// 3. Burst на клик - LMB прямой Emit(30) в позицию мыши на отдельной
//    leaf-системе. Имитация "пробежал сквозь кучу листьев".

#include <Fire2D/Fire2D.h>
#include <Fire2D/Particles/ParticleSystem.h>

#include <cmath>
#include <cstdint>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;
using namespace Fire2D::Particles;

namespace {

constexpr float kHalfW = 12.0f;
constexpr float kHalfH = 8.0f;

// --- Procedural textures ----------------------------------------------------

std::shared_ptr<Graphics::Texture> MakeCircleTex(uint32_t rgb, int N = 32) {
    std::vector<uint32_t> px(N * N);
    const float c = (N - 1) * 0.5f;
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const float dx = x - c, dy = y - c;
            const float dist = std::sqrt(dx * dx + dy * dy) / c;
            const float a = Clamp(1.0f - dist, 0.0f, 1.0f);
            const uint8_t ai = (uint8_t)(a * 255.0f);
            px[y * N + x] = ((uint32_t)ai << 24) | rgb;
        }
    }
    return Graphics::Texture::FromPixels(px.data(), N, N,
        RHI::PixelFormat::RGBA8, Graphics::TextureOptions{});
}

// Лист - продолговатый овал. axisRatio < 1 → вытянут по Y, > 1 → по X.
std::shared_ptr<Graphics::Texture> MakeLeafTex(uint32_t rgb, float axisRatio = 0.55f) {
    constexpr int N = 32;
    std::vector<uint32_t> px(N * N);
    const float cx = (N - 1) * 0.5f;
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const float dx = (x - cx) / cx;
            const float dy = (y - cx) / cx / axisRatio;
            const float dist = std::sqrt(dx * dx + dy * dy);
            const float a = Clamp(1.0f - dist, 0.0f, 1.0f);
            const uint8_t ai = (uint8_t)(a * 255.0f);
            px[y * N + x] = ((uint32_t)ai << 24) | rgb;
        }
    }
    return Graphics::Texture::FromPixels(px.data(), N, N,
        RHI::PixelFormat::RGBA8, Graphics::TextureOptions{});
}

// --- Scene ------------------------------------------------------------------

// Cursor - GameObject который слушает мышь и дёргает burst.
class CursorEmitter : public GameObject {
public:
    explicit CursorEmitter(ParticleSystem* burst) : m_Burst(burst) {}
    void OnUpdate(float /*dt*/) override {
        auto* cam = Graphics::MainCamera();
        if (!cam || !m_Burst) return;
        if (Input::IsMousePressed(Input::MouseButton::Left)) {
            const Vec2 world = cam->ScreenToWorld(Input::MousePosition());
            m_Burst->EmitAt(30, world, { 0, 2.0f });
        }
    }
private:
    ParticleSystem* m_Burst;
};

class DemoScene : public Scene {
public:
    void OnLoad() override {
        auto* camGO = Instantiate<GameObject>();
        auto* cam   = camGO->AddComponent<Camera>(kHalfH * 2.0f);
        cam->backgroundColor = { 0.08f, 0.10f, 0.13f, 1.0f };
        cam->MakeMain();

        // ---------- Listья (continuous, верх экрана) ----------
        auto* leaves = Instantiate<ParticleSystem>();
        leaves->transform.SetPosition({ 0.0f, kHalfH + 1.0f });
        leaves->capacity = 200;
        leaves->loop     = true;
        leaves->duration = -1.0f;
        leaves->playOnAwake = true;

        leaves->emission.ratePerSecond = 12.0f;

        leaves->shape.shape    = EmitterShape::Box;
        leaves->shape.halfSize = { kHalfW, 0.5f };  // тонкая полоса сверху

        leaves->init.lifetimeMin = 4.0f;
        leaves->init.lifetimeMax = 7.0f;
        leaves->init.speedMin    = 0.3f;
        leaves->init.speedMax    = 0.8f;
        leaves->init.speedRandomDirection = false; // используем cone direction
        leaves->shape.coneDirection = -1.5708f;    // -π/2 = вниз
        leaves->init.sizeMin = 0.45f;
        leaves->init.sizeMax = 0.85f;
        leaves->init.rotationMin = -3.14f;
        leaves->init.rotationMax =  3.14f;
        leaves->init.angularVelMin = -1.5f;
        leaves->init.angularVelMax =  1.5f;

        leaves->gravity = { 0.0f, -1.4f };  // мягкое падение
        leaves->drag    = 0.4f;

        leaves->velocityOverLifetime.enabled = true;
        leaves->velocityOverLifetime.sinAmplitude = 8.0f;
        leaves->velocityOverLifetime.sinFrequency = 1.5f;

        leaves->colorOverLifetime.enabled = true;
        leaves->colorOverLifetime.gradient = ParticleGradient{
            { 0.0f, Color::White() },
            { 0.7f, Color::White() },
            { 1.0f, Color{ 1, 1, 1, 0 } },
        };

        leaves->render.randomSprite = true;
        // Hex: low→high = R,G,B,A. 0x00 BB GG RR = (alpha 0, set by ai later).
        leaves->render.textures = {
            MakeLeafTex(0x002277FF, 0.55f),    // bright orange  R=FF G=77 B=22
            MakeLeafTex(0x002233CC, 0.55f),    // deep red       R=CC G=33 B=22
            MakeLeafTex(0x0033CCFF, 0.6f),     // yellow         R=FF G=CC B=33
            MakeLeafTex(0x00225588, 0.5f),     // brown          R=88 G=55 B=22
        };

        // ---------- Sub-emitter: splash для фонтана ----------
        auto* splash = Instantiate<ParticleSystem>();
        splash->transform.SetPosition({ 0, 0 });
        splash->capacity = 300;
        splash->loop     = false;     // emit'им только через EmitAt
        splash->duration = 0.0f;
        splash->playOnAwake = false;
        splash->emission.enabled = false;   // никаких continuous

        splash->shape.shape  = EmitterShape::Point;
        splash->init.lifetimeMin = 0.25f;
        splash->init.lifetimeMax = 0.45f;
        splash->init.speedMin = 1.5f;
        splash->init.speedMax = 3.5f;
        splash->init.speedRandomDirection = true;
        splash->init.sizeMin = 0.1f;
        splash->init.sizeMax = 0.18f;

        splash->gravity = { 0.0f, -8.0f };

        splash->sizeOverLifetime.enabled = true;
        splash->sizeOverLifetime.curve = ParticleCurve::Linear(1.0f, 0.2f);

        splash->colorOverLifetime.enabled = true;
        splash->colorOverLifetime.gradient =
            ParticleGradient::FadeOut(Color{ 0.6f, 0.85f, 1.0f, 1.0f });

        splash->render.textures = { MakeCircleTex(0x00FFFFFF, 16) };

        // ---------- Фонтан ----------
        auto* fountain = Instantiate<ParticleSystem>();
        fountain->transform.SetPosition({ 0.0f, -kHalfH + 1.0f });
        fountain->capacity = 200;
        fountain->loop     = true;
        fountain->duration = -1.0f;
        fountain->playOnAwake = true;

        fountain->emission.ratePerSecond = 40.0f;

        fountain->shape.shape         = EmitterShape::Cone;
        fountain->shape.coneDirection = 1.5708f;   // π/2 = вверх
        fountain->shape.coneAngle     = 0.35f;     // узкая струя

        fountain->init.lifetimeMin = 1.0f;
        fountain->init.lifetimeMax = 1.4f;
        fountain->init.speedMin = 7.0f;
        fountain->init.speedMax = 9.0f;
        fountain->init.speedRandomDirection = false;
        fountain->init.sizeMin = 0.18f;
        fountain->init.sizeMax = 0.28f;

        fountain->gravity = { 0.0f, -12.0f };

        fountain->colorOverLifetime.enabled = true;
        fountain->colorOverLifetime.gradient = ParticleGradient{
            { 0.0f, Color{ 0.6f, 0.85f, 1.0f, 1.0f } },
            { 0.7f, Color{ 0.4f, 0.7f, 1.0f, 1.0f } },
            { 1.0f, Color{ 0.3f, 0.6f, 0.95f, 0.0f } },
        };

        fountain->render.textures = { MakeCircleTex(0x00FFFFFF, 16) };

        // SubEmitter: на смерть капли - splash burst.
        fountain->subEmitters.enabled = true;
        fountain->subEmitters.emitters.push_back(SubEmitter{
            .target          = splash,
            .event           = SubEmitterEvent::Death,
            .emitCount       = 4,
            .probability     = 0.6f,            // не каждая капля splash'ит
            .tag             = "",
            .inheritVelocity = 0.0f,
        });

        // ---------- Burst по клику ----------
        m_BurstSystem = Instantiate<ParticleSystem>();
        m_BurstSystem->transform.SetPosition({ 0, 0 });
        m_BurstSystem->capacity = 400;
        m_BurstSystem->loop = false;
        m_BurstSystem->duration = 0.0f;
        m_BurstSystem->playOnAwake = false;
        m_BurstSystem->emission.enabled = false;

        m_BurstSystem->shape.shape = EmitterShape::Point;
        m_BurstSystem->init.lifetimeMin = 0.8f;
        m_BurstSystem->init.lifetimeMax = 1.6f;
        m_BurstSystem->init.speedMin = 3.5f;
        m_BurstSystem->init.speedMax = 6.5f;
        m_BurstSystem->init.speedRandomDirection = true;
        m_BurstSystem->init.sizeMin = 0.3f;
        m_BurstSystem->init.sizeMax = 0.6f;
        m_BurstSystem->init.rotationMin = -3.14f;
        m_BurstSystem->init.rotationMax =  3.14f;
        m_BurstSystem->init.angularVelMin = -8.0f;
        m_BurstSystem->init.angularVelMax =  8.0f;

        m_BurstSystem->gravity = { 0.0f, -3.0f };
        m_BurstSystem->drag = 1.2f;

        m_BurstSystem->velocityOverLifetime.enabled = true;
        m_BurstSystem->velocityOverLifetime.sinAmplitude = 3.0f;
        m_BurstSystem->velocityOverLifetime.sinFrequency = 2.5f;

        m_BurstSystem->colorOverLifetime.enabled = true;
        m_BurstSystem->colorOverLifetime.gradient = ParticleGradient{
            { 0.0f, Color::White() },
            { 0.6f, Color::White() },
            { 1.0f, Color{ 1, 1, 1, 0 } },
        };

        m_BurstSystem->render.randomSprite = true;
        m_BurstSystem->render.textures = leaves->render.textures;  // те же sprite'ы

        Instantiate<CursorEmitter>(m_BurstSystem);
    }

    void OnUnload() override {}

private:
    ParticleSystem* m_BurstSystem = nullptr;
};

class Game : public Application {
public:
    Game() : Application(WindowDesc{ "Fire2D - Particles Demo", 1280, 720 }) {}
    void OnInit() override { LoadScene(std::make_unique<DemoScene>()); }
};

} // namespace

int main() {
    Game{}.Run();
    return 0;
}
