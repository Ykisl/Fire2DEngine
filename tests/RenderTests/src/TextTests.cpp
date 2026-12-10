// Шрифты и текст на реальном GL: рантайм Font (.fnt v3 - пиксельный/цветной/
// BMFont), вёрстка UI::LayoutText (кернинг, выравнивание, привязка к пиксельной
// сетке), мировой TextRenderer (пиксельный шрифт чёткий при дробной позиции и
// не "плывёт" при движении; SDF рисуется, поворачивается и встаёт в painter-
// порядок между спрайтами), UI Text на Canvas с дробным масштабом и шрифты с
// глифами из атласов спрайтов (через AssetManager: та же текстура, что у
// спрайтов; гибрид - свой атлас + два атласа в одной строке).
//
// UI Canvas: painter-порядок картинок и SDF-текста при смене шрифта.
//
// Фикстуры - tests/EngineTests/fonts, кукаются настоящим Fire2DFontc
// (FIRE2D_TEST_FONT_OUT). MiniMono: клетка 4x5, 'A' 3x5 (".#." "#.#" "###"
// "#.#" "#.#"), advance 4, kern "AB" -1, baseline 5, строка 6.

#include "TestHarness.h"

#include <Fire2D/Core/AssetManager.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Graphics/Text/Font.h>
#include <Fire2D/IO/Font/FontSerialization.h>
#include <Fire2D/Graphics/Texture.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/RHI/IRenderDevice.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/Scene.h>
#include <Fire2D/Scene/SpriteRenderer.h>
#include <Fire2D/Scene/TextRenderer.h>
#include <Fire2D/UI/Canvas.h>
#include <Fire2D/UI/Image.h>
#include <Fire2D/UI/RectTransform.h>
#include <Fire2D/UI/Text.h>
#include <Fire2D/UI/Text/RichText.h>
#include <Fire2D/UI/Text/TextLayout.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::UI;

namespace {

// Шрифт из файла .fnt мимо кэша AssetManager (свой объект на каждый вызов).
[[maybe_unused]] std::shared_ptr<Graphics::Font> FontFromFile(const std::string& path) {
    std::vector<uint8_t> bytes;
    IO::FontData         data;
    if (!AssetManager::ReadAssetBytes(path, bytes) || !IO::ReadFontData(std::move(bytes), data)) return nullptr;
    return Graphics::Font::Create(data);
}

constexpr int kSize = 64;

// 'A' MiniMono сверху вниз.
const char* const kGlyphA[5] = { ".#.", "#.#", "###", "#.#", "#.#" };

struct Image {
    bool ok = false;
    int  w = 0, h = 0;
    std::vector<uint8_t> px;                       // RGBA8, top-down
    int C(int x, int y, int c = 0) const { return px[(size_t(y) * w + x) * 4 + c]; }
};

struct Box {
    int x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1;
    bool Any() const { return x1 >= 0; }
    int  W()   const { return x1 - x0 + 1; }
    int  H()   const { return y1 - y0 + 1; }
};

// Рамка пикселей с каналом c > threshold.
Box LitBox(const Image& im, int threshold = 128, int c = 0) {
    Box b;
    for (int y = 0; y < im.h; ++y)
        for (int x = 0; x < im.w; ++x)
            if (im.C(x, y, c) > threshold) {
                b.x0 = std::min(b.x0, x); b.x1 = std::max(b.x1, x);
                b.y0 = std::min(b.y0, y); b.y1 = std::max(b.y1, y);
            }
    return b;
}

// Все пиксели - ровно 0 или 255 (нет смешанных: чёткий пиксель-арт).
bool AllCrisp(const Image& im) {
    for (int y = 0; y < im.h; ++y)
        for (int x = 0; x < im.w; ++x)
            if (const int v = im.C(x, y); v != 0 && v != 255) return false;
    return true;
}

// 'A' нарисована ровно с масштабом k: рамка k*3 x k*5, каждый texel - k x k.
bool MatchesA(const Image& im, int k) {
    const Box b = LitBox(im);
    if (!b.Any() || b.W() != 3 * k || b.H() != 5 * k) return false;
    for (int y = 0; y < b.H(); ++y)
        for (int x = 0; x < b.W(); ++x) {
            const bool on = kGlyphA[y / k][x / k] == '#';
            if ((im.C(b.x0 + x, b.y0 + y) == 255) != on) return false;
        }
    return true;
}

struct Rig {
    RHI::IRenderDevice*                      device = nullptr;
    std::shared_ptr<Graphics::RenderTexture> rt;
    Scene                                    scene;
    Camera*                                  cam = nullptr;

