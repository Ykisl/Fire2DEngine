// Демо RenderTexture (Unity-inspired): Camera.targetTexture + RT-в-UI + project-
// callable скриншоты.
//
// На экране:
//   - Мир: кольцо цветных маркеров + белый "игрок", орбитящий вокруг центра.
//   - Главная камера показывает приближённый вид.
//   - В правом верхнем углу - МИНИ-КАРТА: вторая камера (шире обзор) рендерит ту
//     же сцену в RenderTexture (Camera.targetTexture), а UI Image показывает её
//     color attachment через rt->AsTexture() - обновляется каждый кадр.
//
// Клавиши (движок САМ скриншоты НЕ делает - это вызывает проект):
//   M - сохранить мини-карту RT в PNG (RenderTexture::SavePNG).
//   P - сохранить кадр игры со всем post-fx (Application::CaptureBackbuffer).
// Оба пишут в persistentDataPath (путь логируется в консоль).

#include <Fire2D/Fire2D.h>
#include <Fire2D/Graphics/RenderTexture.h>
#include <Fire2D/Graphics/Blit.h>
#include <Fire2D/Graphics/RenderLayerMask.h>
#include <Fire2D/IO/Image/PngEncode.h>
#include <Fire2D/Platform/PlatformPaths.h>

#include <cmath>
#include <fstream>
#include <memory>
#include <string>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

SpriteRenderer* AddColorSprite(GameObject* go, const Color& c, Vec2 size) {
    auto* sr = go->AddComponent<SpriteRenderer>();
    sr->texture = Graphics::Texture::White();
    sr->color   = c;
    sr->size    = size;
    return sr;
}

} // namespace

// Белый "игрок" - орбитит вокруг центра, чтобы мини-карта жила.
class Player : public GameObject {
public:
    void OnUpdate(float dt) override {
        m_T += dt;
        const float r = 4.0f;
        transform.SetPosition(Vec2{ std::cos(m_T * 0.7f) * r, std::sin(m_T * 0.7f) * r });
        transform.SetRotation2D(m_T);
    }
private:
    float m_T = 0.0f;
};

// Драйвер скриншотов - всё инициируется ПРОЕКТОМ (клавиши), движок пассивен.
class ShotDriver : public GameObject {
public:
    explicit ShotDriver(std::shared_ptr<Graphics::RenderTexture> rt)
        : m_RT(std::move(rt)) {}

    void OnUpdate(float) override {
        using namespace Fire2D::Input;

        // M: скриншот того, что мы сами отрисовали в RT (синхронно).
        if (IsKeyPressed(Key::M) && m_RT) {
            const std::string path = Platform::PersistentDataPath() + "/minimap.png";
            if (m_RT->SavePNG(path)) FIRE2D_INFO("minimap saved -> " + path);
            else                     FIRE2D_WARN("minimap SavePNG failed");
        }

        // P: скриншот презентованного кадра (со всем post-fx). One-shot,
        // срабатывает в конце кадра перед swap - движок отдаёт пиксели в callback.
        if (IsKeyPressed(Key::P)) {
            const std::string path = Platform::PersistentDataPath() + "/screenshot.png";
            GetScene()->GetApplication()->CaptureBackbuffer(
                [path](const Graphics::PixelReadback& r) {
                    if (!r.ok) { FIRE2D_WARN("CaptureBackbuffer failed"); return; }
                    const auto png = IO::EncodePng(r.pixels.data(), r.width, r.height, 4);
                    std::ofstream f(path, std::ios::binary);
                    if (f) {
                        f.write(reinterpret_cast<const char*>(png.data()),
                                static_cast<std::streamsize>(png.size()));
                        FIRE2D_INFO("screenshot saved -> " + path);
                    }
                });
        }
    }
private:
    std::shared_ptr<Graphics::RenderTexture> m_RT;
};

