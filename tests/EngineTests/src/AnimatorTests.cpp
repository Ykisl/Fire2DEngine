// Animator FSM: states, predicate transitions, any-state, Trigger auto-reset.
// Driven directly (OnStart + OnUpdate); needs sibling SpriteAnimator.
#include "TestHarness.h"
#include "Suites.h"
#include <Fire2D/Scene/Animator.h>
#include <Fire2D/Scene/SpriteAnimator.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Graphics/SpriteAnimation.h>

using namespace Fire2D;
using Graphics::SpriteAnimation;

void RunAnimatorTests() {
    Test::Suite s("Animator");

    GameObject go;
    go.AddComponent<SpriteAnimator>();          // required sibling
    auto* fsm = go.AddComponent<Animator>();

    auto idle = SpriteAnimation::FromNames({ "idle" }, 1.0f);
    auto walk = SpriteAnimation::FromNames({ "walk" }, 1.0f);
    auto jump = SpriteAnimation::FromNames({ "jump" }, 1.0f);
    fsm->AddState("idle", idle);
    fsm->AddState("walk", walk);
    fsm->AddState("jump", jump);
    fsm->SetDefaultState("idle");

    fsm->AddTransition("idle", "walk",
        [](const Animator& a) { return a.GetFloat("speed") > 0.1f; });
    fsm->AddTransition("walk", "idle",
        [](const Animator& a) { return a.GetFloat("speed") <= 0.1f; });
    // any-state -> jump on trigger
    fsm->AddTransition("", "jump",
        [](const Animator& a) { return a.GetTrigger("jump"); });

    fsm->OnStart();
    CHECK(fsm->CurrentState() == "idle");        // default

    // idle -> walk on param
    fsm->SetFloat("speed", 1.0f);
    fsm->OnUpdate(0.016f);
    CHECK(fsm->CurrentState() == "walk");

    // walk -> idle when param drops
    fsm->SetFloat("speed", 0.0f);
    fsm->OnUpdate(0.016f);
    CHECK(fsm->CurrentState() == "idle");

    // no transition while condition false
    fsm->OnUpdate(0.016f);
    CHECK(fsm->CurrentState() == "idle");

    // any-state trigger -> jump, trigger auto-consumed
    fsm->SetTrigger("jump");
    CHECK(fsm->GetTrigger("jump"));
    fsm->OnUpdate(0.016f);
    CHECK(fsm->CurrentState() == "jump");
    CHECK(!fsm->GetTrigger("jump"));             // consumed

    // Play forces state without transition eval
    fsm->Play("walk");
    CHECK(fsm->CurrentState() == "walk");

    // unset param getter returns default 0
    CHECK(fsm->GetFloat("nonexistent") == 0.0f);
}