    // Ортокамера: kSize мировых единиц на kSize пикселей - 1 единица = 1 пиксель.
    explicit Rig(RHI::IRenderDevice* d) : device(d) {
        rt  = Graphics::RenderTexture::CreateForCamera(kSize, kSize);
        cam = scene.Instantiate<GameObject>()->AddComponent<Camera>(float(kSize));
        cam->SetViewport(kSize, kSize);
        cam->MakeMain();
    }
    ~Rig() {
        if (device) device->BindRenderTarget(nullptr);
        Graphics::SetMainCamera(nullptr);
    }
    Image Render() {
        scene.Update(0.016f);
        device->BindRenderTarget(rt->Handle());
        device->SetClearColor(Color{ 0, 0, 0, 1 });
        device->Clear(RHI::ClearFlag_Color | RHI::ClearFlag_Depth);
        scene.Render();
        device->BindRenderTarget(nullptr);
        Image im;
        const Graphics::PixelReadback r = rt->ReadPixels();
        im.ok = r.ok && r.pixels.size() >= size_t(kSize) * kSize * 4;
        if (im.ok) { im.w = kSize; im.h = kSize; im.px = r.pixels; }
        return im;
    }
    TextRenderer* AddText(std::shared_ptr<Graphics::Font> font, const std::string& text, float fontSize,
                          Math::Vec3 pos = { 0, 0, 0 }) {
        auto* go = scene.Instantiate<GameObject>();
        go->transform.SetPosition(pos);
        auto* t = go->AddComponent<TextRenderer>();
        t->font = std::move(font); t->text = text; t->fontSize = fontSize;
        return t;
    }
};

struct Laid {
    std::vector<UI::GlyphQuad> q;
    UI::TextLayoutResult       r;
};

Laid Layout(const Graphics::Font& f, const std::string& text, UI::TextLayoutSettings s, bool rich = false) {
    std::vector<UI::StyledLine> lines;
    UI::ParseStyledText(text, Color::White(), s.fontSize, rich, lines);
    Laid l;
    l.r = UI::LayoutText(f, lines, s, l.q);
    return l;
}

bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }

// v на сетке origin + n*u.
bool OnGrid(float v, float origin, float u) {
    const float n = (v - origin) / u;
    return std::fabs(n - std::round(n)) < 1e-3f;
}

void RunFontRuntime(const std::string& dir) {
    Test::Suite s("Text/FontRuntime");
    auto mono = FontFromFile(dir + "/MiniMono.fnt");
    CHECK(mono != nullptr);
    if (mono) {
        CHECK(mono->Type() == Graphics::FontType::Bitmap && mono->IsPixel() && !mono->IsColored());
        CHECK(mono->AtlasCount() == 0 && mono->PageCount() == 1 && mono->PageTexture(0) != nullptr);
        CHECK(mono->BaseSize() == 5.0f);
        CHECK(mono->LineHeight() == 6.0f);
        CHECK(mono->Kerning('A', 'B') == -1.0f);
        CHECK(mono->Kerning('B', 'A') == 0.0f);
        CHECK(mono->Kerning('a', 'b') == -1.0f);                  // кернинг алиасов case_fallback
        CHECK(mono->GetGlyph('Z') == nullptr);
        const auto* A = mono->GetGlyph('A');
        const auto* a = mono->GetGlyph('a');
        CHECK(A && a && A->u0 == a->u0 && A->v0 == a->v0);       // строчная = прописная
    }
    auto color = FontFromFile(dir + "/MiniColor.fnt");
    CHECK(color != nullptr);
    if (color) CHECK(color->Type() == Graphics::FontType::Bitmap && color->IsColored() && !color->IsPixel());
    auto bm = FontFromFile(dir + "/MiniBm.fnt");
    CHECK(bm != nullptr);
    if (bm) {
        CHECK(bm->IsPixel());
        CHECK(bm->BaseSize() == 8.0f && bm->Ascent() == 7.0f);
        CHECK(bm->Kerning('A', 'A') == -1.0f);
    }
}

