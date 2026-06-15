// Демо «DVD Logo Screensaver»

#include <Fire2D/Fire2D.h>
#include <cstdint>
#include <random>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

constexpr uint8_t kGlyphD[7] = {
    0b11110,
    0b10001,
    0b10001,
    0b10001,
    0b10001,
    0b10001,
    0b11110,
};
constexpr uint8_t kGlyphV[7] = {
    0b10001,
    0b10001,
    0b10001,
    0b10001,
    0b10001,
    0b01010,
    0b00100,
};

void StampGlyph(std::vector<uint32_t>& pixels, int W, int H,
                const uint8_t glyph[7], int ox, int oy, int scale,
                uint32_t color)
{
    for (int gy = 0; gy < 7; ++gy) {
        for (int gx = 0; gx < 5; ++gx) {
            if (!(glyph[gy] & (1u << (4 - gx)))) continue;
            for (int sy = 0; sy < scale; ++sy) {
                for (int sx = 0; sx < scale; ++sx) {
                    const int px = ox + gx * scale + sx;
                    const int py = oy + gy * scale + sy;
                    if (px < 0 || px >= W || py < 0 || py >= H) continue;
                    pixels[py * W + px] = color;
                }
            }
        }
    }
}

std::shared_ptr<Graphics::Texture> MakeDvdLogoTexture() {
    constexpr int scale   = 5;
    constexpr int glyphW  = 5 * scale;
    constexpr int spacing = 4;
    constexpr int W       = 3 * glyphW + 2 * spacing;
    constexpr int H       = 7 * scale;

    std::vector<uint32_t> pixels(W * H, 0x00000000u);
    const uint32_t white = 0xFFFFFFFFu;

    StampGlyph(pixels, W, H, kGlyphD, 0 * (glyphW + spacing), 0, scale, white);
    StampGlyph(pixels, W, H, kGlyphV, 1 * (glyphW + spacing), 0, scale, white);
    StampGlyph(pixels, W, H, kGlyphD, 2 * (glyphW + spacing), 0, scale, white);

    // pixels[] заполнен top-down (StampGlyph пишет от y=0 наверху). Это и
    // есть engine convention - передаём как есть. RHI флипает под GL backend.
    Graphics::TextureOptions opts;
    opts.minFilter = RHI::TextureFilter::Nearest;
    opts.magFilter = RHI::TextureFilter::Nearest;
    return Graphics::Texture::FromPixels(
        pixels.data(), (uint32_t)W, (uint32_t)H, RHI::PixelFormat::RGBA8, opts);
}

constexpr Color kPalette[] = {
    { 1.00f, 0.20f, 0.20f, 1.0f },
    { 0.20f, 1.00f, 0.20f, 1.0f },
    { 0.30f, 0.50f, 1.00f, 1.0f },
    { 1.00f, 1.00f, 0.20f, 1.0f },
    { 1.00f, 0.40f, 1.00f, 1.0f },
    { 0.20f, 1.00f, 1.00f, 1.0f },
    { 1.00f, 0.60f, 0.10f, 1.0f },
};
constexpr int kPaletteSize = sizeof(kPalette) / sizeof(kPalette[0]);

} // namespace

// Простой dt-driven OnUpdate - Unity-style `position += velocity * dt`.
// Без interpolation, без Body2D. Тест Time::DeltaTime после refresh-anchored
// snap'а: должен быть стабильно равен 1/refreshRate на vsync, motion smooth.
class DvdLogo : public GameObject {
public:
    void OnStart() override {
        m_Camera.SetViewSize(20.0f);
        m_Camera.MakeMain();

        m_Texture = MakeDvdLogoTexture();

        m_Sprite.texture  = m_Texture;
        m_Sprite.position = { 0.0f, 0.0f, 0.0f };
        m_Sprite.size     = { 6.0f, 6.0f * 35.0f / 83.0f };
        m_Sprite.color    = kPalette[0];

        m_Velocity = { 5.0f, 4.0f };
    }

    void OnUpdate(float dt) override {
        // m_Velocity - Vec2 (intrinsic 2D); sprite.position теперь Vec3 (Phase 1).
        // Apply XY delta компонентно (z остаётся 0).
        m_Sprite.position.x += m_Velocity.x * dt;
        m_Sprite.position.y += m_Velocity.y * dt;

        const Rect bounds = m_Camera.VisibleWorldBounds();
        const Vec2 half   = m_Sprite.size * 0.5f;
        bool bounced = false;

        if (m_Sprite.position.x + half.x > bounds.Right()) {
            m_Sprite.position.x = bounds.Right() - half.x;
            m_Velocity.x = -std::fabs(m_Velocity.x);
            bounced = true;
        } else if (m_Sprite.position.x - half.x < bounds.Left()) {
            m_Sprite.position.x = bounds.Left() + half.x;
            m_Velocity.x = std::fabs(m_Velocity.x);
            bounced = true;
        }
        if (m_Sprite.position.y + half.y > bounds.Top()) {
            m_Sprite.position.y = bounds.Top() - half.y;
            m_Velocity.y = -std::fabs(m_Velocity.y);
            bounced = true;
        } else if (m_Sprite.position.y - half.y < bounds.Bottom()) {
            m_Sprite.position.y = bounds.Bottom() + half.y;
            m_Velocity.y = std::fabs(m_Velocity.y);
            bounced = true;
        }

        if (bounced) {
            std::uniform_int_distribution<int> d(0, kPaletteSize - 1);
            Color next;
            do { next = kPalette[d(m_Rng)]; } while (next == m_Sprite.color);
            m_Sprite.color = next;
        }
    }

    void OnRender() override {
        m_Batch.Begin();
        m_Batch.Draw(m_Sprite);
        m_Batch.End();
    }

private:
    Graphics::BaseCamera                   m_Camera;
    Graphics::SpriteBatch                m_Batch{ 16 };
    std::shared_ptr<Graphics::Texture>   m_Texture;
    Graphics::Sprite                     m_Sprite;
    Vec2                                 m_Velocity{ 5.0f, 4.0f };
    std::mt19937                         m_Rng{ 42 };
};

class DvdDemo : public Application {
public:
    DvdDemo() : Application(WindowDesc{ "Fire2D - DVD Logo @60Hz", 1280, 720 }) {}
    void OnPreInit(WindowDesc& desc) override {
        // VSync ON, без targetFps - production-default. Engine detect'ит
        // refresh rate монитора через GLFW и snap'ает dt к 1/refresh. На
        // 60Hz моник = 16.667ms/frame, на 144Hz = 6.94ms/frame. Vsync
        // alignment гарантирует что frames present at exact VBLANK - без
        // tearing и display-jitter'а (которые vsync=off даёт даже при
        // идеальном logic-timing).
        desc.vsync     = true;
        desc.targetFps = 0;
    }
    void OnInit() override {
        GetScene().clearColor = { 0.0f, 0.0f, 0.0f, 1.0f };
        Instantiate<DvdLogo>();
    }
};

int main(int, char**) {
    DvdDemo demo;
    demo.Run();
    return 0;
}
