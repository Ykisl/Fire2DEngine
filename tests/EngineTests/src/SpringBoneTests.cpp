// SpringBone - вторичная анимация цепочек без GPU: покой без сил, гравитация,
// immobile (цепь следует за родителем без инерции / с отставанием), предел
// угла и его кривая, поза от анимации (изгибы не складываются), stiffness,
// коллайдер (шар и капсула, в т.ч. повёрнутая), сброс; Quat::FromToRotation.

#include "TestHarness.h"
#include "Suites.h"

#include "Fire2D/Math/Quat.h"
#include "Fire2D/Scene/GameObject.h"
#include "Fire2D/Scene/Scene.h"
#include "Fire2D/Scene/SpringBone.h"
#include "Fire2D/Scene/SpringBoneCollider.h"

#include <cmath>

using namespace Fire2D;
using namespace Fire2D::Math;

namespace {

// Якорь -> корень цепи -> середина -> кончик: горизонтально вдоль +X по 0.5.
struct Rig {
    Scene       scene;
    GameObject* anchor = nullptr;
    GameObject* root   = nullptr;
    GameObject* mid    = nullptr;
    GameObject* tip    = nullptr;
    SpringBone* spring = nullptr;

    Rig() {
        anchor = scene.Instantiate<GameObject>();
        root   = scene.Instantiate<GameObject>();
        mid    = scene.Instantiate<GameObject>();
        tip    = scene.Instantiate<GameObject>();
        root->SetParent(anchor);
        mid->SetParent(root);
        tip->SetParent(mid);
        mid->transform.localPosition = { 0.5f, 0.0f, 0.0f };
        tip->transform.localPosition = { 0.5f, 0.0f, 0.0f };
        spring = root->AddComponent<SpringBone>();
        spring->endpoint = { 0.0f, 0.0f, 0.0f };   // кончик не качается: 2 звена
    }
    void Run(int frames, float dt = 1.0f / 60.0f) {
        for (int i = 0; i < frames; ++i) scene.Update(dt);
    }
    Vec3 Tip() const { return tip->transform.position(); }
};

bool Near(Vec3 a, Vec3 b, float eps) { return Length(a - b) < eps; }

} // namespace