void RunLayout(const std::string& dir) {
    Test::Suite s("Text/Layout");
    auto font = FontFromFile(dir + "/MiniMono.fnt");
    CHECK(font != nullptr);
    if (!font) return;
    const Graphics::Font& f = *font;

    UI::TextLayoutSettings ls;
    ls.fontSize = 5.0f;                                       // 1 единица на пиксель шрифта

    // ---------- базовая раскладка + кернинг ----------
    {
        const Laid l = Layout(f, "AB", ls);
        CHECK(l.q.size() == 2);
        CHECK(l.r.scale == 1.0f && !l.r.snapped);
        if (l.q.size() == 2) {
            CHECK(Near(l.q[0].rect.x, 0) && Near(l.q[0].rect.y, -5) && Near(l.q[0].rect.width, 3) && Near(l.q[0].rect.height, 5));
            CHECK(Near(l.q[1].rect.x, 3));                    // advance 4 + kern -1
        }
        CHECK(Near(l.r.bounds.x, 0) && Near(l.r.bounds.width, 7) && Near(l.r.bounds.y, -5) && Near(l.r.bounds.height, 5));
    }
    {
        UI::TextLayoutSettings big = ls; big.fontSize = 10.0f;   // кернинг масштабируется
        const Laid l = Layout(f, "AB", big);
        CHECK(l.q.size() == 2 && Near(l.q[1].rect.x, 6));
    }
    {
        const Laid l = Layout(f, "ab", ls);                   // case_fallback + кернинг алиасов
        CHECK(l.q.size() == 2 && Near(l.q[1].rect.x, 3));
    }
    {
        const Laid l = Layout(f, "AZB", ls);                  // нет глифа: пропуск, кернинг рвётся
        CHECK(l.q.size() == 2 && Near(l.q[1].rect.x, 4));
    }
    {
        const Laid l = Layout(f, "A\nA", ls);                 // строка = LineHeight
        CHECK(l.q.size() == 2 && Near(l.q[1].rect.y, l.q[0].rect.y - 6));
    }
    {
        const Laid l = Layout(f, "<b>A</b>B", ls, true);      // растровый bold: +1 texel
        CHECK(l.q.size() == 3);
        if (l.q.size() == 3) {
            CHECK(Near(l.q[1].rect.x, 1) && l.q[1].bold);
            CHECK(Near(l.q[2].rect.x, 4));                    // 4 + 1 (bold) - 1 (kern)
        }
    }

    // ---------- выравнивание ----------
    {
        UI::TextLayoutSettings c = ls;
        c.box = { 0, 0, 100, 60 }; c.alignH = TextAlign::Center; c.alignV = VertAlign::Middle;
        const Laid l = Layout(f, "AB", c);
        CHECK(l.q.size() == 2 && Near(l.q[0].rect.x, 46.5f) && Near(l.q[0].rect.y, 27.5f));   // блок 5 по центру 60
        c.alignH = TextAlign::Right; c.alignV = VertAlign::Bottom;
        const Laid r = Layout(f, "AB", c);
        CHECK(r.q.size() == 2 && Near(r.q[0].rect.x, 93) && Near(r.q[0].rect.y, 0));
    }

    // ---------- привязка к пиксельной сетке ----------
    {
        UI::TextLayoutSettings p = ls; p.unitsPerPixel = 1.0f;
        p.fontSize = 12.0f; CHECK(Layout(f, "A", p).r.scale == 2.0f);   // 2.4 -> 2
        p.fontSize = 13.0f; CHECK(Layout(f, "A", p).r.scale == 3.0f);   // 2.6 -> 3
        p.fontSize = 2.0f;  CHECK(Layout(f, "A", p).r.scale == 1.0f);   // < 1 px -> 1 (не пропадает)
        p.unitsPerPixel = 0.4f;                                          // 2.5 px на единицу
        p.fontSize = 7.0f;  CHECK(Near(Layout(f, "A", p).r.scale, 1.6f)); // 1.4/0.4 = 3.5 -> 4 px
        CHECK(Layout(f, "A", p).r.snapped);
    }
    {
        UI::TextLayoutSettings p = ls;
        p.fontSize = 6.3f; p.box = { 0.37f, 0.81f, 20.0f, 9.0f };
        p.alignH = TextAlign::Center; p.alignV = VertAlign::Middle;
        p.unitsPerPixel = 0.4f; p.pixelOrigin = { 0.1f, -0.3f };
        const Laid l = Layout(f, "AB.A\nBA", p);
        bool grid = !l.q.empty();
        for (const auto& q : l.q)
            grid = grid && OnGrid(q.rect.x, 0.1f, 0.4f) && OnGrid(q.rect.y, -0.3f, 0.4f)
                        && OnGrid(q.rect.width, 0, 0.4f) && OnGrid(q.rect.height, 0, 0.4f);
        CHECK_MSG(grid, "pixel font: every glyph quad lies on the output pixel grid");

        p.unitsPerPixel = 0.0f;                               // контроль: без привязки - мимо сетки
        const Laid free = Layout(f, "AB.A\nBA", p);
        bool anyOff = false;
        for (const auto& q : free.q)
            anyOff = anyOff || !OnGrid(q.rect.x, 0.1f, 0.4f) || !OnGrid(q.rect.width, 0, 0.4f);
        CHECK_MSG(anyOff, "control: without snapping the quads are off-grid (test discriminates)");
    }
    {
        auto color = FontFromFile(dir + "/MiniColor.fnt");   // не pixel - не привязывается
        if (color) {
            UI::TextLayoutSettings p = ls; p.unitsPerPixel = 1.0f; p.fontSize = 12.0f;
            const Laid l = Layout(*color, "A", p);
            CHECK(Near(l.r.scale, 2.4f) && !l.r.snapped);
        }
    }
}

