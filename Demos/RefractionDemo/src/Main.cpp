// RefractionDemo - per-object refraction water (Unity GrabPass / _CameraOpaqueTexture).
//
// Демонстрирует НОВЫЙ примитив scene-color grab: water-объект (transparent
// sprite c BuiltinShaders::Refraction()) сэмплит снимок opaque-прохода ЗА собой
// с волновым смещением -> рефракция; а передние OPAQUE-объекты перекрывают воду
// ПО DEPTH (Z-логика), т.к. вода в transparent-бакете depth-тестируется против
// opaque-глубины.
//
// Контраст с WaterDemo (там fullscreen post-fx вода на весь экран). Тут вода -
// дискретный объект, ограниченный своим quad'ом, с честным Z-перекрытием.
//
// Сцена (side-view):
//   - REEF сзади (z=-0.5, OPAQUE renderQueue 2000): сетка цветных блоков. В
//     grab'е -> рефрактятся сквозь воду.
//   - WATER (z=0, Refraction, transparent): большой синий quad поверх рифа.
//   - ROCK спереди (z=+0.5, OPAQUE): ездит влево-вправо СКВОЗЬ воду; depth
//     перекрывает воду там, где он ближе камеры (smaller depth).
//
// Управление:
//   1 - снять/вернуть water-материал (A/B рефракция vs плоский спрайт)
//   2 - циклить reflection blend (0 -> 0.5 -> 1.0): planar-отражение в воде
//   стрелки/A,D - двигать камень вручную (иначе авто-осцилляция)
//
// Z (ortho): больший world.z = БЛИЖЕ к камере (smaller depth). reef z=-0.5
// дальше, rock z=+0.5 ближе -> rock перекрывает воду (z=0) по LessEqual.

#include <Fire2D/Fire2D.h>

#include <string>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

std::shared_ptr<Graphics::Material> g_OpaqueMat;   // shared opaque sprite material (rq 2000)

GameObject* SpawnOpaque(Scene* sc, Vec2 pos, float z, Vec2 size, Color col) {
    auto* go = sc->Instantiate<GameObject>();
    auto* sr = go->AddComponent<SpriteRenderer>();
    sr->texture  = Graphics::Texture::White();
    sr->color    = col;
    sr->size     = size;
    sr->material = g_OpaqueMat;          // OpaqueSprite (zwrite on, rq 2000)
    go->transform.SetPosition(Vec3{ pos.x, pos.y, z });
    return go;
}

// Двигает передний камень туда-сюда сквозь воду (авто + ручное), демонстрируя
// depth-перекрытие. Держит ссылку на water-материал для клавиш A/B + reflection.
class Controller : public GameObject {
public:
    Controller(GameObject* rock, std::vector<SpriteRenderer*> water,
               std::shared_ptr<Graphics::Material> waterMat)
        : m_Rock(rock), m_Water(std::move(water)), m_WaterMat(std::move(waterMat)) {}

    void OnUpdate(float dt) override {
        // Авто-осцилляция камня по X (или ручное стрелками/A,D).
        float vx = 0.0f;
        if (Input::IsKeyDown(Input::Key::Left)  || Input::IsKeyDown(Input::Key::A)) vx -= 1.0f;
        if (Input::IsKeyDown(Input::Key::Right) || Input::IsKeyDown(Input::Key::D)) vx += 1.0f;
        if (vx != 0.0f) {
            m_Manual = true;
            auto p = m_Rock->transform.position();
            m_Rock->transform.SetPosition(Vec3{ p.x + vx * 6.0f * dt, p.y, p.z });
        } else if (!m_Manual) {
            m_Time += dt;
            auto p = m_Rock->transform.position();
            m_Rock->transform.SetPosition(Vec3{ Mathf::Sin(m_Time * 0.8f) * 4.0f, p.y, p.z });
        }

        // 1 - A/B water material (рефракция vs плоский built-in спрайт).
        if (Input::IsKeyPressed(Input::Key::Num1)) {
            m_WaterOn = !m_WaterOn;
            for (auto* sr : m_Water) if (sr) sr->material = m_WaterOn ? m_WaterMat : nullptr;
            FIRE2D_INFO(std::string("Water refraction: ") + (m_WaterOn ? "ON" : "OFF (flat sprite)"));
        }
        // 2 - циклить planar-отражение.
        if (Input::IsKeyPressed(Input::Key::Num2) && m_WaterMat) {
            m_Reflect = (m_Reflect >= 1.0f) ? 0.0f : m_Reflect + 0.5f;
            m_WaterMat->SetFloat("_ReflectAmount", m_Reflect);
            FIRE2D_INFO("Reflection blend: " + std::to_string(m_Reflect));
        }
    }

private:
    GameObject*                         m_Rock;
    std::vector<SpriteRenderer*>        m_Water;
    std::shared_ptr<Graphics::Material> m_WaterMat;
    float m_Time    = 0.0f;
    float m_Reflect = 0.0f;
    bool  m_Manual  = false;
    bool  m_WaterOn = true;
};

