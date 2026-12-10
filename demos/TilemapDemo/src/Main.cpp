// Демо «TilemapDemo» - chunked tile rendering + per-tile TileBehavior.
//
// Геймплей:
//   WASD     - двигать игрока (упрощённая кинематика, коллизии через Tilemap)
//   Space    - прыжок (только на grounded - для демо-гравитация)
//   Стены (серые) блокируют; шипы (красные) возвращают в старт;
//   пружины (жёлтые) подбрасывают вверх; монеты (оранжевые) исчезают и +score.
//
// Показывает:
//   - Tileset с процедурным атласом (не нужны файлы)
//   - Кастомные TileBehavior: SpikeBehavior, SpringBehavior, CoinBehavior
//   - IsSolid/OverlapSolidTiles для collision
//   - NotifyEnter для trigger-событий

#include <Fire2D/Fire2D.h>
#include <cstdio>
#include <memory>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

// --- Procedural atlas 6×1 ---------------------------------------------------
// Собираем один атлас 96×16 с шестью 16×16-тайлами:
//   col 0 - серая земля/стена (solid)
//   col 1 - красные шипы
//   col 2 - жёлтая пружина
//   col 3 - оранжевая монета
//   col 4 - склон вверх-вправо (серый треугольник ◢)
//   col 5 - склон вверх-влево  (серый треугольник ◣)

static std::shared_ptr<Graphics::Texture> MakeDemoAtlas() {
    constexpr int T  = 16;                // размер тайла px
    constexpr int W  = T * 6;
    constexpr int H  = T;
    std::vector<uint32_t> px(W * H, 0u);

    auto fillRect = [&](int cx, int cy, int w, int h, uint32_t color) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                px[(cy + y) * W + (cx + x)] = color;
    };
    auto put = [&](int cx, int cy, uint32_t color) {
        if (cx >= 0 && cx < W && cy >= 0 && cy < H) px[cy * W + cx] = color;
    };
    auto rgba = [](int r, int g, int b, int a) -> uint32_t {
        return (uint32_t(a) << 24) | (uint32_t(b) << 16) | (uint32_t(g) << 8) | uint32_t(r);
    };

    // 0: ground - серый с бордюром
    fillRect(0, 0, T, T, rgba(120, 120, 130, 255));
    fillRect(0, 0, T, 2, rgba(160, 160, 170, 255));
    fillRect(0, 0, 2, T, rgba(80,  80,  90,  255));

    // 1: spike - красный треугольник
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x)
            if (std::abs(x - T/2) <= y/2)
                put(T + x, y, rgba(220, 40, 40, 255));

    // 2: spring - жёлтая полоса снизу
    fillRect(2*T, T - 5, T, 5, rgba(240, 200, 40, 255));
    fillRect(2*T + 2, T - 7, T - 4, 2, rgba(240, 230, 100, 255));

    // 3: coin - оранжевый круг
    const float cx = T/2.0f - 0.5f, cy = T/2.0f - 0.5f;
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            float dx = x - cx, dy = y - cy;
            if (dx*dx + dy*dy < (T*0.35f)*(T*0.35f))
                put(3*T + x, y, rgba(255, 180, 40, 255));
        }

    // 4: slope up-right ◢ - solid ниже диагонали (top-down пиксели: row 0
    // верх; solid пиксель если "высота" 1-y/T <= x/T).
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x)
            if ((T - 1 - y) <= x)
                put(4*T + x, y, rgba(120, 120, 130, 255));
    // 5: slope up-left ◣
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x)
            if ((T - 1 - y) <= (T - 1 - x))
                put(5*T + x, y, rgba(120, 120, 130, 255));

    Graphics::TextureOptions opts;
    opts.minFilter = RHI::TextureFilter::Nearest;
    opts.magFilter = RHI::TextureFilter::Nearest;
    // Процедурный код выше пишет top-down (row 0 = apex spike сверху) - это
    // engine convention. RHI флипает на upload для GL.
    return Graphics::Texture::FromPixels(px.data(), W, H, RHI::PixelFormat::RGBA8, opts);
}

