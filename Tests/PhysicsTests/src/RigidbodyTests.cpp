// Dynamics solver: gravity integration, restitution, Coulomb friction,
// warm-starting (stack), angular dynamics, auto-inertia, isKinematic.
//
// Допуски щедрые: solver итеративный (Sequential Impulses + Baumgarte),
// точные аналитические значения недостижимы - проверяем порядок величины
// и качественное поведение.

#include "TestUtil.h"

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

constexpr float kDt = 1.0f / 50.0f;   // дефолтный fixed step

struct Body {
    GameObject go;
    Collider*    col = nullptr;
    Rigidbody2D* rb  = nullptr;

    template<typename TCol, typename... Args>
    void Make(PhysicsWorld& world, Vec2 pos, Args&&... args) {
        go.transform.SetPosition(pos);
        col = go.AddComponent<TCol>(std::forward<Args>(args)...);
        col->isTrigger = false;
        rb = go.AddComponent<Rigidbody2D>();
        world.Register(col);
    }
};

struct StaticBox {
    GameObject go;
    BoxCollider* col = nullptr;
    void Make(PhysicsWorld& world, Vec2 pos, Vec2 size) {
        go.transform.SetPosition(pos);
        col = go.AddComponent<BoxCollider>(size);
        col->isTrigger = false;
        world.Register(col);
    }
};

} // namespace

