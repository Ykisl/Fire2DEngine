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
        m_Camera.backgroundColor = { 0.0f, 0.0f, 0.0f, 1.0f };  // фон экрана
        m_Camera.MakeMain();

        m_Texture = MakeDvdLogoTexture();

        m_Size = { 6.0f, 6.0f * 35.0f / 83.0f };

        // SpriteRenderer - заменяет own SpriteBatch + Sprite struct в OnRender.
        m_Sr = AddComponent<SpriteRenderer>();
        m_Sr->SetTexture(m_Texture);
        m_Sr->size    = m_Size;
        m_Sr->color   = kPalette[0];
        transform.SetPosition(Vec2{ 0.0f, 0.0f });

        m_Velocity = { 5.0f, 4.0f };
    }

    void OnUpdate(float dt) override {
        Vec3 pos = transform.position();
        pos.x += m_Velocity.x * dt;
        pos.y += m_Velocity.y * dt;

        const Rect bounds = m_Camera.VisibleWorldBounds();
        const Vec2 half   = m_Size * 0.5f;
        bool bounced = false;

        if (pos.x + half.x > bounds.Right()) {
            pos.x = bounds.Right() - half.x;
            m_Velocity.x = -std::fabs(m_Velocity.x);
            bounced = true;
        } else if (pos.x - half.x < bounds.Left()) {
            pos.x = bounds.Left() + half.x;
            m_Velocity.x = std::fabs(m_Velocity.x);
            bounced = true;
        }
        if (pos.y + half.y > bounds.Top()) {
            pos.y = bounds.Top() - half.y;
            m_Velocity.y = -std::fabs(m_Velocity.y);
            bounced = true;
        } else if (pos.y - half.y < bounds.Bottom()) {
            pos.y = bounds.Bottom() + half.y;
            m_Velocity.y = std::fabs(m_Velocity.y);
            bounced = true;
        }
        transform.SetPosition(pos);

        if (bounced) {
            std::uniform_int_distribution<int> d(0, kPaletteSize - 1);
            Color next;
            do { next = kPalette[d(m_Rng)]; } while (next == m_Sr->color);
            m_Sr->color = next;
        }
    }

private:
    Graphics::BaseCamera                   m_Camera;
    std::shared_ptr<Graphics::Texture>   m_Texture;
    SpriteRenderer*                      m_Sr = nullptr;
    Vec2                                 m_Size{ 0.0f, 0.0f };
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
        Instantiate<DvdLogo>();
    }
};

int main(int, char**) {
    DvdDemo demo;
    demo.Run();
    return 0;
}