// --- TileId (пользовательские) ---------------------------------------------
constexpr TileId TILE_GROUND  = 1;
constexpr TileId TILE_SPIKE   = 2;
constexpr TileId TILE_SPRING  = 3;
constexpr TileId TILE_COIN    = 4;
constexpr TileId TILE_SLOPE_R = 5;   // 45° вверх-вправо ◢
constexpr TileId TILE_SLOPE_L = 6;   // 45° вверх-влево  ◣

// --- Forward-declare Player для behavior'ов --------------------------------
class Player;

// --- Behaviors -------------------------------------------------------------

class SpikeBehavior : public TileBehavior {
public:
    void OnEnter(Tilemap& map, int tx, int ty, GameObject* other) override;
};

class SpringBehavior : public TileBehavior {
public:
    void OnEnter(Tilemap& map, int tx, int ty, GameObject* other) override;
};

class CoinBehavior : public TileBehavior {
public:
    void OnEnter(Tilemap& map, int tx, int ty, GameObject* other) override;
};

// --- Player ----------------------------------------------------------------
class Player : public GameObject {
public:
    Tilemap* map     = nullptr;
    Vec2     velocity{ 0, 0 };
    bool     grounded = false;
    int      score    = 0;
    Vec2     spawnPos{ 3.0f, 5.0f };
    int      lastTx   = -9999, lastTy = -9999;

    // Collision shape toggle. C key переключает между AABB и Capsule -
    // видно как capsule плавно соскальзывает с углов тайлов где AABB
    // блокировался.
    bool     useCapsule = true;   // C key переключает на AABB и обратно
    static constexpr float kBodyHalf  = 0.45f; // AABB half-size
    // Capsule под размер спрайта (0.9×0.9): 0.5 wide × 0.9 tall.
    static constexpr float kCapRadius = 0.25f;
    static constexpr float kCapHalfHt = 0.45f;

    // Jump buffer - кнопка "помнится" кратковременно (игрок нажал до приземления).
    // Coyote time - grounded "помнится" после того как сошёл с края.
    // Оба паттерна - канонические для платформеров (Celeste, Hollow Knight, Mario).
    float jumpBufferTimer = 0.0f;    // > 0 - есть буферизованный jump
    float coyoteTimer     = 0.0f;    // > 0 - ещё можно прыгать с края
    static constexpr float kJumpBuffer = 0.12f; // 120ms
    static constexpr float kCoyoteTime = 0.10f; // 100ms