void RunWorldPixelText(RHI::IRenderDevice* device, const std::string& dir) {
    Test::Suite s("Text/WorldPixel");
    auto font = FontFromFile(dir + "/MiniMono.fnt");
    CHECK(font != nullptr);
    if (!font) return;

    // ---------- дробная позиция + дробный размер: чётко, масштаб 2 ----------
    {
        Rig rig(device);
        auto* t = rig.AddText(font, "A", 11.5f, { 0.37f, -0.21f, 0.0f });   // 2.3 px/texel -> 2
        const Image im = rig.Render();
        CHECK(im.ok);
        if (im.ok) {
            CHECK_MSG(AllCrisp(im), "pixel text: only fully on/off pixels (Nearest + grid)");
            CHECK_MSG(MatchesA(im, 2), "pixel text: 'A' drawn as exact 2x2 texels");
        }
        // Движение по долям пикселя: форма та же на каждом кадре (не "плывёт").
        int stable = 0;
        for (int i = 1; i <= 8; ++i) {
            t->gameObject->transform.SetPosition(Math::Vec2{ 0.37f + 0.13f * float(i), -0.21f + 0.07f * float(i) });
            const Image m = rig.Render();
            if (m.ok && AllCrisp(m) && MatchesA(m, 2)) ++stable;
        }
        CHECK_MSG(stable == 8, "pixel text: shape stable while moving by sub-pixel steps");

        // Контроль: без привязки дробный масштаб ломает форму.
        t->pixelSnap = false;
        t->gameObject->transform.SetPosition(Math::Vec2{ 0.37f, -0.21f });
        const Image free = rig.Render();
        CHECK_MSG(free.ok && !MatchesA(free, 2), "control: pixelSnap off -> 2.3x scale is not an exact 2x glyph");
    }

    // ---------- масштаб объекта учитывается ----------
    {
        Rig rig(device);
        auto* t = rig.AddText(font, "A", 5.0f, { -0.4f, 0.6f, 0.0f });
        t->gameObject->transform.localScale = { 3.0f, 3.0f, 1.0f };
        const Image im = rig.Render();
        CHECK(im.ok && AllCrisp(im) && MatchesA(im, 3));
    }

    // ---------- цвет текста тонирует одноцветный (R8) шрифт ----------
    {
        Rig rig(device);
        auto* t = rig.AddText(font, "A", 10.0f);
        t->color = Color{ 1, 0, 0, 1 };
        const Image im = rig.Render();
        const Box b = LitBox(im, 128, 0);
        CHECK(im.ok && b.Any());
        if (b.Any()) {
            const int x = b.x0 + 2, y = b.y0 + 5;              // середина перекладины "###" (масштаб 2)
            CHECK(im.C(x, y, 0) == 255 && im.C(x, y, 1) == 0 && im.C(x, y, 2) == 0);
        }
    }

    // ---------- поворот: растровый текст поворачивается целиком ----------
    {
        Rig rig(device);
        auto* t = rig.AddText(font, "AAAA", 10.0f);
        const Box flat = LitBox(rig.Render());
        t->gameObject->transform.SetRotation2D(1.5707963f);
        const Box turned = LitBox(rig.Render());
        CHECK(flat.Any() && turned.Any());
        CHECK_MSG(flat.W() > flat.H() && turned.H() > turned.W(), "raster text follows the object's rotation");
    }

    // ---------- WorldBounds ----------
    // Пиксельный шрифт с привязкой: масштаб выбирает камера - границ нет (не
    // отсекается). Без привязки - рамка глифов, которая покрывает ВСЕ закрашенные
    // пиксели (иначе отсечение у края кадра срезало бы видимый текст) и почти не
    // шире их. Пиксель (px, py) кадра Rig - мир [px-32, px-31] x [31-py, 32-py].
    {
        Rig rig(device);
        auto* t = rig.AddText(font, "AB", 5.0f, { 10.0f, 0.0f, 0.0f });
        t->gameObject->transform.localScale = { 2.0f, 2.0f, 1.0f };
        CHECK_MSG(!t->WorldBounds(), "snapped pixel text has no camera-free bounds");

        t->pixelSnap = false;
        auto covers = [&](const char* what) {
            const std::optional<Math::Bounds> wb = t->WorldBounds();
            const Box lit = LitBox(rig.Render());
            CHECK_MSG(wb && lit.Any(), what);
            if (!wb || !lit.Any()) return;
            const float x0 = float(lit.x0 - 32), x1 = float(lit.x1 + 1 - 32);
            const float y0 = float(31 - lit.y1), y1 = float(32 - lit.y0);
            const Math::Vec3 mn = wb->Min(), mx = wb->Max();
            CHECK_MSG(mn.x <= x0 + 0.01f && mx.x >= x1 - 0.01f && mn.y <= y0 + 0.01f && mx.y >= y1 - 0.01f, what);
            CHECK_MSG(mx.x - mn.x <= float(lit.W()) + 2.0f && mx.y - mn.y <= float(lit.H()) + 2.0f, what);
        };
        covers("text bounds cover the drawn glyphs");
        t->gameObject->transform.SetRotation2D(1.5707963f);
        covers("rotated text bounds cover the drawn glyphs");
    }
}

