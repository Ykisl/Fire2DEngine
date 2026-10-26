// Демо «SceneDemo» - Scene как сущность + физика (Collider + Raycast).
//
// Геймплей:
//   WASD            - движение
//   Касание врага   - враг уничтожается, счётчик +1 (OnTriggerEnter)
//   ЛКМ             - raycast-лазер по курсору, убивает ближайшего врага
//   15 киллов       - переход на VictoryScene (R → перезапуск)

#include <Fire2D/Fire2D.h>
#include <cmath>
#include <memory>
#include <random>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

// "Сырая" генерация текстуры - факторка для AssetManager'а.
std::shared_ptr<Graphics::Texture> MakeCircleRaw(Color tint) {
    constexpr int N = 64;
    std::vector<uint32_t> px(N * N);
    const float cx = (N - 1) * 0.5f;
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const float dx = x - cx, dy = y - cx;
            const float r  = std::sqrt(dx * dx + dy * dy) / cx;
            const float a  = Clamp(1.0f - r, 0.0f, 1.0f) * tint.a;
            px[y * N + x] = ((uint32_t)(a * 255) << 24)
                          | ((uint32_t)(tint.b * 255) << 16)
                          | ((uint32_t)(tint.g * 255) << 8)
                          | ((uint32_t)(tint.r * 255));
        }
    }
    Graphics::TextureOptions o;
    o.minFilter = RHI::TextureFilter::Linear;
    return Graphics::Texture::FromPixels(px.data(), N, N, RHI::PixelFormat::RGBA8, o);
}

// Ключ из компонентов цвета (квантованный до 256 градаций) - одинаковые
// цвета → одна GPU-текстура. Пропускаем через AssetManager.
std::shared_ptr<Graphics::Texture> MakeCircle(Color tint) {
    auto q = [](float v) { return (int)Clamp(v * 255.0f, 0.0f, 255.0f); };
    char key[64];
    std::snprintf(key, sizeof(key), "circle:%d,%d,%d,%d",
                  q(tint.r), q(tint.g), q(tint.b), q(tint.a));
    return Assets::GetOrCreateTexture(key, [tint]{ return MakeCircleRaw(tint); });
}

} // namespace

// Форвард-декларации Scene-классов - чтобы GameObject'ы могли переключать сцены.
class GameScene;
class VictoryScene;

// ===========================================================================
// ИГРОВЫЕ ОБЪЕКТЫ
// ===========================================================================

// Индикатор направления - child у Player, наследует его позицию и вращение.
class PlayerBarrel : public GameObject {
public:
    void OnInit() override {
        auto* sr    = AddComponent<SpriteRenderer>();
        sr->texture = MakeCircle({ 1.0f, 0.4f, 0.1f, 1.0f });
        sr->size    = { 0.5f, 0.25f };
        transform.localPosition = { 0.7f, 0.0f, 0.0f }; // впереди игрока по X в его локальной системе
        sr->sortingLayer = 2;
    }
};

class Player : public GameObject {
public:
    int kills = 0; // инкрементится при OnTriggerEnter с Enemy или при laser-hit

    void OnInit() override {
        auto* sr    = AddComponent<SpriteRenderer>();
        sr->texture = MakeCircle({ 1.0f, 0.9f, 0.2f, 1.0f });
        sr->size    = { 1.2f, 1.2f };
        sr->sortingLayer = 1;

        // Collider - триггер, будет ловить врагов при физ-шаге.
        AddComponent<CircleCollider>(0.6f);

        // Дочерний объект - поворачивается/двигается вместе с Player'ом.
        auto* barrel = GetScene()->Instantiate<PlayerBarrel>();
        barrel->SetParent(this);
    }

    // out-of-line: использует Raycast<Enemy> - нужен complete тип Enemy.
    void OnUpdate(float dt) override;

    // Враг коснулся игрока - уничтожить и засчитать.
    void OnTriggerEnter(Collider* other) override {
        if (!other || !other->gameObject) return;
        if (other->gameObject == this) return;
        other->gameObject->Destroy();
        ++kills;
    }
};

class Enemy : public GameObject {
public:
    explicit Enemy(Player* target, Color col, float speed)
        : m_Target(target), m_Color(col), m_Speed(speed) {}