    void OnInit() override {
        auto tex = Assets::GetOrCreateTexture("tm_player", [] {
            constexpr int N = 16;
            std::vector<uint32_t> p(N * N);
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x) {
                    const float dx = x - 7.5f, dy = y - 7.5f;
                    const bool inside = dx*dx + dy*dy < 55.0f;
                    p[y*N + x] = inside ? 0xFF30C0FFu : 0u;
                }
            Graphics::TextureOptions o;
            o.minFilter = RHI::TextureFilter::Nearest;
            o.magFilter = RHI::TextureFilter::Nearest;
            return Graphics::Texture::FromPixels(p.data(), N, N, RHI::PixelFormat::RGBA8, o);
        });
        auto* sr = AddComponent<SpriteRenderer>();
        sr->SetTexture(tex);
        sr->size    = { 0.9f, 0.9f };
        sr->sortingLayer = 1;
    }

    void Die() {
        std::printf("[Player] шипы - respawn\n");
        transform.SetPosition(spawnPos);
        velocity = { 0, 0 };
    }
    void Bounce()   { velocity.y = 14.0f; std::printf("[Player] пружина!\n"); }
    void CoinPicked(int tx, int ty) {
        ++score;
        map->SetTile(tx, ty, 0); // удаляем монету
        std::printf("[Player] монета! score=%d\n", score);
    }

    // Движение целиком в OnUpdate (variable dt) - не в OnFixedUpdate.
    // Причина: при 50Hz FixedUpdate и 60/144Hz render позиция обновляется реже
    // кадров → визуальная рябь. Для кинематичного платформера variable dt даёт
    // плавное движение и достаточно стабилен, если clamp-ить dt (см. ниже).
    void OnUpdate(float dt) override {
        if (!map) return;
        using namespace Input;

        // Clamp dt чтобы при spike'ах (freeze) не тунелить сквозь стены.
        if (dt > 0.05f) dt = 0.05f;

        // Shape toggle (C key).
        if (IsKeyPressed(Key::C)) {
            useCapsule = !useCapsule;
            std::printf("[Player] shape = %s\n", useCapsule ? "Capsule" : "AABB");
        }

        // --- управление ---
        float ax = 0.0f;
        if (IsKeyDown(Key::A)) ax -= 1.0f;
        if (IsKeyDown(Key::D)) ax += 1.0f;
        velocity.x = ax * 7.0f;

        // --- "Ground stick" - на земле прижимаем вниз с минимумом -2 м/с ---
        // Без этого на высоком FPS (240+) gravity*dt < collision epsilon (1e-4),
        // MoveAABB пропускает overlap с полом и grounded мерцает каждый кадр.
        // Celeste, Hollow Knight, Unity CharacterController - все используют
        // аналогичный "small constant downward force when grounded".
        if (grounded && velocity.y <= 0.0f) velocity.y = -2.0f;

        // --- Jump buffer: нажатие запоминается на kJumpBuffer сек ---
        if (IsKeyPressed(Key::Space)) jumpBufferTimer = kJumpBuffer;
        jumpBufferTimer -= dt;

        // --- Coyote time: после схода с платформы grounded ещё kCoyoteTime сек ---
        if (grounded) coyoteTimer = kCoyoteTime;
        else          coyoteTimer -= dt;

        // Прыжок - если есть буферизованное нажатие И ещё разрешено прыгать.
        if (jumpBufferTimer > 0.0f && coyoteTimer > 0.0f) {
            velocity.y      = 10.0f;
            jumpBufferTimer = 0.0f; // потребили
            coyoteTimer     = 0.0f; // чтобы не прыгнуть второй раз в воздухе
        }

        // Velocity Verlet по оси Y (точная интеграция для постоянной гравитации):
        //   Δy    = v·dt − 0.5·g·dt²
        //   v_new = v − g·dt
        // Semi-implicit Euler (v -= g*dt; pos += v*dt) даёт FPS-зависимую
        // высоту прыжка - на 30 FPS апекс ~1.83м, на 144 FPS ~1.97м (истинный 2.0м).
        // Verlet же точен на любом dt.
        constexpr float g = 25.0f;
        Vec2 delta{ velocity.x * dt,
                    velocity.y * dt - 0.5f * g * dt * dt };
        velocity.y -= g * dt;
        if (velocity.y < -30.0f) velocity.y = -30.0f;

        // --- movement через единый PhysicsWorld путь -------------------------
        // Тайлы видны физмиру через TilemapCollider (добавлен в сцене).
        // Physics::SweepCapsule/SweepAABB работают против ВСЕХ solid
        // colliders - и тайлов, и обычных Box/Circle/Polygon.
        // (Прямые map->MoveAABB/MoveCapsule тоже работают - convenience API.)
        PhysicsWorld::SweepAABBHit res;
        if (useCapsule) {
            // groundSnap только когда тело УЖЕ стояло (KinematicBody2D
            // semantics) - спуск со склона без отрыва, прыжок snap не ловит.
            const float snap = grounded ? 0.4f : 0.0f;
            res = Physics::SweepCapsule(transform.position(), kCapRadius, kCapHalfHt, delta,
                                        /*ignore=*/nullptr, /*hitTriggers=*/false, snap);
        } else {
            res = Physics::SweepAABB(transform.position(), { kBodyHalf, kBodyHalf }, delta);
        }
        transform.SetPosition(res.position);
        if (res.hitWall) velocity.x = 0;
        if (res.grounded || res.ceiling) velocity.y = 0;
        grounded = res.grounded;

        // --- Debug visualization --------------------------------------------
        // Hitbox игрока (зелёный - grounded, красный - в воздухе).
        const Color shapeCol = grounded ? Color{ 0.3f, 1.0f, 0.3f, 0.9f }
                                        : Color{ 1.0f, 0.3f, 0.3f, 0.9f };
        if (useCapsule) {
            // Pill outline как ОДНА closed polyline:
            // bot semicircle (right→left) → left side up → top semicircle
            // (left→right) → right side down → close.
            // Это надёжнее чем DrawCircle×2 + DrawLine×2 (отдельные вызовы
            // могут триггерить промежуточные Flush в LineBatch).
            const Color cyan = grounded ? Color{ 0.2f, 1.0f, 1.0f, 1.0f }
                                        : Color{ 1.0f, 0.5f, 1.0f, 1.0f };
            const Vec2 pos = res.position;
            const float bH = (kCapHalfHt > kCapRadius) ? kCapHalfHt - kCapRadius : 0.0f;
            constexpr int kArcSegs = 12;
            std::vector<Vec2> pts;
            pts.reserve(2 * kArcSegs + 4);
            // Top semicircle: start at right side top of body, go ccw to left.
            for (int i = 0; i <= kArcSegs; ++i) {
                const float a = (float)i / (float)kArcSegs * Pi; // 0 → π
                pts.push_back({ pos.x + std::cos(a) * kCapRadius,
                                pos.y + bH + std::sin(a) * kCapRadius });
            }
            // Bot semicircle: from left side bottom (angle π) ccw to right (2π).
            for (int i = 0; i <= kArcSegs; ++i) {
                const float a = Pi + (float)i / (float)kArcSegs * Pi;
                pts.push_back({ pos.x + std::cos(a) * kCapRadius,
                                pos.y - bH + std::sin(a) * kCapRadius });
            }
            Debug::DrawPolyline(pts.data(), pts.size(), cyan, 0.06f, /*closed=*/true);
        } else {
            Debug::DrawBox({ res.position.x - kBodyHalf, res.position.y - kBodyHalf,
                             kBodyHalf * 2.0f, kBodyHalf * 2.0f },
                           shapeCol, 0.04f);
        }
        // Вектор скорости.
        if (velocity.x != 0.0f || velocity.y != 0.0f) {
            Debug::DrawArrow(res.position,
                             { res.position.x + velocity.x * 0.15f,
                               res.position.y + velocity.y * 0.15f },
                             { 1, 1, 0.2f, 0.9f }, 0.04f);
        }

        // --- триггерим TileBehavior при смене клетки ---
        int tx, ty;
        map->WorldToGrid(res.position, tx, ty);
        if (tx != lastTx || ty != lastTy) {
            if (lastTx != -9999) map->NotifyExit(lastTx, lastTy, this);
            map->NotifyEnter(tx, ty, this);
            lastTx = tx; lastTy = ty;
        }
    }
};

