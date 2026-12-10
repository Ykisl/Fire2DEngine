// KinematicDemo - KinematicBody2D + BoxCollider тайлы (без Tilemap).
// Playground-уровень для теста KinematicBody2D + SweepAABB. Слева направо:
//   (A) высокая mesa со ступенчатым подъёмом
//   (B) длинная стартовая полоса с low-ceiling туннелем (пригнуть прыжок)
//   (C) пропасть со степпинг-падами
//   (D) средняя плаза + ступеньки вверх (альтернативный путь)
//   (E) corner-snag стресс-тест (3-tile ledge с углом)
//   (F) большая яма с lower-bridge + плавающие платформы
//   (G) лестница вниз (preserved corner-stress)
//   (H) нижний run + hitWall стенка
//   (I) climb-back на верхнюю палубу
//   (J) высокие платформы (хоп)
//   (K) граничная стена справа
// Stress-тесты (E/G/H) preserved - corner-snag в SweepAABB не должен
// проявляться ни при каких subframe-phases.
//
// Управление:
//   A/D или стрелки - движение
//   Space            - прыжок
//   R                - reset
//   F                - toggle debug overlay (AABB игрока + tile bounds + текст)
//   I                - toggle render interpolation
//   F11              - toggle exclusive fullscreen

#include <Fire2D/Fire2D.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

constexpr float kTile        = 1.0f;
constexpr float kPlayerHX    = 0.4f;
constexpr float kPlayerHY    = 0.5f;
constexpr float kRunSpeed    = 7.0f;
constexpr float kJumpSpeed   = 12.0f;
constexpr float kGravity     = 28.0f;
constexpr float kGroundStick = 2.0f;       // velocity.y когда grounded - против мерцания

bool g_DebugOverlay = true;

// --- Простой gradient-fill texture для визуала тайла -----------------------
std::shared_ptr<Graphics::Texture> MakeTileTex() {
    constexpr int N = 32;
    std::vector<uint32_t> px(N * N);
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const bool edge   = (x == 0 || y == 0 || x == N - 1 || y == N - 1);
            const bool grid   = ((x + y) & 3) == 0;
            uint32_t c = 0xFF607888u;
            if (grid)  c = 0xFF506878u;
            if (edge)  c = 0xFF2C3848u;
            px[y * N + x] = c;
        }
    }
    return Graphics::Texture::FromPixels(px.data(), N, N, RHI::PixelFormat::RGBA8, Graphics::TextureOptions{});
}

std::shared_ptr<Graphics::Texture> MakePlayerTex() {
    constexpr int W = 32, H = 40;
    std::vector<uint32_t> px(W * H);
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const bool edge = (x < 2 || y < 2 || x > W - 3 || y > H - 3);
            // Простой "глаз" - белый кружок в верхней половине.
            const float ex = (x - W * 0.6f);
            const float ey = (y - H * 0.32f);
            const bool eye = (ex * ex + ey * ey) < 16.0f;
            uint32_t c = 0xFFEC6F3Cu;
            if (eye)  c = 0xFFF8F8F8u;
            if (edge) c = 0xFF441A0Au;
            px[y * W + x] = c;
        }
    }
    return Graphics::Texture::FromPixels(px.data(), W, H, RHI::PixelFormat::RGBA8, Graphics::TextureOptions{});
}

// --- Statics ---------------------------------------------------------------

// Один тайл = GameObject с BoxCollider. Намеренно НЕ используем Tilemap, чтобы
// движение шло через PhysicsWorld::SweepAABB (path 2 в KinematicBody2D).
class Tile : public GameObject {
public:
    Tile(Vec2 pos, std::shared_ptr<Graphics::Texture> tex)
        : m_Pos(pos), m_Tex(std::move(tex)) {}

    void OnInit() override {
        transform.SetPosition(m_Pos);
        auto* sr = AddComponent<SpriteRenderer>();
        sr->SetTexture(m_Tex);
        sr->size    = { kTile, kTile };

        auto* col = AddComponent<BoxCollider>(Vec2{ kTile, kTile });
        col->isTrigger = false;
        col->friction  = 0.0f;
    }

private:
    Vec2 m_Pos;
    std::shared_ptr<Graphics::Texture> m_Tex;
};

// --- Player ----------------------------------------------------------------

class Player : public GameObject {
public:
    Player(Vec2 spawn) : m_Spawn(spawn) {}

