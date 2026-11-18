// Debug:: overlay: всё, что нарисовано из OnUpdate, доходит до кадра.
//
// Регрессия: LineBatch сбрасывал накопленное на GPU перед КАЖДОЙ полилинией
// (DrawCircle/DrawPolyline) и при заполнении буфера. Debug-батч копится во время
// Update - до очистки кадра, - поэтому сброшенное пропадало: из двух
// окружностей кадра была видна только последняя.

#include "TestHarness.h"

#include <Fire2D/Debug/Debug.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/RHI/IRenderDevice.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/Scene.h>

#include <array>
#include <cstdlib>
#include <functional>
#include <memory>
#include <vector>

using namespace Fire2D;

namespace {

constexpr int kSize = 64;

class Drawer : public GameObject {
public:
    explicit Drawer(std::function<void()> draw) : m_Draw(std::move(draw)) {}
    void OnUpdate(float) override { m_Draw(); }
private:
    std::function<void()> m_Draw;
};

struct Frame {
    bool ok = false;
    std::vector<uint8_t> px;                       // RGBA8, top-down
    // Мир: 1 единица = 1 пиксель, (0,0) - центр кадра, Y вверх.
    std::array<int, 3> At(int wx, int wy) const {
        const int x = kSize / 2 + wx, y = kSize / 2 - wy;
        const size_t i = (size_t(y) * kSize + x) * 4;
        return { px[i], px[i + 1], px[i + 2] };
    }
};

Frame RenderOnce(RHI::IRenderDevice* device, std::function<void()> draw) {
    Frame f;
    auto rt = Graphics::RenderTexture::CreateForCamera(kSize, kSize);
    Scene scene;
    auto* cam = scene.Instantiate<GameObject>()->AddComponent<Camera>(float(kSize));
    cam->SetViewport(kSize, kSize);
    cam->MakeMain();
    scene.Instantiate<Drawer>(std::move(draw));

    scene.Update(0.016f);                          // Debug::Draw* - здесь, до очистки
    device->BindRenderTarget(rt->Handle());
    device->SetClearColor(Color{ 0, 0, 0, 1 });
    device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
    scene.Render();
    device->BindRenderTarget(nullptr);
    const Graphics::PixelReadback r = rt->ReadPixels();
    f.ok = r.ok && r.pixels.size() >= size_t(kSize) * kSize * 4;
    if (f.ok) f.px = r.pixels;
    Graphics::SetMainCamera(nullptr);
    return f;
}

bool IsColor(const std::array<int, 3>& c, int r, int g, int b) {
    return std::abs(c[0] - r) < 40 && std::abs(c[1] - g) < 40 && std::abs(c[2] - b) < 40;
}

} // namespace

void RunDebugDrawTests(RHI::IRenderDevice* device) {
    Test::Suite s("DebugDraw/Overlay");

    // Две окружности подряд: первая не должна пропасть.
    const Frame circles = RenderOnce(device, [] {
        Debug::DrawCircle({ -16.0f, 0.0f }, 6.0f, Color::Red(), 3.0f, 32);
        Debug::DrawCircle({ 16.0f, 0.0f }, 6.0f, Color::Green(), 3.0f, 32);
        Debug::DrawLine({ -4.0f, 20.0f }, { 4.0f, 20.0f }, Color::Blue(), 3.0f);
    });
    CHECK(circles.ok);
    if (circles.ok) {
        CHECK_MSG(IsColor(circles.At(-22, 0), 255, 0, 0), "first circle lost");
        CHECK(IsColor(circles.At(22, 0), 0, 255, 0));
        CHECK(IsColor(circles.At(0, 20), 0, 0, 255));
        CHECK(IsColor(circles.At(0, 0), 0, 0, 0));
    }

    // Больше линий, чем вмещает буфер батча (4096): начало кадра не теряется.
    const Frame many = RenderOnce(device, [] {
        Debug::DrawLine({ -20.0f, -20.0f }, { 20.0f, -20.0f }, Color::Red(), 3.0f);
        for (int i = 0; i < 5000; ++i)
            Debug::DrawLine({ -2.0f, 0.0f }, { 2.0f, 0.0f }, Color::White(), 3.0f);
        Debug::DrawLine({ -20.0f, 20.0f }, { 20.0f, 20.0f }, Color::Blue(), 3.0f);
    });
    CHECK(many.ok);
    if (many.ok) {
        CHECK_MSG(IsColor(many.At(0, -20), 255, 0, 0), "lines before overflow lost");
        CHECK(IsColor(many.At(0, 20), 0, 0, 255));
        CHECK(IsColor(many.At(0, 0), 255, 255, 255));
    }
}