// --- Behavior impl (после Player, нужен полный тип) ------------------------
void SpikeBehavior::OnEnter(Tilemap& /*m*/, int /*tx*/, int /*ty*/, GameObject* other) {
    if (auto* p = dynamic_cast<Player*>(other)) p->Die();
}
void SpringBehavior::OnEnter(Tilemap& /*m*/, int /*tx*/, int /*ty*/, GameObject* other) {
    if (auto* p = dynamic_cast<Player*>(other)) p->Bounce();
}
void CoinBehavior::OnEnter(Tilemap& /*m*/, int tx, int ty, GameObject* other) {
    if (auto* p = dynamic_cast<Player*>(other)) p->CoinPicked(tx, ty);
}

// --- CameraFollow через Mathf::SmoothDamp ----------------------------------
class CameraFollow : public GameObject {
public:
    Player* target = nullptr;
    Camera* cam    = nullptr;
    Vec2    vel{ 0, 0 };

    // LateUpdate - после ВСЕХ OnUpdate, т.е. Player уже сдвинулся в этом
    // кадре. Иначе камера читала бы позицию "с прошлого кадра" и отставала.
    void OnLateUpdate(float dt) override {
        if (!target || !cam) return;
        Vec2 tgt  = target->transform.position();
        Vec2 cur  = cam->Position();
        cur.x = Mathf::SmoothDamp(cur.x, tgt.x, vel.x, 0.15f, dt);
        cur.y = Mathf::SmoothDamp(cur.y, tgt.y + 2.0f, vel.y, 0.15f, dt);
        cam->SetPosition(cur);
    }
};