void RunCanvasPixelText(RHI::IRenderDevice* device, const std::string& dir) {
    Test::Suite s("Text/CanvasPixel");
    auto font = FontFromFile(dir + "/MiniMono.fnt");
    CHECK(font != nullptr);
    if (!font) return;

    Rig rig(device);
    auto* canvas = rig.scene.Instantiate<Canvas>();
    canvas->uiScaleMode = UiScaleMode::ConstantPixelSize;
    canvas->scaleFactor = 1.37f;                              // дробный масштаб UI

    auto* go = rig.scene.Instantiate<GameObject>();
    go->SetParent(canvas);
    auto* rt = go->AddComponent<RectTransform>();
    rt->anchorMin = rt->anchorMax = { 0.5f, 0.5f };
    rt->pivot     = { 0.5f, 0.5f };
    rt->sizeDelta = { 30.0f, 20.0f };
    rt->anchoredPosition = { 0.31f, -0.17f };
    auto* text = go->AddComponent<Text>();
    text->font   = font;
    text->text   = "A";
    text->fontSize = 10.0f;                                   // 2 canvas-ед. на texel = 2.74 px -> 3
    text->alignH = TextAlign::Center;
    text->alignV = VertAlign::Middle;

    const Image im = rig.Render();
    CHECK(im.ok);
    if (im.ok) {
        CHECK_MSG(AllCrisp(im), "UI pixel text under a 1.37 canvas scale: no blended pixels");
        CHECK_MSG(MatchesA(im, 3), "UI pixel text: 'A' drawn as exact 3x3 texels");
    }

    text->pixelSnap = false;                                  // контроль
    const Image free = rig.Render();
    CHECK_MSG(free.ok && !MatchesA(free, 3), "control: pixelSnap off -> 2.74x is not an exact 3x glyph");
}

#if defined(FIRE2D_TEST_SPRITE_FONT)
// Рамка пикселей не цвета фона (чёрный): цветные глифы по RGB.
Box LitBoxRgb(const Image& im) {
    Box b;
    for (int y = 0; y < im.h; ++y)
        for (int x = 0; x < im.w; ++x)
            if (im.C(x, y, 0) | im.C(x, y, 1) | im.C(x, y, 2)) {
                b.x0 = std::min(b.x0, x); b.x1 = std::max(b.x1, x);
                b.y0 = std::min(b.y0, y); b.y1 = std::max(b.y1, y);
            }
    return b;
}

// Каждый пиксель - фон или ровно один из цветов палитры (нет смешанных).
bool OnlyColors(const Image& im, std::initializer_list<std::array<int, 3>> colors) {
    for (int y = 0; y < im.h; ++y)
        for (int x = 0; x < im.w; ++x) {
            const std::array<int, 3> c{ im.C(x, y, 0), im.C(x, y, 1), im.C(x, y, 2) };
            if (c == std::array<int, 3>{ 0, 0, 0 }) continue;
            bool ok = false;
            for (const auto& k : colors) ok = ok || c == k;
            if (!ok) return false;
        }
    return true;
}

// Цвет пикселя в центре единственного глифа.
std::array<int, 3> CenterColor(const Image& im, Box& b) {
    b = LitBoxRgb(im);
    if (!b.Any()) return { -1, -1, -1 };
    const int x = (b.x0 + b.x1) / 2, y = (b.y0 + b.y1) / 2;
    return { im.C(x, y, 0), im.C(x, y, 1), im.C(x, y, 2) };
}

