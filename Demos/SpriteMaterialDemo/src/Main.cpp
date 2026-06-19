// SpriteMaterialDemo - Unity-style SpriteRenderer.material (кастомный материал
// на спрайте).
//
// Доказывает: `sr->material = customMat;` рендерит спрайт кастом-шейдером на
// СТАНДАРТНОМ sprite vertex-layout, с движковыми built-in'ами (u_ViewProj,
// u_Time), текстурой спрайта в _MainTex и world-позицией в VS (батч строит
// world-space quad'ы). null material → встроенный Sprite-шейдер (без изменений).
//
// Сцена: ряд столбов, пересекающих линию воды (y=0). Левые - дефолтный материал
// (просто цветные). Правые - кастом SpriteWave.shader: их подводная часть
// тонируется синим по АНИМИРОВАННОЙ волне (world.y < surf(world.x, u_Time)).
// Сравнение default vs custom бок о бок. Также демонстрирует, что vertex-color
// (Sprite.color) продолжает работать под кастом-материалом (i.color в шейдере).
//
// Управление: 1 - снять/вернуть кастом-материал у правых столбов (A/B).

#include <Fire2D/Fire2D.h>

#include <string>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

GameObject* SpawnPillar(Scene* sc, Vec2 pos, Vec2 size, Color col,
                        std::shared_ptr<Graphics::Material> mat) {
    auto* go = sc->Instantiate<GameObject>();
    auto* sr = go->AddComponent<SpriteRenderer>();
    sr->texture  = Graphics::Texture::White();
    sr->color    = col;
    sr->size     = size;
    sr->material = mat;            // null → built-in Sprite; иначе кастом
    go->transform.SetPosition(pos);
    return go;
}

// Тоглит кастом-материал у набора спрайтов (демо A/B + путь смены material в runtime).
class MatToggle : public GameObject {
public:
    MatToggle(std::vector<SpriteRenderer*> srs, std::shared_ptr<Graphics::Material> mat)
        : m_Srs(std::move(srs)), m_Mat(std::move(mat)) {}
    void OnUpdate(float) override {
        if (!Input::IsKeyPressed(Input::Key::Num1)) return;
        m_On = !m_On;
        for (auto* sr : m_Srs) if (sr) sr->material = m_On ? m_Mat : nullptr;
        FIRE2D_INFO(std::string("Custom sprite material: ") + (m_On ? "ON" : "OFF (built-in)"));
    }
private:
    std::vector<SpriteRenderer*> m_Srs;
    std::shared_ptr<Graphics::Material> m_Mat;
    bool m_On = true;
};

class DemoScene : public Scene {
public:
    void OnLoad() override {
        auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(8.0f);
        cam->backgroundColor = { 0.10f, 0.13f, 0.18f, 1.0f };
        cam->MakeMain();

        // Кастом-материал: SpriteWave (game-side .shader). Зона/параметры волны.
        std::shared_ptr<Graphics::Material> waveMat;
        if (auto sh = Assets::LoadShader("fres://SpriteWave")) {
            waveMat = std::make_shared<Graphics::Material>(sh);
            waveMat->SetFloat("_WaterLevel", 0.0f);
            waveMat->SetFloat("_WaveAmp",    0.30f);
            waveMat->SetFloat("_WaveFreq",   1.2f);
            waveMat->SetColor("_Tint",       Color::White());
            FIRE2D_INFO("SpriteWave material loaded (" +
                        std::to_string(sh->PassCount()) + " pass). Key 1 = toggle.");
        } else {
            FIRE2D_ERROR("SpriteMaterialDemo: failed to load fres://SpriteWave");
        }

        // Линия воды (y=0) - тонкая планка для визуальной привязки.
        SpawnPillar(this, { 0.0f, 0.0f }, { 18.0f, 0.04f }, Color{ 0.4f, 0.7f, 0.9f, 0.5f }, nullptr);

        // Левая половина - дефолтный материал (просто цветные столбы).
        SpawnPillar(this, { -5.0f, 0.0f }, { 1.0f, 5.0f }, Color{ 0.85f, 0.55f, 0.35f, 1 }, nullptr);
        SpawnPillar(this, { -3.0f, 0.0f }, { 1.0f, 4.0f }, Color{ 0.55f, 0.80f, 0.45f, 1 }, nullptr);

        // Правая половина - кастом SpriteWave: подводная часть тонируется по волне.
        std::vector<SpriteRenderer*> customSrs;
        customSrs.push_back(SpawnPillar(this, { 2.0f, 0.0f }, { 1.0f, 5.0f },
                                        Color{ 0.85f, 0.55f, 0.35f, 1 }, waveMat)
                                ->GetComponent<SpriteRenderer>());
        customSrs.push_back(SpawnPillar(this, { 4.0f, 0.0f }, { 1.0f, 4.0f },
                                        Color{ 0.55f, 0.80f, 0.45f, 1 }, waveMat)
                                ->GetComponent<SpriteRenderer>());
        customSrs.push_back(SpawnPillar(this, { 6.0f, 0.0f }, { 1.0f, 6.0f },
                                        Color{ 0.80f, 0.45f, 0.55f, 1 }, waveMat)
                                ->GetComponent<SpriteRenderer>());

        Instantiate<MatToggle>(customSrs, waveMat);
    }
};

class SpriteMaterialDemo : public Application {
public:
    SpriteMaterialDemo()
        : Application(WindowDesc{ "Fire2D - SpriteMaterialDemo (SpriteRenderer.material)", 1280, 720 }) {}

    void OnInit() override {
        Assets::MountFres("SpriteMaterialDemo.fres");
        Assets::Current()->EnableShaderHotReload(true);
        LoadScene(std::make_unique<DemoScene>());
    }
};

} // namespace

int main(int, char**) {
    SpriteMaterialDemo demo;
    demo.Run();
    return 0;
}
