// Render::ComputePresentViewport - куда present кладёт кадр фиксированного
// внутреннего разрешения (Application::SetRenderResolution): целый масштаб по
// центру с полями, Fit с сохранением пропорций, Stretch на всё окно, и
// вырожденные размеры (свёрнутое окно) -> пустой прямоугольник.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Render/RenderResolution.h>

using namespace Fire2D;
using Render::ComputePresentViewport;
using Render::PresentScaling;

namespace {
bool Eq(const RHI::Viewport& v, int x, int y, int w, int h) {
    return v.x == x && v.y == y && v.width == w && v.height == h;
}
}

void RunRenderResolutionTests() {
    Test::Suite s("RenderResolution");

    // ---------- Integer: наибольший целый масштаб, по центру ----------
    CHECK(Eq(ComputePresentViewport(240, 160, 960, 640, PresentScaling::Integer), 0, 0, 960, 640));
    // 1920x1080: min(8, 6) = 6 -> 1440x960, поля 240 по бокам и 60 сверху/снизу
    CHECK(Eq(ComputePresentViewport(240, 160, 1920, 1080, PresentScaling::Integer), 240, 60, 1440, 960));
    // Чуть меньше 3x по высоте -> 2x
    CHECK(Eq(ComputePresentViewport(240, 160, 800, 479, PresentScaling::Integer), 160, 79, 480, 320));
    // Окно меньше кадра: Integer падает в Fit, а не обрезает
    CHECK(Eq(ComputePresentViewport(240, 160, 120, 120, PresentScaling::Integer), 0, 20, 120, 80));

    // ---------- Fit: пропорции сохраняются, масштаб может быть нецелым ----------
    CHECK(Eq(ComputePresentViewport(240, 160, 1920, 1080, PresentScaling::Fit), 150, 0, 1620, 1080));
    CHECK(Eq(ComputePresentViewport(240, 160, 1000, 1000, PresentScaling::Fit), 0, 167, 1000, 666));

    // ---------- Stretch: всё окно ----------
    CHECK(Eq(ComputePresentViewport(240, 160, 1000, 300, PresentScaling::Stretch), 0, 0, 1000, 300));

    // ---------- Вырожденные размеры ----------
    CHECK(Eq(ComputePresentViewport(240, 160, 0, 0, PresentScaling::Integer), 0, 0, 0, 0));
    CHECK(Eq(ComputePresentViewport(0, 0, 640, 480, PresentScaling::Fit), 0, 0, 0, 0));

    // RenderResolution по умолчанию выключено
    CHECK(!Render::RenderResolution{}.IsFixed());
    CHECK((Render::RenderResolution{ 240, 160 }.IsFixed()));
}