void RunAtlasFonts(RHI::IRenderDevice* device, const std::string& dir) {
    Test::Suite s("Text/AtlasFont");
    AssetManager* prev = Assets::Current();

    // ---------- только атлас спрайтов: своей страницы нет ----------
    {
        AssetManager am;
        Assets::SetCurrent(&am);
        IO::IMount* mount = Assets::MountDirectory(dir, /*front*/ true);
        auto font  = Assets::LoadFont("fres://MiniSprite");
        auto atlas = Assets::LoadSpriteAtlas("fres://MiniSprites");
        CHECK(font != nullptr && atlas != nullptr);
        if (font && atlas) {
            CHECK(font->Type() == Graphics::FontType::Bitmap && font->IsPixel() && font->IsColored());
            CHECK(font->IsReady() && font->AtlasCount() == 1 && font->AtlasReference(0) == "MiniSprites");
            CHECK(font->PageTexture(0) == nullptr);                   // своих пикселей нет
            CHECK_MSG(font->PageTexture(1) && font->PageTexture(1).get() == atlas->AtlasTexture().get(),
                      "atlas glyphs draw with the atlas texture itself (no copy, batch with its sprites)");
            CHECK(font->BoundAtlas(0).get() == atlas.get());
            CHECK_MSG(Assets::GetSprite("MiniSprites/coin") != nullptr, "loading the font registers the atlas sprites");

            Rig rig(device);
            rig.AddText(font, "A", 10.0f, { 0.37f, -0.21f, 0.0f });   // 'A' - клетка картинки атласа
            const Image im = rig.Render();
            CHECK(im.ok);
            if (im.ok) CHECK_MSG(AllCrisp(im) && MatchesA(im, 2), "atlas glyph: exact 2x2 texels");

            Rig rig2(device);
            rig2.AddText(font, "●", 10.0f);                      // монетка - спрайт атласа по имени
            Box b;
            const auto c = CenterColor(rig2.Render(), b);
            CHECK(b.Any() && b.W() == 10 && b.H() == 10);             // 5x5 x2
            CHECK_MSG(c[0] == 255 && c[1] == 200 && c[2] == 40, "colored glyph keeps the atlas colors");
        }
        font.reset(); atlas.reset();
        Assets::Unmount(mount);
        Assets::SetCurrent(prev);
    }

    // ---------- гибрид: свой атлас + два атласа спрайтов ----------
    {
        AssetManager am;
        Assets::SetCurrent(&am);
        IO::IMount* mount = Assets::MountDirectory(dir, true);
        auto font  = Assets::LoadFont("fres://MiniHybrid");
        auto mini  = Assets::LoadSpriteAtlas("fres://MiniSprites");
        auto items = Assets::LoadSpriteAtlas("fres://Items");
        CHECK(font != nullptr && mini != nullptr && items != nullptr);
        if (font && mini && items) {
            CHECK(font->PageCount() == 3 && font->IsReady());
            CHECK(font->PageTexture(0) != nullptr);                   // лист + картинка
            CHECK(font->PageTexture(1).get() == mini->AtlasTexture().get());
            CHECK(font->PageTexture(2).get() == items->AtlasTexture().get());
            const auto* heart = font->GetGlyph(0x2665);
            const auto* star  = font->GetGlyph(0x2605);
            CHECK(heart && heart->page == 2 && star && star->page == 0);

            Rig r1(device);
            r1.AddText(font, "♥", 10.0f);                        // сердце - второй атлас
            Box b;
            const auto h = CenterColor(r1.Render(), b);
            CHECK(b.Any() && b.W() == 10 && b.H() == 10);
            CHECK_MSG(h[0] == 230 && h[1] == 40 && h[2] == 60, "glyph from the second atlas: its colors");

            Rig r2(device);
            r2.AddText(font, "★", 10.0f);                        // звезда - отдельная картинка
            const auto st = CenterColor(r2.Render(), b);
            CHECK(b.Any() && b.W() == 6 && b.H() == 6);               // 3x3 x2
            CHECK_MSG(st[0] == 255 && st[1] == 255 && st[2] == 255, "image glyph from the font's own atlas");

            Rig r3(device);
            r3.AddText(font, "A♥★B", 10.0f);                // все три страницы в одной строке
            const Image all = r3.Render();
            CHECK_MSG(all.ok && OnlyColors(all, { { 255, 255, 255 }, { 230, 40, 60 } }),
                      "mixed pages in one line stay crisp");
            const Box ab = LitBoxRgb(all);
            CHECK(ab.Any() && ab.H() == 10);
        }
        auto mono = FontFromFile(dir + "/MiniMono.fnt");
        if (mono && mini) CHECK(mono->AtlasCount() == 0 && !mono->BindAtlas(0, mini));   // атласов нет
        font.reset(); mini.reset(); items.reset();
        Assets::Unmount(mount);
        Assets::SetCurrent(prev);
    }

    // ---------- атлас не в паке: шрифт не грузится ----------
    {
        namespace fs = std::filesystem;
        const fs::path alone = fs::path(dir).parent_path() / "fonts_noatlas";
        std::error_code ec;
        fs::create_directories(alone, ec);
        fs::copy_file(fs::path(dir) / "MiniHybrid.fnt", alone / "MiniHybrid.fnt",
                      fs::copy_options::overwrite_existing, ec);
        AssetManager am;
        Assets::SetCurrent(&am);
        IO::IMount* mount = Assets::MountDirectory(alone.string(), true);
        CHECK_MSG(Assets::LoadFont("fres://MiniHybrid") == nullptr, "a font without its atlases fails loudly");
        Assets::Unmount(mount);
        Assets::SetCurrent(prev);
    }
}
#endif