    void OnInit() override {
        transform.SetPosition(m_Spawn);
        auto* sr = AddComponent<SpriteRenderer>();
        sr->SetTexture(MakePlayerTex());
        sr->size    = { kPlayerHX * 2.0f, kPlayerHY * 2.0f };

        auto* col = AddComponent<BoxCollider>(Vec2{ kPlayerHX * 2.0f, kPlayerHY * 2.0f });
        col->isTrigger = false;
        col->friction  = 0.0f;

        m_Body = AddComponent<KinematicBody2D>();
        // tilemap НЕ ставим - пойдёт через SweepAABB.
        m_Body->halfSize = { kPlayerHX, kPlayerHY };
        // Включаем render-time interpolation - body двигается в OnFixedUpdate
        // на 60 Гц, без интерполяции на vsync slip'е было бы staircase.
        m_Body->interpolation = BodyInterpolation::Interpolate;
    }

    void OnUpdate(float /*dt*/) override {
        // OnUpdate - latch input events для следующего fixed step'а. Реальное
        // движение (gravity/jump/velocity-apply) идёт в OnFixedUpdate, чтобы
        // получить детерминированную интеграцию + render interpolation.
        if (Input::IsKeyPressed(Input::Key::Space))  m_JumpPressed  = true;
        if (Input::IsKeyPressed(Input::Key::R))      m_ResetPressed = true;
        if (Input::IsKeyPressed(Input::Key::F))      g_DebugOverlay = !g_DebugOverlay;
        // I - toggle render interpolation. None ↔ Interpolate без glitch'ей:
        // body снапшотит prev в каждом OnFixedUpdate, так что на след. кадре
        // после включения lerp уже корректный.
        if (Input::IsKeyPressed(Input::Key::I) && m_Body) {
            m_Body->interpolation = (m_Body->interpolation == BodyInterpolation::None)
                ? BodyInterpolation::Interpolate
                : BodyInterpolation::None;
        }
        // F11 - toggle exclusive fullscreen. DWM compositor обходится (no
        // present-pacing variance) - главный честный тест для tile jitter'а.
        if (Input::IsKeyPressed(Input::Key::F11)) {
            if (auto* app = GetScene()->GetApplication()) {
                auto& w = *app->GetWindowGraphicsOutput();
                w.SetFullscreen(!w.IsFullscreen());
            }
        }
    }

    BodyInterpolation InterpolationMode() const {
        return m_Body ? m_Body->interpolation : BodyInterpolation::None;
    }

    void OnFixedUpdate(float dt) override {
        float h = 0.0f;
        if (Input::IsKeyDown(Input::Key::A) || Input::IsKeyDown(Input::Key::Left))  h -= 1.0f;
        if (Input::IsKeyDown(Input::Key::D) || Input::IsKeyDown(Input::Key::Right)) h += 1.0f;
        m_Body->velocity.x = h * kRunSpeed;

        // Vertical: gravity + ground stick + jump (jump через latch'нутый флаг).
        const bool grounded = m_Body->IsOnFloor();
        if (grounded && m_Body->velocity.y <= 0.0f) {
            m_Body->velocity.y = -kGroundStick;
        } else {
            m_Body->velocity.y -= kGravity * dt;
        }
        if (grounded && m_JumpPressed) {
            m_Body->velocity.y = kJumpSpeed;
        }
        m_JumpPressed = false;  // consume

        if (!grounded && m_PrevGrounded) m_LastAirSpeedX = m_Body->velocity.x;
        m_PrevGrounded = grounded;

        if (m_ResetPressed || transform.position().y < -10.0f) {
            transform.SetPosition(m_Spawn);
            // Body's prev snapshot будет в начале следующего OnFixedUpdate
            // (KinematicBody2D снапшотит свой m_PrevPos = transform.position()
            // в начале каждого OnFixedUpdate'а). Поэтому небольшое визуальное
            // lerp возможно на 1 кадре после reset'а - функционально незначимо.
            m_Body->velocity = { 0.0f, 0.0f };
            m_ResetPressed = false;
        }
    }

    void OnLateUpdate(float) override {
        if (!g_DebugOverlay) return;

        // Render-time position через GameObject::RenderPosition - это
        // спрашивает components (KinematicBody2D) есть ли interpolation
        // override. Получаем ту же позицию что SpriteBatch использует для
        // спрайта - debug-бокс совпадает с рендерящимся sprite'ом.
        const float alpha = Graphics::RenderAlpha();
        const Vec2  p = RenderPosition(alpha);

        // Player AABB outline.
        const Color airborne = m_Body->IsOnFloor()
            ? Color{ 0.4f, 1.0f, 0.4f, 1.0f }
            : Color{ 1.0f, 0.4f, 0.4f, 1.0f };
        Debug::DrawBox(Rect{ p.x - kPlayerHX, p.y - kPlayerHY,
                              kPlayerHX * 2.0f, kPlayerHY * 2.0f },
                       airborne, 0.04f);

        // Velocity vector.
        const Vec2 v = m_Body->velocity;
        Debug::DrawArrow(p, { p.x + v.x * 0.1f, p.y + v.y * 0.1f },
                         { 1.0f, 1.0f, 0.2f, 1.0f });

        // Wall hit indicator.
        if (m_Body->IsOnWall()) {
            Debug::DrawCross(p, 0.25f, { 1.0f, 0.2f, 0.2f, 1.0f });
        }
    }