class RtScene : public Scene {
public:
    void OnLoad() override {
        // Главная камера сцены (приближённый вид).
        auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(12.0f);
        cam->backgroundColor = { 0.10f, 0.12f, 0.18f, 1.0f };
        cam->MakeMain();

        // Мир: кольцо цветных маркеров.
        const Color cols[6] = {
            { 1.0f, 0.30f, 0.30f, 1.0f }, { 0.30f, 1.0f, 0.30f, 1.0f },
            { 0.30f, 0.50f, 1.0f, 1.0f }, { 1.0f, 1.0f, 0.30f, 1.0f },
            { 1.0f, 0.40f, 1.0f, 1.0f },  { 0.30f, 1.0f, 1.0f, 1.0f },
        };
        for (int i = 0; i < 6; ++i) {
            const float a = (float)i / 6.0f * Tau;
            auto* m = Instantiate<GameObject>();
            m->transform.SetPosition(Vec2{ std::cos(a) * 6.0f, std::sin(a) * 6.0f });
            AddColorSprite(m, cols[i], { 1.5f, 1.5f });
        }
        AddColorSprite(Instantiate<Player>(), Color::White(), { 1.0f, 1.0f });

        // ---- Мини-карта: вторая камера -> RenderTexture ----
        // CreateForCamera => RT с depth (камера-таргет). Камера НЕ MakeMain -
        // её рисует Application::RenderCameraTargets в начале кадра.
        auto mmRT = Graphics::RenderTexture::CreateForCamera(256, 256);
        auto* mm  = Instantiate<GameObject>()->AddComponent<Camera>(18.0f); // шире обзор (кольцо r=6 + запас)
        mm->targetTexture    = mmRT;          // shared_ptr - камера со-владеет RT
        mm->backgroundColor  = { 0.02f, 0.03f, 0.05f, 1.0f }; // clearFlags=SolidColor (дефолт)
        // Минимап рендерит ТОЛЬКО мир, без UI: исключаем рендер-слой "UI" из
        // cullingMask. Иначе Canvas (с Image, показывающим mmRT) отрисовался бы
        // В mmRT во время её прохода → RT-в-RT матрёшка + read-while-write
        // feedback. Это корневой фикс (per-camera видимость), не симптомный.
        mm->cullingMask = ~RenderLayerMask::GetMask({ "UI" });

        // ---- UI: показать мини-карту в углу ----
        auto* canvas = Instantiate<Canvas>();
        canvas->referenceResolution = { 1280.0f, 720.0f };
        canvas->uiScaleMode         = UiScaleMode::ScaleWithScreenSize;
        canvas->screenMatchMode     = ScreenMatchMode::MatchWidthOrHeight;
        canvas->matchWidthOrHeight  = 1.0f;

        auto* frame = Instantiate<GameObject>();
        frame->SetParent(canvas);
        {
            auto* rt = frame->AddComponent<RectTransform>();
            rt->anchorMin = rt->anchorMax = { 1.0f, 1.0f };
            rt->pivot     = { 1.0f, 1.0f };
            rt->sizeDelta = { 264.0f, 264.0f };
            rt->anchoredPosition = { -16.0f, -16.0f };
            auto* bg = frame->AddComponent<Image>();
            bg->color = { 0.0f, 0.0f, 0.0f, 0.6f };
        }

        auto* mapImg = Instantiate<GameObject>();
        mapImg->SetParent(frame);
        {
            auto* rt = mapImg->AddComponent<RectTransform>();
            rt->anchorMin = rt->anchorMax = { 0.5f, 0.5f };
            rt->pivot     = { 0.5f, 0.5f };
            rt->sizeDelta = { 248.0f, 248.0f };
            auto* img = mapImg->AddComponent<Image>();
            img->texture = mmRT->AsTexture();   // живой color attachment RT
        }

        Instantiate<ShotDriver>(mmRT);
        FIRE2D_INFO("RenderTextureDemo: M = save minimap PNG, P = screenshot (persistentDataPath)");
    }
};

class Game : public Application {
public:
    Game() : Application({ "Fire2D - RenderTexture demo (minimap RT + M/P screenshots)", 1280, 720 }) {}
    void OnInit() override { LoadScene(std::make_unique<RtScene>()); }
};

int main(int, char**) { Game{}.Run(); return 0; }
