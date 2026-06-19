// WaterDemo - headline-демо game-level post-processing: world-space вода.
//
// Сцена намеренно ВЕРТИКАЛЬНО АСИММЕТРИЧНА (небо/облака/солнце сверху, дно/
// камни/кораллы/рыбы под водой) - так регрессия V-flip или double-encode сразу
// видна (симметричная сцена их бы скрыла).
//
// Движок даёт: PostProcessStack + fullscreen-blit + built-in u_InvViewProj.
// Water.shader (game-side) мапит screen-UV → world, находит подводные пиксели
// относительно волнистой поверхности и применяет absorption + каустику +
// рефракцию. См. Water.shader / PostFx.hlsli.
//
// Демонстрирует post-fx occluder mask: передние solid-блоки помечены
// excludeFromPostFx (спрайт) / Material::SetPostFxOccluder (кастом-меш) - вода
// НЕ красит их "поверх", остаются чёткими; фон/рыбы/дно под водой получают
// тинт+рефракцию. Одна фича: вода-поверх-блоков + рефракция-фона + тинт.
//
// Управление: 1 - toggle water on/off; M - toggle occluder mask (A/B "вода
// поверх блоков" vs "блоки чёткие"); N - toggle per-pixel маску круг-окклюдера
// (occluderAlphaTest: маска по кругу vs прямоугольный ореол).

#include <Fire2D/Fire2D.h>

#include <cstdint>
#include <cmath>
#include <string>
#include <vector>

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

// Передний solid-блок-окклюдер (спрайтовый путь). excludeFromPostFx=true →
// вода исключает его из эффекта (чёткий "поверх воды"). layer повыше - поверх фона.
SpriteRenderer* SpawnOccluderBlock(Scene* sc, Vec2 pos, Vec2 size, Color col) {
    auto* go = SpawnQuad(sc, pos, size, col);
    auto* sr = go->GetComponent<SpriteRenderer>();
    sr->sortingLayer = 10;
    sr->excludeFromPostFx = true;
    return sr;
}

// Процедурная круг-текстура с alpha (белый круг, прозрачный фон) - НЕпрямоугольный
// окклюдер для демонстрации per-pixel маски (occluderAlphaTest).
std::shared_ptr<Graphics::Texture> MakeCircleTexture() {
    const int N = 64;
    std::vector<std::uint8_t> px(static_cast<std::size_t>(N) * N * 4);
    const float c = (N - 1) * 0.5f;
    const float r = N * 0.46f;
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const float dx = x - c, dy = y - c;
            const float d  = std::sqrt(dx * dx + dy * dy);
            float a = 1.0f - (d - (r - 1.0f)) / 2.0f;   // 2px мягкая кромка
            if (a < 0.0f) a = 0.0f; else if (a > 1.0f) a = 1.0f;
            std::uint8_t* p = &px[(static_cast<std::size_t>(y) * N + x) * 4];
            p[0] = 255; p[1] = 255; p[2] = 255;
            p[3] = static_cast<std::uint8_t>(a * 255.0f);
        }
    }
    Graphics::TextureOptions o;
    o.minFilter = RHI::TextureFilter::Linear;
    o.magFilter = RHI::TextureFilter::Linear;
    return Graphics::Texture::FromPixels(px.data(), N, N, RHI::PixelFormat::RGBA8, o);
}

// НЕпрямоугольный окклюдер (круг). occluderAlphaTest=true → маска по форме круга
// (per-pixel), а не по bounding-box quad'у. Без alphaTest вода исключилась бы из
// КВАДРАТА вокруг круга (прямоугольный "ореол без воды").
SpriteRenderer* SpawnAlphaOccluder(Scene* sc, Vec2 pos, float size,
                                   std::shared_ptr<Graphics::Texture> tex) {
    auto* go = sc->Instantiate<GameObject>();
    auto* sr = go->AddComponent<SpriteRenderer>();
    sr->texture           = std::move(tex);
    sr->size              = { size, size };
    sr->color             = Color{ 0.85f, 0.45f, 0.30f, 1 };
    sr->excludeFromPostFx = true;
    sr->occluderAlphaTest = true;   // per-pixel (по кругу), не по quad'у
    sr->sortingLayer = 10;
    go->transform.SetPosition(pos);
    return sr;
}

// Кастом-меш окклюдер (НЕ SpriteRenderer): рисуется собственным MeshRenderer-
// компонентом. Material::SetPostFxOccluder(true) метит draw occluder-стенцилом -
// fixed-function, поэтому работает для любого шейдера/vertex-layout'а без правок
// (типичный кейс - игровой кастомный тайл-рендерер). Здесь built-in Line-шейдер
// для краткости - путь идентичен полностью кастомному шейдеру.
class MeshOccluder : public GameObject {
public:
    MeshOccluder(Rect worldRect, Color col) : m_Rect(worldRect), m_Col(col) {}