    float LastAirSpeedX() const { return m_LastAirSpeedX; }
    Vec2  Velocity()     const  { return m_Body ? m_Body->velocity : Vec2{}; }
    bool  Grounded()     const  { return m_Body && m_Body->IsOnFloor(); }
    bool  WallHit()      const  { return m_Body && m_Body->IsOnWall();  }

private:
    Vec2 m_Spawn;
    KinematicBody2D* m_Body = nullptr;
    bool  m_PrevGrounded   = false;
    bool  m_JumpPressed    = false;
    bool  m_ResetPressed   = false;
    float m_LastAirSpeedX  = 0.0f;
};

// --- HUD camera-follow + telemetry text ------------------------------------

class CameraRig : public GameObject {
public:
    CameraRig(Player* p) : m_Player(p) {}

    void OnInit() override {
        auto* cam = AddComponent<Camera>(11.0f);
        cam->backgroundColor = { 0.10f, 0.12f, 0.16f, 1.0f };  // фон экрана
        cam->MakeMain();
        m_Cam = cam;
        if (m_Player) {
            const Vec2 t = m_Player->transform.position();
            m_Cam->SetPosition(Vec2{ t.x, t.y + 1.0f });
        }
    }

    void OnLateUpdate(float /*dt*/) override {
        if (!m_Player || !m_Cam) return;
        // SmoothDamp с raw dt вносит jitter в tile rendering: при variance
        // 16-17ms dt → exponential smoother даёт чуть разный output каждый
        // кадр, даже на идеально smooth player.RenderPosition. Time::
        // SmoothDeltaTime() - snapped dt (см. Application::Frame), который
        // снимает ±0.5ms vsync slip.
        const float dt    = Time::SmoothDeltaTime();
        const float alpha = Graphics::RenderAlpha();
        const Vec2  tgt   = m_Player->RenderPosition(alpha);
        Vec2 cur = m_Cam->Position();
        cur.x = Mathf::SmoothDamp(cur.x, tgt.x,        m_CamVel.x, 0.15f, dt);
        cur.y = Mathf::SmoothDamp(cur.y, tgt.y + 1.0f, m_CamVel.y, 0.15f, dt);
        m_Cam->SetPosition(cur);
    }

private:
    Player* m_Player = nullptr;
    Camera* m_Cam    = nullptr;
    Vec2    m_CamVel { 0.0f, 0.0f };
};

class TelemetryOverlay : public GameObject {
public:
    static constexpr int   kHistory      = 240; // ~4 сек @ 60fps - длина графика
    static constexpr float kStutterThres = 1.0f / 45.0f; // > 22.2ms = считаем stutter

    TelemetryOverlay(Player* p) : m_Player(p) {
        m_DtHistory.fill(1.0f / 60.0f);
    }

    void OnUpdate(float dt) override {
        if (!m_Player) return;

        // 1-секундное окно - average, min/worst-frame, stutter count.
        // Это honest метрики: EMA сглаживала бы 1-2 frame drops в среднем,
        // а 1-сек окно показывает реальные потери.
        m_WindowTime    += dt;
        m_WindowFrames  += 1;
        m_WindowMaxDt    = std::max(m_WindowMaxDt, dt);
        if (dt > kStutterThres) m_WindowStutter += 1;

        if (m_WindowTime >= 1.0f) {
            m_DispAvgFps    = m_WindowFrames / m_WindowTime;
            m_DispMinFps    = 1.0f / std::max(m_WindowMaxDt, 1e-6f);
            m_DispWorstMs   = m_WindowMaxDt * 1000.0f;
            m_DispStutters  = m_WindowStutter;
            m_WindowTime    = 0.0f;
            m_WindowFrames  = 0;
            m_WindowMaxDt   = 0.0f;
            m_WindowStutter = 0;
        }

        // Frame-time history для графика (ring buffer).
        m_DtHistory[m_HistHead] = dt;
        m_HistHead = (m_HistHead + 1) % kHistory;

        // Title - компактный read-out.
        const Vec2  v       = m_Player->Velocity();
        const float lastAir = m_Player->LastAirSpeedX();
        char buf[384];
        std::snprintf(buf, sizeof(buf),
            "fps avg=%5.1f min=%4.1f (worst %4.1fms, stutters/s=%d) | vel=(%6.2f,%6.2f) gnd=%d wall=%d | interp=%s | WASD+Space R=reset F=overlay I=interp",
            m_DispAvgFps, m_DispMinFps, m_DispWorstMs, m_DispStutters,
            v.x, v.y, m_Player->Grounded() ? 1 : 0,
            m_Player->WallHit() ? 1 : 0,
            m_Player->InterpolationMode() == BodyInterpolation::Interpolate ? "ON " : "off");
        (void)lastAir;
        if (auto* app = GetScene()->GetApplication()) {
            app->GetWindowGraphicsOutput()->SetTitle(buf);
        }
    }

