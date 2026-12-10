// Frustum culling на реальном GL: главный инвариант - отсечение не меняет
// картинку. Сцена из всех встроенных рендереров (спрайты с 2D/3D/legacy-
// поворотом, линии с miter-углами, фигуры вне центра объекта, меши, текст,
// тайлмап) разбросана шире кадра, часть объектов пересекает его край. Для
// каждой камеры (ortho, повёрнутая ortho, perspective под углом) кадр с
// отсечением и без него должен совпасть байт в байт, а отсечённых - больше нуля.

#include "TestHarness.h"

#include <Fire2D/Core/AssetManager.h>
#include <Fire2D/Graphics/BuiltinShaders.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/Material.h>
#include <Fire2D/Graphics/Primitives.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Graphics/Text/Font.h>
#include <Fire2D/Graphics/Texture.h>
#include <Fire2D/IO/Font/FontSerialization.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/RHI/IRenderDevice.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/Light.h>
#include <Fire2D/Scene/LineRenderer.h>
#include <Fire2D/Scene/MeshRenderer.h>
#include <Fire2D/Scene/Scene.h>
#include <Fire2D/Scene/ShapeRenderer.h>
#include <Fire2D/Scene/SpriteRenderer.h>
#include <Fire2D/Scene/TextRenderer.h>
#include <Fire2D/Tilemap/Tilemap.h>
#include <Fire2D/Tilemap/Tileset.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

// Шрифт из файла .fnt мимо кэша AssetManager (свой объект на каждый вызов).
[[maybe_unused]] std::shared_ptr<Graphics::Font> FontFromFile(const std::string& path) {
    std::vector<uint8_t> bytes;
    IO::FontData         data;
    if (!AssetManager::ReadAssetBytes(path, bytes) || !IO::ReadFontData(std::move(bytes), data)) return nullptr;
    return Graphics::Font::Create(data);
}

constexpr int kW = 128, kH = 96;

// Объекты сеткой 7x5 с шагом 9 (x в [-27, 27], y в [-18, 18]) - шире кадра
// ortho-камеры (24 по высоте: x в [-16, 16], y в [-12, 12]).
void Populate(Scene& scene, std::shared_ptr<Graphics::Font> font) {
    auto white = Graphics::Texture::White();
    auto lit   = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::SimpleLit());
    lit->SetColor("_Tint", Color{ 0.8f, 0.6f, 0.3f, 1.0f });
    Light::CreateDirectional(scene, Quat::Euler(-50, -30, 0), Color::White(), 1.0f);

    int i = 0;
    for (int gy = -2; gy <= 2; ++gy) {
        for (int gx = -3; gx <= 3; ++gx, ++i) {
            auto* go = scene.Instantiate<GameObject>();
            // Сдвиг на 0.37 * i: края объектов ложатся на границу кадра по-разному.
            go->transform.SetPosition(Vec3{ gx * 9.0f + 0.37f * float(i % 5), gy * 9.0f - 0.23f * float(i % 4), 0.0f });
            const Color c{ 0.3f + 0.1f * float(i % 7), 0.9f - 0.1f * float(i % 5), 0.5f, 1.0f };
            switch (i % 6) {
                case 0: {
                    auto* sr = go->AddComponent<SpriteRenderer>();
                    sr->SetTexture(white); sr->color = c; sr->size = { 7.0f, 3.0f }; sr->sprite->pivot = { 0.1f, 0.8f };
                    go->transform.SetRotation2D(0.37f * float(i));
                    break;
                }
                case 1: {
                    auto* sr = go->AddComponent<SpriteRenderer>();
                    sr->SetTexture(white); sr->color = c; sr->size = { 6.0f, 4.0f };
                    go->transform.SetRotation(Quat::Euler(20.0f, 35.0f + float(i), 10.0f));
                    if (i % 4 == 1) sr->perspectiveStrength = 0.3f;     // legacy fake-perspective
                    break;
                }
                case 2: {
                    auto* lr = go->AddComponent<LineRenderer>();
                    const Vec2 p = go->transform.position();
                    lr->SetPoints({ { p.x - 4, p.y - 3 }, { p.x + 4, p.y - 2.5f }, { p.x - 3.5f, p.y + 3 } });
                    lr->thickness = 0.6f; lr->color = c; lr->miterLimit = 6.0f;   // острые miter-шипы
                    break;
                }
                case 3: {
                    auto* sh = go->AddComponent<ShapeRenderer>();
                    Graphics::Stroke st; st.thickness = 0.5f; st.color = c;
                    sh->AddCircle({ 3.0f, -3.0f }, 1.5f, 32, st);
                    sh->AddCatmullRom({ { -3, 0 }, { -1, 3 }, { 1, -3 }, { 3, 0 } }, false, 16, st);
                    go->transform.SetRotation2D(0.9f * float(i));
                    break;
                }
                case 4: {
                    auto* mr = go->AddComponent<MeshRenderer>();
                    mr->mesh = Graphics::Primitives::LitCube({ 2.5f, 1.5f, 2.0f });
                    mr->material = lit;
                    go->transform.SetRotation(Quat::Euler(30.0f + float(i), 45.0f, 0.0f));
                    break;
                }
                default: {
                    if (!font) break;
                    auto* t = go->AddComponent<TextRenderer>();
                    t->font = font; t->text = "AB.AB"; t->fontSize = 4.0f; t->color = c;
                    go->transform.SetRotation2D(0.5f * float(i));
                    break;
                }
            }
        }
    }

    // Miter-угол 40° за правым краем кадра (x = 16): точки и полутолщина целиком
    // снаружи (x >= 16.2), а шип длиной 1/sin(20°) ~= 2.9 заходит в кадр на ~7 px
    // и шириной ~5 px (острее - шип тоньше пикселя и не растеризуется).
    auto* spike = scene.Instantiate<GameObject>()->AddComponent<LineRenderer>();
    spike->SetPoints({ { 26.6f, 3.42f }, { 17.2f, 0.0f }, { 26.6f, -3.42f } });
    spike->thickness = 2.0f; spike->miterLimit = 6.0f; spike->color = Color::White();

    // Тайлмап: полоса тайлов поперёк нижнего края кадра.
    auto ts = std::make_shared<Tileset>();
    ts->atlas = white;
    ts->tileSize = 1.0f;
    TileDef def; def.uvRect = { 0, 0, 1, 1 }; def.solid = true;
    ts->Define(1, def);
    auto* map = scene.Instantiate<Tilemap>(ts);
    for (int x = -40; x < 40; ++x) map->SetTile(x, -14 + (x & 3), 1);
}

