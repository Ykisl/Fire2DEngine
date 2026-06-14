// SpriteAnimation factories + SpriteAnimator advance (Loop/Once/PingPong/speed).
// Frame-index/time/finished observable без Assets и без device.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Graphics/SpriteAnimation.h>
#include <Fire2D/Scene/SpriteAnimator.h>
#include <Fire2D/Scene/GameObject.h>

using namespace Fire2D;
using Graphics::SpriteAnimation;
using Graphics::AnimationLoopMode;

void RunSpriteAnimTests() {
    Test::Suite s("SpriteAnim");

    // ---------- FromNames / Duration ----------
    auto loop = SpriteAnimation::FromNames({ "a", "b", "c", "d" }, 10.0f, AnimationLoopMode::Loop);
    CHECK_NEAR(loop->Duration(), 0.4, 1e-5);            // 4 * (1/10)

    // ---------- Loop advance + wrap ----------
    {
        GameObject go;
        auto* sa = go.AddComponent<SpriteAnimator>();
        sa->Play(loop);
        CHECK(sa->CurrentFrame() == 0);
        sa->OnUpdate(0.12f); CHECK(sa->CurrentFrame() == 1);
        sa->OnUpdate(0.12f); CHECK(sa->CurrentFrame() == 2);
        sa->OnUpdate(0.12f); CHECK(sa->CurrentFrame() == 3);
        sa->OnUpdate(0.12f); CHECK(sa->CurrentFrame() == 0);   // wrapped
        CHECK(!sa->IsFinished());
    }

    // ---------- Once clamps + finishes ----------
    {
        GameObject go;
        auto* sa = go.AddComponent<SpriteAnimator>();
        auto once = SpriteAnimation::FromNames({ "a", "b" }, 10.0f, AnimationLoopMode::Once);
        sa->Play(once);
        sa->OnUpdate(0.25f);                 // past both frames (0.2 total)
        CHECK(sa->IsFinished());
        CHECK(sa->CurrentFrame() == 1);      // clamped to last
        sa->OnUpdate(0.1f);                  // no-op once finished
        CHECK(sa->CurrentFrame() == 1);
    }

    // ---------- speed scales advance ----------
    {
        GameObject go;
        auto* sa = go.AddComponent<SpriteAnimator>();
        sa->Play(loop);
        sa->speed = 2.0f;
        sa->OnUpdate(0.06f);                 // 0.12 effective -> frame 1
        CHECK(sa->CurrentFrame() == 1);
        sa->Stop();
        CHECK(sa->CurrentFrame() == 0 && !sa->IsFinished());   // reset
    }

    // ---------- PingPong bounces ----------
    {
        GameObject go;
        auto* sa = go.AddComponent<SpriteAnimator>();
        auto pp = SpriteAnimation::FromNames({ "a", "b", "c" }, 10.0f, AnimationLoopMode::PingPong);
        sa->Play(pp);
        sa->OnUpdate(0.12f); CHECK(sa->CurrentFrame() == 1);
        sa->OnUpdate(0.12f); CHECK(sa->CurrentFrame() == 2);
        sa->OnUpdate(0.12f); CHECK(sa->CurrentFrame() == 1);   // reverse
        sa->OnUpdate(0.12f); CHECK(sa->CurrentFrame() == 0);
        CHECK(!sa->IsFinished());            // PingPong never finishes
    }
}
