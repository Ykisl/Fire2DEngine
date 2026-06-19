// Демо «PerspectiveSpritesDemo» - спрайты как НАСТОЯЩАЯ world-space геометрия под
// перспективной повёрнутой камерой (Unity SpriteRenderer-parity). Спрайт - это
// quad-меш в мире: камера (u_ViewProj) сама даёт перспективу/foreshorten, а не
// CPU-фейк. Видно, что спрайты НЕ плоские "чистое 2D", а реально стоят в сцене:
//   - пол из ПЛОСКИХ спрайт-тайлов (повёрнуты -90° вокруг X) уходит в перспективу;
//   - вертикальные спрайт-карточки расставлены по глубине и ПЕРЕКРЫВАЮТ друг друга
//     (painter-sort по Z), при повороте камеры foreshort-ятся и параллаксят.
//
// Камера мягко покачивается по yaw (±~34°) + наклон вниз - вертикальные спрайты
// видны под углом, но не уходят строго edge-on. Управление:
//   A / D   - орбита (yaw) вручную
//   W / S   - высота/наклон (pitch)
//   Q / E   - дальше / ближе (zoom)
//   (без ввода - авто-покачивание)

#include <Fire2D/Fire2D.h>

#include <cmath>
#include <memory>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

// Карточка-текстура: заливка + рамка + тёмная нижняя полоса (чтобы вертикальная
// ориентация и foreshortening читались - в отличие от круга, у которого наклон
// неразличим). Кэшируется по цвету через AssetManager.
std::shared_ptr<Graphics::Texture> MakeCardRaw(Color body) {
    constexpr int N = 64;
    std::vector<uint32_t> px(N * N);
    auto put = [&](int x, int y, Color c) {
        px[y * N + x] = ((uint32_t)(c.a * 255) << 24) | ((uint32_t)(c.b * 255) << 16)
                      | ((uint32_t)(c.g * 255) << 8)  |  (uint32_t)(c.r * 255);
    };
    const Color border = Color::White();
    const Color dark{ body.r * 0.45f, body.g * 0.45f, body.b * 0.45f, 1.0f };
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const bool edge = (x < 4 || x >= N - 4 || y < 4 || y >= N - 4);
            put(x, y, edge ? border : (y < N / 3 ? dark : body));  // y<N/3 = низ (top-down V)
        }
    Graphics::TextureOptions o;
    o.minFilter = RHI::TextureFilter::Linear;
    o.magFilter = RHI::TextureFilter::Linear;
    return Graphics::Texture::FromPixels(px.data(), N, N, RHI::PixelFormat::RGBA8, o);
}

std::shared_ptr<Graphics::Texture> MakeCard(Color body) {
    auto q = [](float v) { return (int)Clamp(v * 255.0f, 0.0f, 255.0f); };
    char key[64];
    std::snprintf(key, sizeof(key), "card:%d,%d,%d", q(body.r), q(body.g), q(body.b));
    return Assets::GetOrCreateTexture(key, [body] { return MakeCardRaw(body); });
}

} // namespace

// --- Орбитальная перспективная камера ---------------------------------------
class OrbitCamera : public GameObject {
public:
    void OnInit() override {
        m_Cam = AddComponent<Camera>(10.0f);             // viewSize игнор в perspective
        m_Cam->projectionType = Graphics::BaseCamera::ProjectionType::Perspective;
        m_Cam->fov   = 55.0f * Deg2Rad;
        m_Cam->nearClipPlane = 0.1f;
        m_Cam->farClipPlane  = 200.0f;
        m_Cam->backgroundColor = { 0.06f, 0.07f, 0.10f, 1.0f };  // фон экрана
        m_Cam->MakeMain();
        Apply();
    }

    void OnUpdate(float dt) override {
        using namespace Fire2D::Input;
        bool manual = false;
        if (IsKeyDown(Key::A)) { m_Yaw -= 1.2f * dt; manual = true; }
        if (IsKeyDown(Key::D)) { m_Yaw += 1.2f * dt; manual = true; }
        if (IsKeyDown(Key::W)) m_Pitch = Clamp(m_Pitch + 0.9f * dt, 0.08f, 1.45f);
        if (IsKeyDown(Key::S)) m_Pitch = Clamp(m_Pitch - 0.9f * dt, 0.08f, 1.45f);
        if (IsKeyDown(Key::Q)) m_Dist  = Clamp(m_Dist + 8.0f * dt, 6.0f, 40.0f);
        if (IsKeyDown(Key::E)) m_Dist  = Clamp(m_Dist - 8.0f * dt, 6.0f, 40.0f);

        if (!manual) {                       // мягкое авто-покачивание yaw
            m_SweepT += dt * 0.5f;
            m_Yaw = std::sin(m_SweepT) * 0.6f;   // ±~34°
        }
        Apply();
    }

private:
    void Apply() {
        const Vec3  target{ 0.0f, 1.4f, 0.0f };
        const float cp = std::cos(m_Pitch), sp = std::sin(m_Pitch);
        const Vec3  pos{ target.x + m_Dist * cp * std::sin(m_Yaw),
                         target.y + m_Dist * sp,
                         target.z + m_Dist * cp * std::cos(m_Yaw) };
        Vec3 f{ target.x - pos.x, target.y - pos.y, target.z - pos.z };
        const float l = std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
        m_Cam->position3D = pos;
        m_Cam->forward    = { f.x / l, f.y / l, f.z / l };
        m_Cam->up         = { 0.0f, 1.0f, 0.0f };
    }