struct Frame {
    std::vector<uint8_t> px;
    RenderStats          stats;
};

Frame Draw(RHI::IRenderDevice* device, Scene& scene, Graphics::RenderTexture& rt, bool culling) {
    Graphics::MainCamera()->frustumCulling = culling;
    device->BindRenderTarget(rt.Handle());
    device->SetClearColor(Color{ 0, 0, 0, 1 });
    device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
    scene.Render();
    device->BindRenderTarget(nullptr);
    Frame f;
    f.stats = scene.LastRenderStats();
    const Graphics::PixelReadback r = rt.ReadPixels();
    if (r.ok) f.px = r.pixels;
    return f;
}

int LitPixels(const std::vector<uint8_t>& px) {
    int n = 0;
    for (size_t i = 0; i + 3 < px.size(); i += 4) n += (px[i] | px[i + 1] | px[i + 2]) != 0;
    return n;
}

} // namespace

void RunCullingTests(RHI::IRenderDevice* device) {
    Test::Suite s("FrustumCulling");

    std::shared_ptr<Graphics::Font> font;
#if defined(FIRE2D_TEST_FONT_OUT)
    font = FontFromFile(std::string(FIRE2D_TEST_FONT_OUT) + "/MiniColor.fnt");   // не пиксельный
    CHECK(font != nullptr && !font->IsPixel());
#endif

    auto rt = Graphics::RenderTexture::CreateForCamera(kW, kH);
    CHECK(rt != nullptr);
    if (!rt) return;

    Scene scene;
    auto* cam = scene.Instantiate<GameObject>()->AddComponent<Camera>(24.0f);
    cam->SetViewport(kW, kH);
    cam->MakeMain();
    Populate(scene, font);
    scene.Update(0.016f);

    auto check = [&](const char* what) {
        const Frame on  = Draw(device, scene, *rt, true);
        const Frame off = Draw(device, scene, *rt, false);
        CHECK_MSG(!on.px.empty() && on.px.size() == off.px.size(), what);
        CHECK_MSG(on.px == off.px, what);
        CHECK_MSG(on.stats.frustumCulled > 0 && on.stats.rendered > 0, what);
        CHECK_MSG(off.stats.frustumCulled == 0, what);
        CHECK_MSG(LitPixels(on.px) > kW * kH / 10, what);           // кадр не пустой
    };

    check("ortho: culling keeps the frame byte-identical");

    cam->SetPosition(Vec2{ 3.0f, -2.0f });
    cam->SetRotation2D(0.5f);
    check("rotated ortho: culling keeps the frame byte-identical");

    cam->SetRotation2D(0.0f);
    cam->SetPerspective(60.0f, 0.5f, 200.0f);
    cam->SetPosition(Vec3{ 4.0f, -22.0f, 26.0f }).LookAt({ -2.0f, 3.0f, 0.0f });
    check("tilted perspective: culling keeps the frame byte-identical");

    Graphics::SetMainCamera(nullptr);
}
