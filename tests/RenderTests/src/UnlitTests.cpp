// Встроенный Unlit на живом устройстве (GL + D3D12): VertexLit-квад с текстурой
// 2x1 (слева чёрный, справа белый с alpha 0) и жёлтым цветом вершин.
//   - UV и цвет вершин на месте (раскладка VertexLit: normal не съедает смещения);
//   - MeshRenderer-путь (u_Model) и DrawMeshInstanced (INSTANCING_ON) - одинаково;
//   - ALPHA_TEST вырезает прозрачную половину.

#include "TestHarness.h"

#include <Fire2D/Graphics/BaseCamera.h>
#include <Fire2D/Graphics/BuiltinShaders.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/Mesh.h>
#include <Fire2D/Graphics/Primitives.h>
#include <Fire2D/Graphics/Texture.h>
#include <Fire2D/Math/Mat4.h>
#include <Fire2D/RHI/IRenderDevice.h>

#include <array>
#include <cstdint>
#include <cstdlib>
#include <memory>

using namespace Fire2D;
using namespace Fire2D::Graphics;

namespace {

constexpr int kSize = 32;

std::array<int, 3> At(RHI::IRenderDevice* device, int x, int y) {
    uint8_t p[4] = { 0, 0, 0, 0 };
    device->ReadPixelsRGBA8(x, y, 1, 1, p);
    return { p[0], p[1], p[2] };
}

bool Near(const std::array<int, 3>& a, int r, int g, int b) {
    return std::abs(a[0] - r) <= 2 && std::abs(a[1] - g) <= 2 && std::abs(a[2] - b) <= 2;
}

} // namespace

void RunUnlitTests(RHI::IRenderDevice* device) {
    Test::Suite suite("Unlit");
    if (!device) return;

    RHI::RenderTargetDesc rtd;
    rtd.width = kSize; rtd.height = kSize;
    rtd.colorFormat = RHI::PixelFormat::RGBA8;
    rtd.hasDepth    = true;
    auto rt = device->CreateRenderTarget(rtd);
    CHECK(rt != nullptr);
    if (!rt) return;

    BaseCamera cam(2.0f);   // ortho: мир [-1, 1], смотрит вдоль -Z
    cam.SetViewport(kSize, kSize);
    cam.MakeMain();

    const uint8_t px[8] = { 0, 0, 0, 255,   255, 255, 255, 0 };   // слева чёрный, справа белый прозрачный
    TextureOptions to;
    to.minFilter = to.magFilter = RHI::TextureFilter::Nearest;
    auto tex  = Texture::FromPixels(px, 2, 1, RHI::PixelFormat::RGBA8, to);
    auto quad = Primitives::LitQuad({ 2.0f, 2.0f }, Color{ 1.0f, 1.0f, 0.0f, 1.0f });   // весь кадр
    auto mat  = std::make_shared<Material>(BuiltinShaders::Unlit());
    CHECK(tex && quad && mat->GetShader());
    if (!tex || !quad || !mat->GetShader()) return;
    mat->SetTexture("_MainTex", tex, 0);

    auto clear = [&] {
        device->BindRenderTarget(rt.get());
        device->SetClearColor(Color{ 0.0f, 0.0f, 1.0f, 1.0f });
        device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
    };
    const int left = kSize / 4, right = kSize * 3 / 4, mid = kSize / 2;

    // MeshRenderer-путь: u_Model.
    clear();
    SetModelMatrix(Math::Mat4::Identity());
    quad->Draw(*mat);
    const auto l1 = At(device, left, mid), r1 = At(device, right, mid);
    CHECK_MSG(Near(l1, 0, 0, 0), "left half: black texel * yellow");
    CHECK_MSG(Near(r1, 255, 255, 0), "right half: white texel * yellow vertex color (UV + color offsets)");

    // Instancing: тот же материал, вариант INSTANCING_ON включает DrawMeshInstanced.
    clear();
    const Math::Mat4 one[1] = { Math::Mat4::Identity() };
    DrawMeshInstanced(*quad, *mat, one);
    CHECK_MSG(At(device, left, mid) == l1 && At(device, right, mid) == r1,
              "DrawMeshInstanced draws the same as the MeshRenderer path");

    // ALPHA_TEST: прозрачная правая половина вырезана - виден фон.
    mat->EnableKeyword("ALPHA_TEST");
    clear();
    quad->Draw(*mat);
    CHECK_MSG(Near(At(device, right, mid), 0, 0, 255), "ALPHA_TEST cuts the transparent half");
    CHECK_MSG(Near(At(device, left, mid), 0, 0, 0), "ALPHA_TEST keeps the opaque half");

    device->BindRenderTarget(nullptr);
    SetMainCamera(nullptr);
}