    void OnLateUpdate(float) override {
        if (!g_DebugOverlay) return;

        // Frame-time oscilloscope в правом-верхнем углу видимой области.
        // Каждая полоска - один кадр; высота ∝ dt; красная если > kStutterThres.
        auto* cam = Graphics::MainCamera();
        if (!cam) return;
        const Rect view = cam->VisibleWorldBounds();

        // Размер графика в world units: ширина = 4 (под kHistory=240 это
        // 4 единицы), высота = 0.8. Anchored к правому-верхнему углу.
        const float gW = 4.0f, gH = 0.8f;
        const float gx0 = view.Right() - gW - 0.3f;
        const float gy0 = view.Top()   - gH - 0.3f;

        // Фон - полупрозрачный.
        Debug::DrawBox(Rect{ gx0, gy0, gW, gH },
                       Color{ 0.2f, 0.2f, 0.2f, 0.5f }, 0.02f);

        // Reference линии: 16.67ms (60fps) и 33.3ms (30fps).
        const float dt_max_scale = 0.04f;  // 25fps пик
        auto yForDt = [&](float dt) {
            return gy0 + Clamp(dt / dt_max_scale, 0.0f, 1.0f) * gH;
        };
        Debug::DrawLine({ gx0,        yForDt(1.0f/60.0f) },
                        { gx0 + gW,   yForDt(1.0f/60.0f) },
                        Color{ 0.4f, 0.8f, 0.4f, 0.5f }, 0.015f);
        Debug::DrawLine({ gx0,        yForDt(1.0f/30.0f) },
                        { gx0 + gW,   yForDt(1.0f/30.0f) },
                        Color{ 0.8f, 0.4f, 0.4f, 0.5f }, 0.015f);

        // Полоски кадров - от head (старейший) к head-1 (свежайший слева→направо).
        const float barW = gW / float(kHistory);
        for (int i = 0; i < kHistory; ++i) {
            const int idx = (m_HistHead + i) % kHistory;
            const float dt = m_DtHistory[idx];
            const float h  = (yForDt(dt) - gy0);
            const Color c = (dt > kStutterThres)
                ? Color{ 1.0f, 0.3f, 0.3f, 0.95f }
                : Color{ 0.4f, 0.8f, 1.0f, 0.85f };
            Debug::DrawBox(Rect{ gx0 + i * barW, gy0, barW * 0.95f, h }, c, 0.0f);
        }
    }

private:
    Player* m_Player = nullptr;

    // 1-секундное окно метрик.
    float m_WindowTime    = 0.0f;
    int   m_WindowFrames  = 0;
    float m_WindowMaxDt   = 0.0f;
    int   m_WindowStutter = 0;

    // Отображаемые значения (обновляются раз в секунду).
    float m_DispAvgFps   = 60.0f;
    float m_DispMinFps   = 60.0f;
    float m_DispWorstMs  = 16.7f;
    int   m_DispStutters = 0;

    // Ring-buffer истории dt для графика.
    std::array<float, kHistory> m_DtHistory{};
    int m_HistHead = 0;
};

// --- Level layout ----------------------------------------------------------

std::unique_ptr<Scene> MakeScene();