class RefractionScene : public Scene {
public:
    void OnLoad() override {
        auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(10.0f);
        cam->backgroundColor = { 0.05f, 0.07f, 0.10f, 1.0f };
        cam->MakeMain();

        // Opaque sprite material (reef + rock): пишет depth, сидит в opaque-бакете.
        if (auto sh = Assets::LoadShader("fres://OpaqueSprite")) {
            g_OpaqueMat = std::make_shared<Graphics::Material>(sh);
            g_OpaqueMat->SetRenderQueue(2000);     // <2500 = Opaque bucket
            g_OpaqueMat->SetColor("_Tint", Color::White());
        } else {
            FIRE2D_ERROR("RefractionDemo: failed to load fres://OpaqueSprite");
            return;
        }

        // REEF: сетка цветных блоков сзади (z=-0.5) - то, что рефрактится.
        const Color hues[] = {
            { 0.90f, 0.35f, 0.35f, 1 }, { 0.95f, 0.75f, 0.30f, 1 },
            { 0.40f, 0.85f, 0.45f, 1 }, { 0.35f, 0.65f, 0.95f, 1 },
            { 0.75f, 0.45f, 0.90f, 1 },
        };
        int ci = 0;
        for (int gx = -3; gx <= 3; ++gx) {
            for (int gy = -2; gy <= 2; ++gy) {
                SpawnOpaque(this, { gx * 1.6f, gy * 1.6f }, -0.5f,
                            { 1.3f, 1.3f }, hues[(ci++) % 5]);
            }
        }

        // WATER: большой transparent quad поверх рифа (z=0). Refraction-материал.
        auto waterMat = std::make_shared<Graphics::Material>(Graphics::BuiltinShaders::Refraction());
        waterMat->SetGrabsSceneColor(true);                 // <-- opt-in: форсит grab
        waterMat->SetColor("_Tint",      Color{ 0.10f, 0.42f, 0.55f, 0.45f });
        waterMat->SetFloat("_RefractAmp", 0.035f);
        waterMat->SetFloat("_WaveFreq",   5.0f);
        waterMat->SetFloat("_WaveSpeed",  1.5f);
        waterMat->SetFloat("_SurfaceV",   0.62f);
        // renderQueue по умолчанию 3000 (Transparent) - вода рисуется после grab'а.

        auto* water = Instantiate<GameObject>();
        auto* wsr   = water->AddComponent<SpriteRenderer>();
        wsr->texture  = Graphics::Texture::White();
        wsr->color    = { 1, 1, 1, 1 };
        wsr->size     = { 14.0f, 7.0f };
        wsr->material = waterMat;
        water->transform.SetPosition(Vec3{ 0, 0, 0.0f });

        // ROCK спереди (z=+0.5) - перекрывает воду по depth, ездит сквозь неё.
        auto* rock = SpawnOpaque(this, { 0, 0 }, 0.5f, { 1.8f, 4.5f },
                                 { 0.12f, 0.12f, 0.14f, 1 });

        Instantiate<Controller>(rock, std::vector<SpriteRenderer*>{ wsr }, waterMat);

        FIRE2D_INFO("RefractionDemo: 1=water A/B, 2=reflection blend, A/D=move rock");
    }

    void OnUnload() override { g_OpaqueMat.reset(); }
};

class RefractionDemo : public Application {
public:
    RefractionDemo()
        : Application(WindowDesc{ "Fire2D - Per-Object Refraction (grab-pass water)", 1280, 720 }) {}
    void OnInit() override {
        Assets::MountFres("RefractionDemo.fres");   // OpaqueSprite.fgs живёт тут
        LoadScene(std::make_unique<RefractionScene>());
    }
};

} // namespace

int main() {
    RefractionDemo{}.Run();
    return 0;
}