// --- Scene -----------------------------------------------------------------

class TilemapScene : public Scene {
public:
    void OnLoad() override {
        // Камера
        auto* camGO = Instantiate<GameObject>();
        auto* cam = camGO->AddComponent<Camera>(14.0f);
        cam->backgroundColor = { 0.15f, 0.17f, 0.22f, 1.0f };
        cam->MakeMain();

        // Tileset
        auto ts = std::make_shared<Tileset>();
        ts->atlas    = MakeDemoAtlas();
        ts->tileSize = 1.0f;

        ts->DefineFromGrid(TILE_GROUND, 0, 0, 16, /*solid=*/true);
        ts->DefineFromGrid(TILE_SPIKE,  1, 0, 16, /*solid=*/false,
                            std::make_shared<SpikeBehavior>());
        ts->DefineFromGrid(TILE_SPRING, 2, 0, 16, /*solid=*/false,
                            std::make_shared<SpringBehavior>());
        ts->DefineFromGrid(TILE_COIN,   3, 0, 16, /*solid=*/false,
                            std::make_shared<CoinBehavior>());
        // Склоны: collision-форма через TileShape (capsule/AABB плавно
        // поднимаются и спускаются, см. горку справа от шипов).
        ts->DefineFromGrid(TILE_SLOPE_R, 4, 0, 16, /*solid=*/true, nullptr, 0,
                            TileShape::SlopeUpRight);
        ts->DefineFromGrid(TILE_SLOPE_L, 5, 0, 16, /*solid=*/true, nullptr, 0,
                            TileShape::SlopeUpLeft);

        // Tilemap - уровень 20×10 (ground по низу, монеты, шипы, пружина).
        auto* map = Instantiate<Tilemap>(ts);
        // Solid-тайлы видны PhysicsWorld'у (Physics::SweepCapsule/SweepAABB,
        // KinematicBody2D) через TilemapCollider - Unity-style.
        map->AddComponent<TilemapCollider>();
        // row 0 = верх в LoadFromGrid
        map->LoadFromGrid({
            // 0             5             10             15             19
            {1,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,1},  // y=9
            {1,0,0,0,0, 0,0,0,4,0, 0,4,0,0,0, 0,0,0,0,1},  // y=8  coins
            {1,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,1},  // y=7
            {1,0,0,4,0, 0,0,0,0,0, 0,0,0,0,4, 0,0,0,0,1},  // y=6
            {1,0,0,0,0, 0,0,1,1,1, 1,0,0,0,0, 0,0,0,0,1},  // y=5  платформа
            {1,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,1,1,0,1},  // y=4  платформа2
            {1,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,1},  // y=3
            {1,0,0,0,0, 3,0,0,0,0, 0,0,0,0,0, 0,0,3,0,1},  // y=2  пружины
            {1,0,0,0,0, 1,0,0,0,0, 0,2,2,5,1, 1,6,1,0,1},  // y=1  шипы+горка из склонов
            {1,1,1,1,1, 1,1,1,1,1, 1,1,1,1,1, 1,1,1,1,1},  // y=0  пол
        });

        // Игрок
        auto* player = Instantiate<Player>();
        player->map = map;
        player->transform.SetPosition(player->spawnPos);

        // Камера-фолловер
        auto* follow = Instantiate<CameraFollow>();
        follow->target = player;
        follow->cam    = cam;
        cam->SetPosition(Vec2(player->transform.position()));
    }
};

class Game : public Application {
public:
    Game() : Application({ "Fire2D - Tilemap Demo (WASD + Space, шипы/пружины/монеты)", 1280, 720 }) {}
    void OnInit() override { LoadScene(std::make_unique<TilemapScene>()); }
};

int main(int, char**) { Game{}.Run(); }
