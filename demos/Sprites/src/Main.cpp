// Демо «Sprite Batch» - тысячи спрайтов одним draw call.

#include <Fire2D/Fire2D.h>
#include <Fire2D/Graphics/RenderContext.h>
#include <cstdint>
#include <random>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

std::shared_ptr<Graphics::Texture> MakeParticleTexture() {
    constexpr int N = 64;
    std::vector<uint32_t> pixels(N * N);
    const float cx = (N - 1) * 0.5f;
    const float cy = (N - 1) * 0.5f;
    const float maxR = cx;
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const float dx = x - cx, dy = y - cy;
            const float r = std::sqrt(dx * dx + dy * dy) / maxR;
            const float a = Clamp(1.0f - r, 0.0f, 1.0f);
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

class SpritesScene;

// Кастом-Renderer: рисует все частицы своей системы в shared SpriteBatch (ctx).
class SpritesRenderer : public Renderer {
public:
    SpritesScene* owner = nullptr;
    std::optional<Math::Bounds> WorldBounds() const override { return std::nullopt; }
    void Render(Graphics::RenderContext& ctx) override;
};

class SpritesScene : public GameObject {
public:
    std::shared_ptr<Graphics::Texture>   m_Texture;
    std::vector<Particle>                m_Particles;

    void OnStart() override {
        m_Camera.SetViewSize(20.0f);
        m_Camera.backgroundColor = { 0.12f, 0.14f, 0.22f, 1.0f }; // видимый фон (backgroundColor-тест)
        m_Camera.MakeMain();

        m_Texture = MakeParticleTexture();

        std::mt19937 rng(1337);
        std::uniform_real_distribution<float> ud(-1.0f, 1.0f);
        auto r01 = [&]() { return 0.5f * (ud(rng) + 1.0f); };

        m_Particles.reserve(5000);
        for (int i = 0; i < 5000; ++i) {
            Particle p;
            p.pos        = { ud(rng) * 15.0f, ud(rng) * 10.0f };
            p.velocity   = { ud(rng) * 2.0f,  ud(rng) * 2.0f };
            p.rotation   = r01() * Tau;
            p.angularVel = ud(rng) * 2.0f;
            p.color      = { r01(), r01(), r01(), 0.8f };
            p.size       = 0.1f + r01() * 0.3f;
            m_Particles.push_back(p);
        }

        // Renderer-компонент - выбирает свой sort-bucket автоматом (default
        // transparent queue 3000), Render() рисует в shared SpriteBatch ctx.
        auto* r = AddComponent<SpritesRenderer>();
        r->owner = this;

        UpdateStatusTitle();   // стартовый статус в заголовке окна
    }

    // Статус linear-пайплайна в title bar (виден всегда; on-screen text
    // потребовал бы font-ассета, которого у Sprites нет).
    void UpdateStatusTitle() {
        const bool on = Graphics::ColorPipeline::LinearEnabled();
        if (auto* app = GetScene() ? GetScene()->GetApplication() : nullptr) {
            app->GetWindowGraphicsOutput()->SetTitle(
                on ? "Fire2D - Sprites   [ Linear pipeline: ON ]   (press L to toggle)"
                   : "Fire2D - Sprites   [ Linear pipeline: OFF ]  (press L to toggle)");
        }
        FIRE2D_INFO(std::string("Linear pipeline: ") + (on ? "ON" : "OFF"));
    }

    void OnUpdate(float dt) override {
        // L - live-переключатель linear-пайплайна для сравнения ON/OFF.
        if (Input::IsKeyPressed(Input::Key::L)) {
            Graphics::ColorPipeline::SetLinearEnabled(!Graphics::ColorPipeline::LinearEnabled());
            UpdateStatusTitle();
        }

        m_Time += dt;
        m_Camera.SetRotation2D(m_Time * 0.2f);

        const Rect bounds = m_Camera.VisibleWorldBounds();
        for (auto& p : m_Particles) {
            p.pos      += p.velocity * dt;
            p.rotation += p.angularVel * dt;
            if (p.pos.x > bounds.Right())  p.velocity.x = -std::abs(p.velocity.x);
            if (p.pos.x < bounds.Left())   p.velocity.x =  std::abs(p.velocity.x);
            if (p.pos.y > bounds.Top())    p.velocity.y = -std::abs(p.velocity.y);
            if (p.pos.y < bounds.Bottom()) p.velocity.y =  std::abs(p.velocity.y);
        }
    }

private:
    Graphics::BaseCamera                   m_Camera;
    float                                m_Time = 0.0f;
};

// SpritesRenderer::Render - rendering moved here (out-of-line so SpritesScene
// is complete). Использует ctx.Sprites() - shared SpriteBatch сцены.
void SpritesRenderer::Render(Graphics::RenderContext& ctx) {
    if (!owner || owner->m_Particles.empty()) return;
    auto& batch = ctx.Sprites();
    for (const auto& p : owner->m_Particles) {
        Graphics::Sprite s;
        s.texture  = owner->m_Texture;
        s.position = Vec3{ p.pos };
        s.size     = { p.size, p.size };
        s.rotation = Math::Quat::FromAxisAngle(Math::Vec3{ 0, 0, 1 }, p.rotation);
        s.color    = p.color;
        batch.Draw(s);
    }
}

class SpritesDemo : public Application {
public:
    SpritesDemo() : Application(WindowDesc{ "Fire2D - Sprites (linear)", 1280, 720 }) {}
    void OnInit() override {
        // Фаза 4: первый адоптер linear color-пайплайна. Текстура белая
        // (sRGB-нога no-op), зато 5000 полупрозрачных спрайтов = чистый тест
        // ЛИНЕЙНОГО блендинга + present-OETF + backgroundColor-пути.
        Graphics::ColorPipeline::SetLinearEnabled(true);
        Instantiate<SpritesScene>();
    }
};

int main(int, char**) {
    SpritesDemo demo;
    demo.Run();
    return 0;
}