    void OnInit() override {
        auto* sr    = AddComponent<SpriteRenderer>();
        sr->texture = MakeCircle({ m_Color.r, m_Color.g, m_Color.b, 0.85f });
        sr->size    = { 0.6f, 0.6f };
        sr->color   = m_Color;

        AddComponent<CircleCollider>(0.3f);
    }

    void OnUpdate(float dt) override {
        if (!m_Target || !m_Target->IsAlive()) return;
        const Vec2 myPos  = transform.position();
        const Vec2 tgtPos = m_Target->transform.position();
        transform.SetPosition(Vec2::MoveTowards(myPos, tgtPos, m_Speed * dt));
        // Никакой distance-проверки - коллизии обрабатывает PhysicsWorld.
    }
private:
    Player* m_Target;
    Color    m_Color;
    float   m_Speed;
};

class SpawnManager : public GameObject {
public:
    explicit SpawnManager(Player* player) : m_Player(player) {}

    void OnInit() override { SpawnEnemies(10); }
    void OnUpdate(float dt) override; // out-of-line: использует VictoryScene

private:
    void SpawnEnemies(int n) {
        static std::mt19937 rng(42);
        std::uniform_real_distribution<float> ud(-1.0f, 1.0f);
        const Color cols[] = {
            {1,.3f,.3f,1}, {.3f,1,.3f,1}, {.3f,.5f,1,1},
            {1,.6f,.1f,1}, {.8f,.3f,1,1}
        };
        for (int i = 0; i < n; ++i) {
            auto* e = GetScene()->Instantiate<Enemy>(m_Player, cols[i % 5], 2.0f + ud(rng));
            e->transform.SetPosition({ ud(rng) * 9.0f, ud(rng) * 9.0f });
        }
    }

    Player* m_Player;
    float   m_Timer = 0.0f;
    bool    m_Done  = false;
};

// --- Объекты сцены победы --------------------------------------------------

// Orbiter - child у VictoryRoot. Работаем в local-системе родителя:
// localPosition - орбита относительно VictoryRoot, world-координаты
// вычисляются при рендере автоматически (включая вращение VictoryRoot).
class Orbiter : public GameObject {
public:
    Orbiter(float radius, float speed, float phase, Color color, float size = 0.7f)
        : m_Radius(radius), m_Speed(speed), m_Phase(phase), m_Color(color), m_Size(size) {}

    void OnInit() override {
        auto* sr    = AddComponent<SpriteRenderer>();
        sr->texture = MakeCircle(m_Color);
        sr->size    = { m_Size, m_Size };
    }
    void OnUpdate(float dt) override {
        m_Phase                += m_Speed * dt;
        transform.localPosition = { Mathf::Cos(m_Phase) * m_Radius,
                                     Mathf::Sin(m_Phase) * m_Radius,
                                     0.0f };
        transform.SetLocalRotation2D(m_Phase * 2.0f);
    }
private:
    float m_Radius, m_Speed, m_Phase, m_Size;
    Color  m_Color;
};

// Корневой объект сцены победы - пульсирует в центре, R → перезапуск.
class VictoryRoot : public GameObject {
public:
    void OnInit() override {
        auto* sr    = AddComponent<SpriteRenderer>();
        sr->texture = MakeCircle({ 1.0f, 1.0f, 1.0f, 0.95f });
        sr->size    = { 1.5f, 1.5f };
    }
    // Медленно вращается - все orbiter-дети наследуют вращение автоматически.
    // R → перезапуск. Реализация - out-of-line (требует GameScene).
    void OnUpdate(float dt) override;
private:
    float m_Time = 0.0f;
};

// ===========================================================================
// SCENE-КЛАССЫ - каждая сцена как сущность с OnLoad()
// ===========================================================================

class GameScene : public Scene {
public:
    void OnLoad() override {
        auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(20.0f);
        cam->backgroundColor = { 0.05f, 0.05f, 0.1f, 1.0f };
        cam->MakeMain();

        auto* player = Instantiate<Player>();
        Instantiate<SpawnManager>(player);
    }
};