#if defined(FIRE2D_TEST_FONT_TTF)
void RunWorldSdfText(RHI::IRenderDevice* device, const std::string& dir) {
    Test::Suite s("Text/WorldSdf");
    auto font = FontFromFile(dir + "/ArialSdf.fnt");
    CHECK(font != nullptr);
    if (!font) return;
    CHECK(font->Type() == Graphics::FontType::Sdf && !font->IsPixel());
    CHECK(font->KerningPairCount() > 10);

    // ---------- рисуется + поворачивается вокруг Z ----------
    {
        Rig rig(device);
        auto* t = rig.AddText(font, "-----", 20.0f);
        const Image a = rig.Render();
        const Box flat = LitBox(a);
        CHECK(a.ok && flat.Any());
        bool aa = false;                                      // SDF: сглаженная кромка
        for (int i = 0; a.ok && i < kSize * kSize && !aa; ++i)
            aa = a.px[size_t(i) * 4] > 20 && a.px[size_t(i) * 4] < 235;
        CHECK_MSG(aa, "SDF text has anti-aliased edges");
        t->gameObject->transform.SetRotation2D(1.5707963f);
        const Box turned = LitBox(rig.Render());
        CHECK(turned.Any());
        CHECK_MSG(flat.W() > flat.H() && turned.H() > turned.W(), "SDF world text follows Z rotation");
    }

    // ---------- WorldBounds: покрывают даже слабую кромку, курсив и поворот ----------
    // SDF рисуется в плоскости z = 0 при любом z объекта - бокс там же.
    {
        Rig rig(device);
        // Справа - высокий глиф: наклон его верха выходит за отступ SDF-квада.
        auto* t = rig.AddText(font, "<i>--H</i>", 16.0f, { 2.0f, -3.0f, 5.0f });
        t->richText = true;
        auto covers = [&](const char* what) {
            const std::optional<Math::Bounds> wb = t->WorldBounds();
            const Box lit = LitBox(rig.Render(), 8);
            CHECK_MSG(wb && lit.Any(), what);
            if (!wb || !lit.Any()) return;
            const Math::Vec3 mn = wb->Min(), mx = wb->Max();
            CHECK_MSG(mn.x <= float(lit.x0 - 32) + 0.01f && mx.x >= float(lit.x1 + 1 - 32) - 0.01f &&
                      mn.y <= float(31 - lit.y1) + 0.01f && mx.y >= float(32 - lit.y0) - 0.01f, what);
            CHECK_MSG(mn.z == 0.0f && mx.z == 0.0f, "SDF text bounds lie in z = 0");
        };
        covers("italic SDF text bounds cover the drawn pixels");
        t->gameObject->transform.SetRotation2D(0.6f);
        covers("rotated italic SDF text bounds cover the drawn pixels");
    }

    // ---------- painter-порядок: спрайт / SDF-текст / спрайт ----------
    {
        Rig rig(device);
        auto addQuad = [&](Color c, Math::Vec2 pos, Math::Vec2 size, int order) {
            auto* go = rig.scene.Instantiate<GameObject>();
            go->transform.SetPosition(pos);
            auto* sr = go->AddComponent<SpriteRenderer>();
            sr->SetTexture(Graphics::Texture::White());
            sr->size = size; sr->color = c; sr->sortingOrder = order;
        };
        addQuad(Color{ 0, 0, 1, 1 }, { 0, 0 }, { 64, 64 }, 0);          // фон - синий
        auto* t = rig.AddText(font, "-----", 20.0f);
        t->sortingOrder = 1;                                            // текст поверх фона
        addQuad(Color{ 1, 0, 0, 1 }, { 0, 0 }, { 4, 64 }, 2);           // красная полоса поверх текста
        const Image im = rig.Render();
        CHECK(im.ok);
        if (im.ok) {
            const Box text = LitBox(im, 200, 1);                        // белое = текст (G канал)
            CHECK_MSG(text.Any(), "text drawn over the background sprite");
            const int row = text.Any() ? (text.y0 + text.y1) / 2 : 32;
            CHECK_MSG(im.C(32, row, 0) == 255 && im.C(32, row, 1) == 0, "sprite after the text covers it (painter order)");
            CHECK_MSG(im.C(2, 2, 2) == 255 && im.C(2, 2, 0) == 0, "background stays where there is no text");
        }
    }
}