class KinematicScene : public Scene {
public:
    void OnLoad() override {
        // 60 Гц physics - matches 60Hz vsync. Per render frame ровно 1 tick,
        // accumulator leftover ≈ 0, alpha ≈ 0 → lerp(prev, cur, 0) = prev.
        // Каждый кадр показывает позицию после одного tick'а - equal motion
        // per render frame, идеально плавно. Выше 60 Гц на 60-Гц мониторе
        // даёт нецелое число tick'ов на кадр (1-2-3 swing из-за dt jitter),
        // alpha начинает прыгать, и interpolation вытаскивает наружу
        // parabolic-error от gravity + sub-pixel шум collision-snap'а.
        // (Имеет смысл поднимать только если render rate ≥ physics rate.)
        Time::SetFixedDeltaTime(1.0f / 60.0f);

        m_TileTex = MakeTileTex();

        auto place = [&](int gx, int gy) {
            // gx,gy - целочисленные tile coords, центр на (gx + 0.5, gy + 0.5) * kTile
            const Vec2 c{ (gx + 0.5f) * kTile, (gy + 0.5f) * kTile };
            Instantiate<Tile>(c, m_TileTex);
        };
        auto row = [&](int x0, int x1, int y) {
            for (int x = x0; x <= x1; ++x) place(x, y);
        };
        auto col = [&](int x, int y0, int y1) {
            for (int y = y0; y <= y1; ++y) place(x, y);
        };
        auto rect = [&](int x0, int x1, int y0, int y1) {
            for (int x = x0; x <= x1; ++x)
                for (int y = y0; y <= y1; ++y) place(x, y);
        };

        // Прыжок (v0=12, g=28): max-height ≈ 2.57 тайла, distance ≈ 6 тайлов.
        // Все вертикальные хопы ≤ 2 тайла, горизонтальные пропасти ≤ 4 тайла.

        // === (A) Far-left mesa: высокий блок + ступенчатый подъём =========
        rect(-40, -36, -1, 4);
        place(-35, 0);
        place(-34, 1);
        place(-33, 2);
        place(-32, 3);  // с (gy=3, top y=4) прыжок на mesa-top (y=5)

        // === (B) Main ground (левая половина) ============================
        row(-35, -15, -1);
        // Low-ceiling tunnel - duck-jump head room (1 тайл просвета).
        row(-26, -20, 2);

        // === (C) Stepping pads через пропасть -14..-10 ===================
        place(-14, 0);
        place(-12, 0);
        place(-10, 0);

        // === (D) Mid plaza ================================================
        row(-9, -3, -1);
        // Rising step climb (alternate route up).
        place(-2, 0);
        place(-1, 1);
        place(0, 2);

        // === (E) Corner-snag stress test (preserved) =====================
        // Игрок разгоняется по этой row'е, на правом конце "падает с угла".
        // Самый частый corner-snag сценарий: gravity creep + uneven X-overlap
        // на subframe phase давал velocity.x = 0 в старом SweepAABB.
        row(0, 2, -1);

        // === (F) Pit + lower bridge + плавающие платформы ================
        row(6, 14, -3);
        row(4, 6, 3);    // высокая платформа над ямой (доступна с ledge-jump)
        row(9, 11, 1);   // средняя над bridge

        // === (G) Лестница вниз (preserved - corner-stress на каждой ступени)
        for (int s = 0; s < 4; ++s) {
            const int x = 17 + s * 2;
            const int y = -4 - s;
            place(x, y);
            place(x + 1, y);
        }

        // === (H) Нижний run + hitWall стенка (preserved) =================
        row(25, 50, -8);
        col(40, -7, -3);  // стенка для проверки hitWall + ceiling-блок

        // === (I) Climb-back-up от нижнего run обратно наверх =============
        place(43, -7);
        place(45, -5);
        place(47, -3);
        row(48, 60, -1);  // upper-right deck

        // === (J) Высокие платформы справа ================================
        row(53, 56, 3);
        row(58, 60, 5);

        // === (K) Граничная стена справа (чтобы игрок не уходил в пустоту)
        col(61, -7, 6);

        // Игрок: спавн над mid plaza, безопасно вдали от low-ceiling.
        auto* player = Instantiate<Player>(Vec2{ -6.0f, 2.0f });
        Instantiate<CameraRig>(player);
        Instantiate<TelemetryOverlay>(player);
    }

    void OnUnload() override {}

private:
    std::shared_ptr<Graphics::Texture> m_TileTex;
};

std::unique_ptr<Scene> MakeScene() {
    return std::make_unique<KinematicScene>();
}

// --- Application -----------------------------------------------------------

class Game : public Application {
public:
    Game() : Application({ "Fire2D - KinematicDemo", 1280, 720 }) {}
    void OnPreInit(WindowDesc& desc) override {
        // Блокируем maximize - на Windows в этом состоянии DWM Multi-Plane
        // Overlay code path вносит micro-jitter в frame pacing. Exclusive
        // fullscreen (F11) и обычное windowed работают нормально.
        desc.allowMaximize = false;
    }
    void OnInit() override { LoadScene(MakeScene()); }
};

} // namespace

int main(int, char**) { Game{}.Run(); return 0; }
