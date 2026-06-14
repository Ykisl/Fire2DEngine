// WaterDemo — headline-демо game-level post-processing: world-space вода.
//
// Сцена намеренно ВЕРТИКАЛЬНО АСИММЕТРИЧНА (небо/облака/солнце сверху, дно/
// камни/кораллы/рыбы под водой) — так регрессия V-flip или double-encode сразу
// видна (симметричная сцена их бы скрыла).
//
// Движок даёт: PostProcessStack + fullscreen-blit + built-in u_InvViewProj.
// Water.shader (game-side) мапит screen-UV → world, находит подводные пиксели
// относительно волнистой поверхности и применяет absorption + каустику +
// рефракцию. См. Water.shader / PostFx.hlsli.
//
// Управление: 1 — toggle water on/off (до/после).

#include <Fire2D/Fire2D.h>

#include <cmath>
#include <string>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

// Цветной квад-спрайт (white-texture × color tint).
GameObject* SpawnQuad(Scene* sc, Vec2 pos, Vec2 size, Color col) {
    auto* go = sc->Instantiate<GameObject>();
    auto* sr = go->AddComponent<SpriteRenderer>();
    sr->texture = Graphics::Texture::White();
    sr->color   = col;
    sr->size    = size;
    go->transform.SetPosition(pos);
    return go;
}

// Рыба плавает туда-сюда — оживляет сцену и показывает рефракцию под водой.
class Fish : public GameObject {
public:
    Fish(Vec2 home, float range, float speed, Color col)
        : m_Home(home), m_Range(range), m_Speed(speed), m_Col(col) {}

    void OnInit() override {
        auto* sr = AddComponent<SpriteRenderer>();
        sr->texture = Graphics::Texture::White();
        sr->color   = m_Col;
        sr->size    = { 0.8f, 0.4f };
        transform.SetPosition(m_Home);
    }
    void OnUpdate(float dt) override {
        m_T += dt * m_Speed;
        // (flipX опущен намеренно: рыба — сплошной white-quad × tint, свап UV
        // на однородной текстуре не виден. С реальным спрайтом — sr->flipX.)
        transform.SetPosition({ m_Home.x + std::sin(m_T) * m_Range,
                                m_Home.y + std::sin(m_T * 2.0f) * 0.2f });
    }
private:
    Vec2  m_Home; float m_Range, m_Speed; Color m_Col; float m_T = 0.0f;
};

// Тоглит water-эффект (демонстрация до/после + путь SetEnabled).
class WaterController : public GameObject {
public:
    explicit WaterController(Graphics::MaterialEffect* fx) : m_Fx(fx) {}
    void OnUpdate(float) override {
        if (!m_Fx) return;
        if (Input::IsKeyPressed(Input::Key::Num1)) {
            m_Fx->SetEnabled(!m_Fx->IsEnabled());
            FIRE2D_INFO(std::string("Water: ") + (m_Fx->IsEnabled() ? "ON" : "OFF"));
        }
        // Параметры зоны можно менять per-frame (mat->SetFloat(...)); здесь
        // статичны — волны идут через u_Time в шейдере.
    }
private:
    Graphics::MaterialEffect* m_Fx;
};

class WaterScene : public Scene {
public:
    void OnLoad() override {
        clearColor = { 0.45f, 0.72f, 0.92f, 1.0f };   // небо (верх кадра)

        auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(10.0f);
        cam->MakeMain();

        // --- Надводное (верх) ---
        SpawnQuad(this, { -5.0f, 4.2f }, { 2.4f, 0.9f }, Color{ 1, 1, 1, 0.9f });        // облако
        SpawnQuad(this, {  3.5f, 3.6f }, { 1.6f, 0.7f }, Color{ 1, 1, 1, 0.85f });       // облако
        SpawnQuad(this, {  6.5f, 4.4f }, { 0.9f, 0.9f }, Color{ 1.0f, 0.92f, 0.4f, 1 }); // солнце

        // --- Подводное (низ) ---
        SpawnQuad(this, {  0.0f, -4.4f }, { 24.0f, 2.4f }, Color{ 0.76f, 0.66f, 0.42f, 1 }); // дно
        SpawnQuad(this, { -4.5f, -3.3f }, {  1.4f, 1.1f }, Color{ 0.35f, 0.33f, 0.30f, 1 }); // камень
        SpawnQuad(this, { -3.2f, -3.6f }, {  0.9f, 0.7f }, Color{ 0.30f, 0.28f, 0.26f, 1 }); // камень
        SpawnQuad(this, {  4.0f, -3.2f }, {  1.1f, 1.3f }, Color{ 0.90f, 0.40f, 0.45f, 1 }); // коралл
        SpawnQuad(this, {  5.2f, -3.6f }, {  0.7f, 0.8f }, Color{ 0.95f, 0.60f, 0.30f, 1 }); // коралл

        Instantiate<Fish>(Vec2{ -1.0f, -1.0f }, 4.0f, 0.8f, Color{ 0.95f, 0.85f, 0.30f, 1 });
        Instantiate<Fish>(Vec2{  2.0f, -2.2f }, 3.0f, 1.2f, Color{ 0.50f, 0.80f, 0.95f, 1 });

        // --- Water post-эффект ---
        Graphics::MaterialEffect* fx = nullptr;
        if (auto shader = Assets::LoadShader("fres://Water")) {
            auto mat = std::make_shared<Graphics::Material>(shader);
            mat->SetFloat("_WaterLevel", 1.0f);                          // зона: y < 1 = вода
            mat->SetColor("_DeepColor",    Color{ 0.02f, 0.12f, 0.30f, 1 });
            mat->SetColor("_ShallowColor", Color{ 0.10f, 0.42f, 0.55f, 1 });
            fx = GetApplication()->AddPostEffect(mat, "water");
            FIRE2D_INFO("Water effect added (" +
                        std::to_string(shader->PassCount()) + " pass). Key 1 = toggle.");
        } else {
            FIRE2D_ERROR("WaterDemo: failed to load fres://Water");
        }
        Instantiate<WaterController>(fx);
    }
};

class WaterDemo : public Application {
public:
    WaterDemo()
        : Application(WindowDesc{ "Fire2D - WaterDemo (world-space post-fx)", 1280, 720 }) {}

    void OnInit() override {
        Assets::MountFres("WaterDemo.fres");
        Assets::Current()->EnableShaderHotReload(true);   // правь Water.shader на лету
        LoadScene(std::make_unique<WaterScene>());
    }
};

} // namespace

int main(int, char**) {
    WaterDemo demo;
    demo.Run();
    return 0;
}