// UI Canvas: Image и SDF-Text ложатся в порядке обхода дерева. Раньше картинки
// рисовались одним проходом в конце, а SDF-текст - поверх: картинка ПОСЛЕ текста
// его не перекрывала, а текст, слитый раньше (смена шрифта = новая текстура =
// флаш SDF-батча), уходил под картинки, стоящие в дереве ДО него.
void RunCanvasSdfText(RHI::IRenderDevice* device, const std::string& dir) {
    Test::Suite s("Text/CanvasSdf");
    auto fontA = FontFromFile(dir + "/ArialSdf.fnt");
    auto fontB = FontFromFile(dir + "/ArialSdf.fnt");   // другой объект - своя текстура страницы
    CHECK(fontA != nullptr && fontB != nullptr);
    if (!fontA || !fontB) return;
    CHECK(fontA->PageTexture(0) != fontB->PageTexture(0));

    Rig rig(device);
    auto* canvas = rig.scene.Instantiate<Canvas>();
    canvas->uiScaleMode = UiScaleMode::ConstantPixelSize;   // 1 ед. канваса = 1 пиксель
    // Узел с прямоугольником от центра канваса (Y вверх).
    auto node = [&](Math::Vec2 offset, Math::Vec2 size) {
        auto* go = rig.scene.Instantiate<GameObject>();
        go->SetParent(canvas);
        auto* rt = go->AddComponent<RectTransform>();
        rt->anchorMin = rt->anchorMax = { 0.5f, 0.5f };
        rt->pivot = { 0.5f, 0.5f };
        rt->sizeDelta = size;
        rt->anchoredPosition = offset;
        return go;
    };
    auto image = [&](Color c, Math::Vec2 offset, Math::Vec2 size) {
        auto* img = node(offset, size)->AddComponent<Fire2D::UI::Image>();
        img->color = c;
    };
    auto text = [&](std::shared_ptr<Graphics::Font> f, Math::Vec2 offset) {
        auto* t = node(offset, { 64.0f, 24.0f })->AddComponent<Text>();
        t->font = std::move(f);
        t->text = "-----";
        t->fontSize = 20.0f;
        t->alignH = TextAlign::Center;
        t->alignV = VertAlign::Middle;
    };

    image(Color{ 0, 0, 1, 1 }, { 0, 0 }, { 64, 64 });        // фон - синий
    text(fontA, { 0, 16 });                                   // верхняя строка - шрифт A
    text(fontB, { 0, -16 });                                  // нижняя - шрифт B (смена текстуры)
    image(Color{ 1, 0, 0, 1 }, { 0, 0 }, { 8, 64 });          // красная полоса поверх обеих строк

    const Image im = rig.Render();
    CHECK(im.ok);
    if (!im.ok) return;
    // Белое = текст (G канал: у синего фона и красной полосы он 0).
    auto lit = [&](int y0, int y1, int x0, int x1) {
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x)
                if (im.C(x, y, 1) > 200) return true;
        return false;
    };
    CHECK_MSG(lit(0, 32, 0, 28) || lit(0, 32, 36, 64), "text before a font switch is drawn over the earlier image");
    CHECK_MSG(lit(32, 64, 0, 28) || lit(32, 64, 36, 64), "text after a font switch is drawn over the earlier image");
    CHECK_MSG(!lit(0, 64, 28, 36), "image after the text covers it (painter order)");
    CHECK_MSG(im.C(32, 32, 0) == 255 && im.C(32, 32, 1) == 0, "the later image is drawn");
    CHECK_MSG(im.C(2, 2, 2) == 255 && im.C(2, 2, 0) == 0, "background stays where there is no text");
}
#endif

} // namespace

void RunTextTests(RHI::IRenderDevice* device) {
#if defined(FIRE2D_TEST_FONT_OUT)
    const std::string dir = FIRE2D_TEST_FONT_OUT;
    RunFontRuntime(dir);
    RunLayout(dir);
    RunWorldPixelText(device, dir);
    RunCanvasPixelText(device, dir);
#if defined(FIRE2D_TEST_SPRITE_FONT)
    RunAtlasFonts(device, dir);
#endif
#if defined(FIRE2D_TEST_FONT_TTF)
    RunWorldSdfText(device, dir);
    RunCanvasSdfText(device, dir);
#endif
#else
    (void)device;
    std::printf("[SKIP] Fire2DFontc not built - text tests skipped\n");
#endif
}
