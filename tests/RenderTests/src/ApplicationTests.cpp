#include "TestHarness.h"

#include <Fire2D/Core/Application.h>

namespace {

class TestApp final : public Fire2D::Application {
public:
    int overlays = 0;
    int captures = 0;
    int shutdowns = 0;

    void OnPreInit(Fire2D::WindowDesc& desc) override {
        desc.visible = false;
        desc.width = desc.height = 64;
        desc.vsync = false;
        SetRenderResolution(32, 16);
    }

    void OnInit() override {
        // Завершаем второй кадр даже при регрессии в вызове оверлея.
        PostToMainThread([this] { PostToMainThread([this] { Quit(); }); });
        CaptureBackbuffer([](const auto&) { CHECK(false); }); // заменяется следующим запросом
        CaptureBackbuffer([this](const auto& pixels) {
            ++captures;
            CHECK(overlays == 1);
            CHECK(pixels.ok);
            CHECK(pixels.width == GetGraphicsOutput().Width());
            CHECK(pixels.height == GetGraphicsOutput().Height());
            CHECK(pixels.pixels.size() == pixels.width * pixels.height * 4);
            const auto view = PresentViewport();
            CHECK(view.width > 0 && view.width == 2 * view.height);
        });
    }

    void OnRender() override { ++overlays; }
    void OnShutdown() override { ++shutdowns; }
};

} // namespace

void RunApplicationTests() {
    Test::Suite s("Application: overlay, fixed resolution and one-shot capture");
    TestApp app;
    CHECK(app.Run());
    CHECK(app.overlays == 2);
    CHECK(app.captures == 1);
    CHECK(app.shutdowns == 1);
}