    void OnInit() override {
        // Единый Primitives::Quad (Vertex, vec3 a_Pos) - совместим с built-in
        // Line-шейдером (float3 a_Pos). До унификации Vertex тут требовался
        // отдельный Quad3D; теперь общий Quad подходит напрямую.
        m_Mat = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::Line());
        m_Mat->SetPostFxOccluder(m_Occlude);

        m_Mr = AddComponent<MeshRenderer>();
        m_Mr->mesh     = Graphics::Primitives::Quad(m_Rect, m_Col);
        m_Mr->material = m_Mat;
    }

    void SetOcclude(bool v) { m_Occlude = v; if (m_Mat) m_Mat->SetPostFxOccluder(v); }

private:
    Rect  m_Rect; Color m_Col; bool m_Occlude = true;
    MeshRenderer*                       m_Mr = nullptr;
    std::shared_ptr<Graphics::Material> m_Mat;
};

// Рыба плавает туда-сюда - оживляет сцену и показывает рефракцию под водой.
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
        // (flipX опущен намеренно: рыба - сплошной white-quad × tint, свап UV
        // на однородной текстуре не виден. С реальным спрайтом - sr->flipX.)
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
        // статичны - волны идут через u_Time в шейдере.
    }
private:
    Graphics::MaterialEffect* m_Fx;
};

// M - тоглит occluder-маркировку на переднем террейне (A/B "вода поверх блоков"
// vs "блоки чёткие поверх воды"). N - тоглит per-pixel маску круг-окклюдера
// (occluderAlphaTest: по кругу vs квадратный ореол).
class MaskController : public GameObject {
public:
    MaskController(std::vector<SpriteRenderer*> blocks, std::vector<MeshOccluder*> meshes,
                   SpriteRenderer* circleOcc)
        : m_Blocks(std::move(blocks)), m_Meshes(std::move(meshes)), m_CircleOcc(circleOcc) {}
    void OnUpdate(float) override {
        if (Input::IsKeyPressed(Input::Key::M)) {
            m_On = !m_On;
            for (auto* sr : m_Blocks) if (sr) sr->excludeFromPostFx = m_On;
            for (auto* mo : m_Meshes) if (mo) mo->SetOcclude(m_On);
            FIRE2D_INFO(std::string("PostFx occluder mask: ") +
                        (m_On ? "ON (передний террейн чёткий)" : "OFF (вода поверх всего)"));
        }
        if (m_CircleOcc && Input::IsKeyPressed(Input::Key::N)) {
            m_AlphaTest = !m_AlphaTest;
            m_CircleOcc->occluderAlphaTest = m_AlphaTest;
            FIRE2D_INFO(std::string("Circle occluder: ") +
                        (m_AlphaTest ? "per-pixel (маска по кругу)"
                                     : "whole-quad (прямоугольный ореол)"));
        }
    }
private:
    std::vector<SpriteRenderer*> m_Blocks;
    std::vector<MeshOccluder*>   m_Meshes;
    SpriteRenderer*              m_CircleOcc = nullptr;
    bool m_On = true;
    bool m_AlphaTest = true;
};

class WaterScene : public Scene {
public:
    void OnLoad() override {
        auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(10.0f);
        cam->backgroundColor = { 0.45f, 0.72f, 0.92f, 1.0f };   // небо (верх кадра)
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

        // --- Передний solid-террейн (ОККЛЮДЕРЫ) ---
        // Стоят В воде (straddle уровня y=1): нижняя часть под водой. БЕЗ маски
        // вода красила бы их низ (тинт+рефракция) - "вода поверх блоков"; С
        // маской они остаются чёткими целиком. M переключает A/B.
        std::vector<SpriteRenderer*> occBlocks;
        occBlocks.push_back(SpawnOccluderBlock(this, { -2.6f, -1.0f }, { 1.3f, 6.0f },
                                               Color{ 0.32f, 0.30f, 0.34f, 1 }));   // спрайт-колонна
        occBlocks.push_back(SpawnOccluderBlock(this, {  1.6f, -0.5f }, { 1.1f, 5.0f },
                                               Color{ 0.40f, 0.36f, 0.30f, 1 }));   // спрайт-колонна

        // Кастом-меш окклюдер (Mesh+Material, не SpriteRenderer) - доказывает
        // req: движок метит draw без правки шейдера/layout'а.
        std::vector<MeshOccluder*> occMeshes;
        occMeshes.push_back(Instantiate<MeshOccluder>(
            Rect{ 4.0f, -3.5f, 1.4f, 5.5f }, Color{ 0.30f, 0.34f, 0.40f, 1 }));

        // НЕпрямоугольный окклюдер (круг, alpha-cutout) - per-pixel маска
        // (occluderAlphaTest=true): вода исключается по форме КРУГА, без
        // квадратного ореола. N переключает per-pixel vs whole-quad.
        SpriteRenderer* circleOcc =
            SpawnAlphaOccluder(this, { -0.2f, 0.4f }, 2.6f, MakeCircleTexture());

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
        Instantiate<MaskController>(occBlocks, occMeshes, circleOcc);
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