void RunRigidbodyTests() {
    std::printf("=== Rigidbody R1: free fall integration ===\n");
    {
        PhysicsWorld world;
        Body ball;
        ball.Make<CircleCollider>(world, { 0.0f, 100.0f }, 0.5f);
        // 1 секунда падения: v = -g*t = -9.81, y_drop ~ 4.9 (semi-implicit
        // Euler чуть пере-оценивает: y = g*dt^2 * n(n+1)/2).
        for (int i = 0; i < 50; ++i) world.Step(kDt);
        const float v = ball.rb->velocity.y;
        const float y = ball.go.transform.position().y;
        CHECK(std::fabs(v + 9.81f) < 0.1f, "velocity ~ -9.81 after 1s");
        CHECK(std::fabs((100.0f - y) - 5.0f) < 0.2f, "dropped ~5.0 in 1s (semi-implicit)");
    }

    std::printf("=== Rigidbody R2: restitution 0 - no bounce ===\n");
    {
        PhysicsWorld world;
        StaticBox floor;
        floor.Make(world, { 0.0f, -1.0f }, { 40.0f, 2.0f });   // top y=0
        Body ball;
        ball.Make<CircleCollider>(world, { 0.0f, 2.0f }, 0.5f);
        ball.rb->restitution = 0.0f;
        for (int i = 0; i < 150; ++i) world.Step(kDt);
        CHECK(std::fabs(ball.rb->velocity.y) < 0.5f, "e=0: settled (|vy| < 0.5)");
        CHECK(std::fabs(ball.go.transform.position().y - 0.5f) < 0.1f,
              "e=0: rests on floor at radius height");
    }

    std::printf("=== Rigidbody R3: restitution 0.8 - bounces back up ===\n");
    {
        PhysicsWorld world;
        StaticBox floor;
        floor.Make(world, { 0.0f, -1.0f }, { 40.0f, 2.0f });
        Body ball;
        ball.Make<CircleCollider>(world, { 0.0f, 3.0f }, 0.5f);
        ball.rb->restitution = 0.8f;
        // Ждём первый отскок, меряем апекс после него.
        bool bounced = false;
        float apex = 0.0f;
        float prevVy = 0.0f;
        for (int i = 0; i < 300; ++i) {
            world.Step(kDt);
            const float vy = ball.rb->velocity.y;
            if (!bounced && prevVy < -1.0f && vy > 1.0f) bounced = true;
            if (bounced) apex = std::max(apex, ball.go.transform.position().y);
            prevVy = vy;
        }
        // Drop height 2.5 (от 3.0 до contact 0.5). e=0.8 → энергия 0.64 →
        // апекс ~ 0.5 + 2.5*0.64 = 2.1. Допуск широкий.
        CHECK(bounced, "e=0.8: bounced");
        CHECK(apex > 1.4f && apex < 2.7f, "e=0.8: rebound apex in expected range");
    }

    std::printf("=== Rigidbody R4: Coulomb friction stops sliding box ===\n");
    {
        PhysicsWorld world;
        StaticBox floor;
        floor.Make(world, { 0.0f, -1.0f }, { 60.0f, 2.0f });
        floor.col->friction = 0.4f;
        Body box;
        box.Make<BoxCollider>(world, { -10.0f, 0.55f }, Vec2{ 1.0f, 1.0f });
        box.col->friction = 0.4f;
        box.rb->velocity = { 6.0f, 0.0f };
        box.rb->restitution = 0.0f;
        for (int i = 0; i < 300; ++i) world.Step(kDt);
        CHECK(std::fabs(box.rb->velocity.x) < 0.2f, "friction stopped the box");
    }

    std::printf("=== Rigidbody R5: zero friction - box keeps sliding ===\n");
    {
        PhysicsWorld world;
        StaticBox floor;
        floor.Make(world, { 0.0f, -1.0f }, { 200.0f, 2.0f });
        floor.col->friction = 0.0f;   // ice
        Body box;
        box.Make<BoxCollider>(world, { -50.0f, 0.55f }, Vec2{ 1.0f, 1.0f });
        box.col->friction = 0.4f;     // combined sqrt(0 * 0.4) = 0
        box.rb->velocity = { 6.0f, 0.0f };
        box.rb->restitution = 0.0f;
        for (int i = 0; i < 200; ++i) world.Step(kDt);
        CHECK(box.rb->velocity.x > 5.0f, "zero combined friction: keeps sliding");
    }

    std::printf("=== Rigidbody R6: isKinematic ignores gravity ===\n");
    {
        PhysicsWorld world;
        Body box;
        box.Make<BoxCollider>(world, { 0.0f, 5.0f }, Vec2{ 1.0f, 1.0f });
        box.rb->isKinematic = true;
        for (int i = 0; i < 100; ++i) world.Step(kDt);
        CHECK(std::fabs(box.go.transform.position().y - 5.0f) < 1e-3f,
              "kinematic body did not fall");
    }

    std::printf("=== Rigidbody R7: off-center impulse spins the body ===\n");
    {
        PhysicsWorld world;
        Body box;
        box.Make<BoxCollider>(world, { 0.0f, 0.0f }, Vec2{ 2.0f, 1.0f });
        box.rb->useGravity = false;
        // Один Step чтобы auto-inertia вычислилась.
        world.Step(kDt);
        box.rb->ApplyImpulseAt({ 0.0f, 1.0f }, { 1.0f, 0.0f }); // удар в правый край вверх
        CHECK(box.rb->velocity.y > 0.1f, "linear response from impulse");
        CHECK(box.rb->angularVelocity > 0.1f, "angular response from off-center impulse");
    }

    std::printf("=== Rigidbody R8: auto-inertia (circle 1/2 m r^2) ===\n");
    {
        PhysicsWorld world;
        Body ball;
        ball.Make<CircleCollider>(world, { 0.0f, 0.0f }, 0.5f);
        ball.rb->mass = 2.0f;
        ball.rb->useGravity = false;
        world.Step(kDt);   // триггерит RecomputeInertia
        // I = 0.5 * m * r^2 = 0.5 * 2 * 0.25 = 0.25
        CHECK(std::fabs(ball.rb->inertia - 0.25f) < 1e-3f,
              "circle inertia = 0.5*m*r^2");
    }

    std::printf("=== Rigidbody R9: 3-box stack does not collapse ===\n");
    {
        PhysicsWorld world;
        StaticBox floor;
        floor.Make(world, { 0.0f, -1.0f }, { 40.0f, 2.0f });
        Body b1, b2, b3;
        b1.Make<BoxCollider>(world, { 0.0f, 0.55f }, Vec2{ 1.0f, 1.0f });
        b2.Make<BoxCollider>(world, { 0.0f, 1.65f }, Vec2{ 1.0f, 1.0f });
        b3.Make<BoxCollider>(world, { 0.0f, 2.75f }, Vec2{ 1.0f, 1.0f });
        for (Body* b : { &b1, &b2, &b3 }) b->rb->restitution = 0.0f;

        for (int i = 0; i < 300; ++i) world.Step(kDt);

        const float y1 = b1.go.transform.position().y;
        const float y2 = b2.go.transform.position().y;
        const float y3 = b3.go.transform.position().y;
        CHECK(std::fabs(y1 - 0.5f) < 0.15f, "bottom box at rest height");
        CHECK(y2 > y1 + 0.8f, "middle box stacked above bottom");
        CHECK(y3 > y2 + 0.8f, "top box stacked above middle");
        CHECK(std::fabs(b3.go.transform.position().x) < 0.3f,
              "top box did not slide off");
    }
}