void RunSpringBoneTests() {
    Test::Suite s("SpringBone");

    // ---------- Quat::FromToRotation ----------
    {
        const Vec3 x{ 1, 0, 0 }, y{ 0, 1, 0 };
        CHECK(Near(Quat::FromToRotation(x, y) * x, y, 1e-5f));
        CHECK(Near(Quat::FromToRotation(x, Vec3{ 0, 0, 3 }) * x, Vec3{ 0, 0, 1 }, 1e-5f));   // длина не важна
        CHECK(Near(Quat::FromToRotation(x, Vec3{ -1, 0, 0 }) * x, Vec3{ -1, 0, 0 }, 1e-5f));   // 180
        const Quat id = Quat::FromToRotation(x, x);
        CHECK(std::fabs(id.w - 1.0f) < 1e-6f);
        const Quat zero = Quat::FromToRotation(Vec3{ 0, 0, 0 }, y);
        CHECK(std::fabs(zero.w - 1.0f) < 1e-6f);
    }

    // ---------- Покой без сил: цепь стоит ----------
    {
        Rig r;
        r.Run(60);
        CHECK(Near(r.Tip(), { 1.0f, 0.0f, 0.0f }, 1e-4f));
    }

    // ---------- Гравитация: горизонтальная цепь провисает, длины держатся ----------
    {
        Rig r;
        r.spring->gravity   = 1.0f;
        r.spring->pull      = 0.01f;
        r.spring->stiffness = 0.0f;
        r.spring->momentum  = 0.5f;
        r.Run(240);
        const Vec3 tip = r.Tip();
        CHECK_MSG(tip.y < -0.3f, "gravity bends the chain down");
        CHECK_NEAR(Length(r.mid->transform.position() - r.root->transform.position()), 0.5, 1e-3);
        CHECK_NEAR(Length(tip - r.mid->transform.position()), 0.5, 1e-3);
    }

    // ---------- Предел угла ----------
    {
        Rig r;
        r.spring->gravity   = 2.0f;
        r.spring->pull      = 0.0f;
        r.spring->stiffness = 0.0f;
        r.spring->maxAngle  = 30.0f;
        r.Run(240);
        // Корень отклонён не больше 30 от покоя (+X).
        const Vec3 d = Normalize(r.mid->transform.position() - r.root->transform.position());
        const float angle = std::acos(std::clamp(d.x, -1.0f, 1.0f)) * 57.29578f;
        CHECK_MSG(angle <= 30.5f && angle > 20.0f, "root bone stops at maxAngle");
    }

    // ---------- immobile 1: цепь едет с якорем без инерции ----------
    {
        Rig r;
        r.spring->immobile = 1.0f;
        r.Run(2);
        for (int i = 0; i < 30; ++i) {
            r.anchor->transform.localPosition.y += 0.05f;
            r.anchor->transform.localRotation = Quat::AngleAxis(float(i) * 2.0f, { 0, 0, 1 });
            r.Run(1);
        }
        const Vec3 expected = r.anchor->transform.position()
                            + r.anchor->transform.rotation() * Vec3{ 1.0f, 0.0f, 0.0f };
        CHECK_MSG(Near(r.Tip(), expected, 1e-3f), "immobile 1 - no lag behind the anchor");
    }

    // ---------- immobile 0: цепь отстаёт при рывке якоря, потом возвращается ----------
    {
        Rig r;
        r.spring->immobile  = 0.0f;
        r.spring->pull      = 0.1f;
        r.spring->stiffness = 0.05f;
        r.Run(2);
        r.anchor->transform.localPosition.y = 0.5f;
        r.Run(1);
        CHECK_MSG(r.Tip().y < 0.45f, "inertia: the tip lags after the anchor jumps");
        r.Run(300);
        CHECK_MSG(Near(r.Tip(), { 1.0f, 0.5f, 0.0f }, 0.01f), "returns to the animated pose");
        // Сброс: снова точно в позе.
        r.anchor->transform.localPosition.y = 3.0f;
        r.spring->ResetSimulation();
        r.Run(1);
        CHECK(Near(r.Tip(), { 1.0f, 3.0f, 0.0f }, 1e-4f));
    }

    // ---------- Коллайдер: шар на пути гравитации ----------
    {
        Rig r;
        auto* ball = r.scene.Instantiate<GameObject>();
        ball->transform.localPosition = { 0.75f, -0.35f, 0.0f };
        auto* c = ball->AddComponent<SpringBoneCollider>();
        c->radius = 0.25f;
        r.spring->colliders.push_back(c);
        r.spring->radius    = 0.0f;
        r.spring->gravity   = 1.0f;
        r.spring->pull      = 0.0f;
        r.spring->stiffness = 0.0f;
        r.Run(240);
        CHECK_MSG(Length(r.mid->transform.position() - Vec3{ 0.75f, -0.35f, 0.0f }) >= 0.249f, "joint stays outside the ball");
        CHECK_MSG(Length(r.Tip() - Vec3{ 0.75f, -0.35f, 0.0f }) >= 0.249f, "tip stays outside the ball");
    }

    // ---------- Коллайдер-капсула ----------
    {
        Scene scene;
        auto* go = scene.Instantiate<GameObject>();
        go->transform.localPosition = { 1.0f, 0.0f, 0.0f };
        auto* c   = go->AddComponent<SpringBoneCollider>();
        c->shape  = SpringBoneColliderShape::Capsule;
        c->center = { 0.0f, 0.5f, 0.0f };
        c->radius = 0.1f;
        c->height = 1.2f;   // полная длина: ось от (1,0,0) до (1,1,0) + полусферы
        Vec3 p{ 1.05f, 0.5f, 0.0f };
        CHECK(c->PushOut(p, 0.0f));
        CHECK(Near(p, { 1.1f, 0.5f, 0.0f }, 1e-5f));
        Vec3 outside{ 1.5f, 0.5f, 0.0f };
        CHECK(!c->PushOut(outside, 0.0f));
        Vec3 aboveCap{ 1.0f, 1.05f, 0.0f };   // у верхнего конца - шар
        CHECK(c->PushOut(aboveCap, 0.0f));
        CHECK(Near(aboveCap, { 1.0f, 1.1f, 0.0f }, 1e-5f));
        // Повёрнутая капсула: ось rotation * Y = X.
        c->center   = { 0.0f, 0.0f, 0.0f };
        c->rotation = Quat::AngleAxis(-90.0f, { 0, 0, 1 });
        Vec3 side{ 1.3f, 0.05f, 0.0f };
        CHECK(c->PushOut(side, 0.0f));
        CHECK(Near(side, { 1.3f, 0.1f, 0.0f }, 1e-5f));
    }

    // ---------- Изгибы не складываются: каждое звено - от позы анимации ----------
    {
        Rig r;
        r.spring->gravity   = 2.0f;
        r.spring->pull      = 0.0f;
        r.spring->stiffness = 0.0f;
        r.spring->maxAngle  = 30.0f;
        r.Run(240);
        const Vec3 d = Normalize(r.Tip() - r.mid->transform.position());
        const float angle = std::acos(std::clamp(d.x, -1.0f, 1.0f)) * 57.29578f;
        CHECK_MSG(angle <= 30.5f, "the second bone is limited relative to the animated pose, not to the bent parent");
    }

    // ---------- Кривая предела угла: корень жёстче конца ----------
    {
        Rig r;
        r.spring->gravity       = 2.0f;
        r.spring->pull          = 0.0f;
        r.spring->stiffness     = 0.0f;
        r.spring->maxAngle      = 40.0f;
        r.spring->maxAngleCurve = { { 0.0f, 0.25f }, { 0.5f, 1.0f } };   // корень 10, середина 40
        r.Run(240);
        const Vec3 d0 = Normalize(r.mid->transform.position() - r.root->transform.position());
        const Vec3 d1 = Normalize(r.Tip() - r.mid->transform.position());
        const float a0 = std::acos(std::clamp(d0.x, -1.0f, 1.0f)) * 57.29578f;
        const float a1 = std::acos(std::clamp(d1.x, -1.0f, 1.0f)) * 57.29578f;
        CHECK_MSG(a0 <= 10.5f && a0 > 5.0f, "root uses the curve start (10 degrees)");
        CHECK_MSG(a1 <= 40.5f && a1 > 30.0f, "the next bone uses the curve value at its position (40 degrees)");
    }

    // ---------- stiffness 1: кончик держится в позе ----------
    {
        Rig r;
        r.spring->gravity   = 2.0f;
        r.spring->pull      = 0.0f;
        r.spring->stiffness = 1.0f;
        r.Run(120);
        CHECK(Near(r.Tip(), { 1.0f, 0.0f, 0.0f }, 1e-3f));
    }

    // ---------- Ветвление и ignore ----------
    {
        Rig r;
        auto* extra = r.scene.Instantiate<GameObject>();
        extra->SetParent(r.root);
        extra->transform.localPosition = { 0.0f, 0.5f, 0.0f };
        r.spring->gravity  = 1.0f;
        r.spring->pull     = 0.0f;
        r.spring->stiffness = 0.0f;
        r.spring->ignore.push_back(extra);   // без ignore корень - ветвление и не качался бы
        r.Run(120);
        CHECK_MSG(r.mid->transform.position().y < -0.05f, "ignored branch - root swings");
    }
}