    Camera* m_Cam   = nullptr;
    float   m_Yaw   = 0.0f;
    float   m_Pitch = 0.45f;   // наклон вниз ~26°
    float   m_Dist  = 17.0f;
    float   m_SweepT = 0.0f;
};

// Вертикальная спрайт-карточка (стоит в плоскости XY, лицом +Z). Identity-поворот
// → но под перспективной камерой под углом она foreshort-ится (НЕ плоская).
class Card : public GameObject {
public:
    Card(std::shared_ptr<Graphics::Texture> tex, Vec3 pos, Vec2 size)
        : m_Tex(std::move(tex)), m_Pos(pos), m_Size(size) {}
    void OnInit() override {
        auto* sr = AddComponent<SpriteRenderer>();
        sr->texture = m_Tex;
        sr->size    = m_Size;
        transform.SetPosition(m_Pos);
    }
private:
    std::shared_ptr<Graphics::Texture> m_Tex;
    Vec3 m_Pos; Vec2 m_Size;
};

// Плоский тайл пола: тот же спрайт, повёрнут -90° вокруг X → лежит в плоскости XZ
// лицом вверх. Демонстрирует, что спрайт - реальная геометрия (пол уходит в даль
// по перспективе), а не screen-aligned карточка.
class FloorTile : public GameObject {
public:
    FloorTile(std::shared_ptr<Graphics::Texture> tex, Vec3 pos, float s)
        : m_Tex(std::move(tex)), m_Pos(pos), m_S(s) {}
    void OnInit() override {
        auto* sr = AddComponent<SpriteRenderer>();
        sr->texture = m_Tex;
        sr->size    = { m_S, m_S };
        sr->sortingLayer = -10;                 // пол позади карточек
        transform.SetPosition(m_Pos);
        transform.SetRotation(Quat::FromAxisAngle(Vec3{ 1, 0, 0 }, -HalfPi));
    }
private:
    std::shared_ptr<Graphics::Texture> m_Tex;
    Vec3 m_Pos; float m_S;
};

class PerspectiveScene : public Scene {
public:
    void OnLoad() override {
        Instantiate<OrbitCamera>();

        // --- Пол: шахматка из плоских тайлов (7x7), уходит в перспективу ----
        auto floorA = MakeCard(Color{ 0.22f, 0.24f, 0.30f, 1.0f });
        auto floorB = MakeCard(Color{ 0.14f, 0.16f, 0.20f, 1.0f });
        const int   half = 3;
        const float ts   = 2.4f;
        for (int gz = -half; gz <= half; ++gz)
            for (int gx = -half; gx <= half; ++gx) {
                const bool a = ((gx + gz) & 1) == 0;
                Instantiate<FloorTile>(a ? floorA : floorB,
                                       Vec3{ gx * ts, 0.0f, gz * ts }, ts);
            }

        // --- Вертикальные карточки: расставлены по глубине (Z), ПЕРЕКРЫВАЮТ ---
        // друг друга для зрителя; кластеры по 2-3 на близких X, разных Z.
        auto card = [&](float r, float g, float b, Vec3 pos, Vec2 size) {
            Instantiate<Card>(MakeCard(Color{ r, g, b, 1.0f }), pos, size);
        };
        // size.y центрирован: bottom = pos.y - h/2; ставим pos.y = h/2 (на полу).
        auto stand = [&](float r, float g, float b, float x, float z, float w, float h) {
            card(r, g, b, Vec3{ x, h * 0.5f, z }, Vec2{ w, h });
        };
        // Кластер 1 (перекрытие по глубине).
        stand(0.95f, 0.35f, 0.30f, -1.0f,  4.5f, 1.8f, 3.2f);   // ближе (больше Z к камере)
        stand(0.30f, 0.65f, 0.95f, -0.2f,  2.0f, 1.6f, 2.8f);
        stand(0.95f, 0.80f, 0.25f,  0.6f, -0.5f, 1.7f, 3.0f);   // дальше
        // Кластер 2.
        stand(0.45f, 0.90f, 0.45f,  3.4f,  3.5f, 1.7f, 2.9f);
        stand(0.85f, 0.45f, 0.95f,  4.0f,  1.0f, 1.6f, 2.6f);
        // Кластер 3.
        stand(0.95f, 0.55f, 0.20f, -4.2f,  3.0f, 1.8f, 3.1f);
        stand(0.30f, 0.85f, 0.85f, -3.6f,  0.0f, 1.6f, 2.7f);
        // Разрозненные сзади (мельче по перспективе).
        stand(0.70f, 0.70f, 0.95f, -5.5f, -4.5f, 1.6f, 2.8f);
        stand(0.95f, 0.30f, 0.55f,  2.0f, -4.0f, 1.7f, 2.9f);
        stand(0.55f, 0.95f, 0.30f,  5.5f, -3.0f, 1.7f, 3.0f);

        std::printf("[PerspectiveSpritesDemo] спрайты = world-space геометрия.\n"
                    "  A/D орбита, W/S наклон, Q/E zoom (без ввода - авто-покачивание)\n");
    }
};

class Game : public Application {
public:
    Game() : Application({ "Fire2D - Perspective Sprites (world-space geometry)", 1280, 720 }) {}
    void OnInit() override { LoadScene(std::make_unique<PerspectiveScene>()); }
};

int main() { Game{}.Run(); }