class VictoryScene : public Scene {
public:
    void OnLoad() override {
        auto* cam = Instantiate<GameObject>()->AddComponent<Camera>(20.0f);
        cam->backgroundColor = { 0.0f, 0.1f, 0.05f, 1.0f };
        cam->MakeMain();

        // Корень сам вращается - все orbiter-дети наследуют это вращение.
        auto* root = Instantiate<VictoryRoot>();

        const Color cols[] = {
            {1,.3f,.3f,1}, {.3f,1,.3f,1}, {.3f,.5f,1,1},
            {1,.6f,.1f,1}, {.8f,.3f,1,1}
        };
        for (int i = 0; i < 5; ++i) {
            auto* o = Instantiate<Orbiter>(4.5f, 0.8f, i * Tau / 5.0f, cols[i]);
            o->SetParent(root);
        }
        for (int i = 0; i < 3; ++i) {
            auto* o = Instantiate<Orbiter>(2.0f, 2.2f, i * Tau / 3.0f, cols[(i+2)%5], 1.0f);
            o->SetParent(root);
        }
    }
};

// ===========================================================================
// OUT-OF-LINE МЕТОДЫ - используют полные типы Scene-классов
// ===========================================================================

void Player::OnUpdate(float dt) {
    using namespace Input;
    Vec2 dir{};
    if (IsKeyDown(Key::W)) dir.y += 1;
    if (IsKeyDown(Key::S)) dir.y -= 1;
    if (IsKeyDown(Key::A)) dir.x -= 1;
    if (IsKeyDown(Key::D)) dir.x += 1;
    if (dir != Vec2::Zero()) {
        const Vec2 pos2 = transform.position();   // slice Vec3->Vec2
        transform.SetPosition(pos2 + dir.Normalized() * (8.0f * dt));
    }
    transform.SetLocalRotation2D(transform.LocalRotation2D() + dt * 1.5f);

    // Лазер: ЛКМ - Raycast<Enemy> от игрока в направлении курсора.
    // Type-filter отсекает Player'а (и всё, что не Enemy) - offset не нужен.
    if (IsMousePressed(MouseButton::Left)) {
        if (auto* cam = Graphics::MainCamera()) {
            const Vec2 myPos      = transform.position();
            const Vec2 mouseWorld = cam->ScreenToWorld(MousePosition());
            const Vec2 ray        = (mouseWorld - myPos).Normalized();
            if (auto hit = Physics::Raycast<Enemy>(myPos, ray, 50.0f)) {
                hit.gameObject->Destroy();
                ++kills;
            }
        }
    }
}

void SpawnManager::OnUpdate(float dt) {
    if (m_Done) return;

    if (m_Player && m_Player->kills >= 15) {
        m_Done = true;
        GetScene()->GetApplication()->LoadScene(std::make_unique<VictoryScene>());
        return;
    }

    m_Timer -= dt;
    if (m_Timer <= 0.0f) {
        SpawnEnemies(5);
        m_Timer = 3.0f;
    }
}

void VictoryRoot::OnUpdate(float dt) {
    m_Time += dt;
    transform.SetLocalRotation2D(transform.LocalRotation2D() + dt * 0.4f); // дети-orbiter'ы получают это вращение

    // Mathf::PingPong демонстрирует Unity-style - плавный пинг-понг 0..1..0.
    const float pulse = Mathf::Lerp(0.9f, 1.0f, Mathf::PingPong(m_Time * 1.5f, 1.0f));
    if (auto* sr = GetComponent<SpriteRenderer>())
        sr->size = { 1.5f * pulse, 1.5f * pulse };

    if (Input::IsKeyPressed(Input::Key::R))
        GetScene()->GetApplication()->LoadScene(std::make_unique<GameScene>());
}

// ===========================================================================
// APPLICATION - только инфраструктура
// ===========================================================================

class Game : public Application {
public:
    Game() : Application({ "Fire2D Scene Demo - WASD + touch/LMB-laser to kill 15, R restart", 1280, 720 }) {}

    void OnInit() override {
        LoadScene(std::make_unique<GameScene>());

        // Альтернатива - загрузка из файла (заглушка, вернёт пустую сцену):
        // LoadScene(Scene::LoadFromFile("scenes/level1.scene"));
    }
};

int main(int, char**) { Game{}.Run(); }
