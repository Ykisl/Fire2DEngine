// CameraHelperTests - поза и быстрая настройка камеры.
//
// Покрывает:
//   - Quat::LookRotation: Identity для взгляда -Z, оси, вырожденный up.
//   - Поза BaseCamera: дефолт (0,0,10)/Identity, SetPosition(Vec2) не трогает z,
//     Rotation2D round-trip, Forward/Up/Right.
//   - View(): для поворота вокруг Z совпадает с прежней 2D-формулой, для 3D -
//     с Mat4::LookAt; LookAt ставит цель в центр экрана.
//   - Ортопроекция: глубина симметрично вокруг камеры (камера на z=0 видит
//     контент на z=0), nearClipPlane не участвует.
//   - Set* проекции (градусы <-> fov в радианах), цепочки.
//   - Компонент Camera: поза = transform GameObject'а (чтение и запись),
//     следование за родителем; фабрики ставят камеру на (0,0,10) и делают
//     главной.

#include "TestHarness.h"

#include <Fire2D/Graphics/BaseCamera.h>
#include <Fire2D/Graphics/GraphicsContext.h>
#include <Fire2D/Math/Constants.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/Scene/Camera.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/Scene.h>

#include <cmath>

using namespace Fire2D;
using Graphics::BaseCamera;
using Math::Mat4;
using Math::Quat;
using Math::Vec2;
using Math::Vec3;
using Math::Vec4;

namespace {

bool Finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

void CheckVec3(Vec3 a, Vec3 b, float eps) {
    CHECK_NEAR(a.x, b.x, eps);
    CHECK_NEAR(a.y, b.y, eps);
    CHECK_NEAR(a.z, b.z, eps);
}

// NDC z точки world под камерой (видима при -1 <= z <= 1, GL-конвенция).
float NdcZ(const BaseCamera& cam, Vec3 world) {
    const Vec4 clip = cam.ViewProjection() * Vec4{ world.x, world.y, world.z, 1.0f };
    return clip.z / clip.w;
}

} // namespace

void RunCameraHelperTests() {
    Test::Suite s("CameraHelpers");

    // 1. Quat::LookRotation (соглашение движка: Identity смотрит -Z, верх +Y).
    {
        const Quat id = Quat::LookRotation(Vec3{ 0.0f, 0.0f, -1.0f }, Vec3{ 0.0f, 1.0f, 0.0f });
        CHECK_NEAR(std::fabs(id.w), 1.0f, 1e-6f);
        const Quat q = Quat::LookRotation(Vec3{ 1.0f, 0.0f, 0.0f });
        CheckVec3(q * Vec3{ 0.0f, 0.0f, -1.0f }, Vec3{ 1.0f, 0.0f, 0.0f }, 1e-5f);
        CheckVec3(q * Vec3{ 0.0f, 1.0f, 0.0f }, Vec3{ 0.0f, 1.0f, 0.0f }, 1e-5f);
        const Vec3 f = Math::Normalize(Vec3{ 1.0f, 2.0f, -3.0f });
        const Quat g = Quat::LookRotation(Vec3{ 1.0f, 2.0f, -3.0f });
        CheckVec3(g * Vec3{ 0.0f, 0.0f, -1.0f }, f, 1e-5f);
        const Vec3 gu = g * Vec3{ 0.0f, 1.0f, 0.0f };
        CHECK_NEAR(Math::Dot(gu, f), 0.0f, 1e-5f);
        CHECK(gu.y > 0.0f);
        CHECK_NEAR(g.Length(), 1.0f, 1e-5f);
        // вырожденный up (взгляд строго вниз) - без NaN, базис ортонормальный
        const Quat d = Quat::LookRotation(Vec3{ 0.0f, -1.0f, 0.0f });
        const Vec3 df = d * Vec3{ 0.0f, 0.0f, -1.0f };
        const Vec3 du = d * Vec3{ 0.0f, 1.0f, 0.0f };
        CHECK(Finite(df) && Finite(du));
        CheckVec3(df, Vec3{ 0.0f, -1.0f, 0.0f }, 1e-5f);
        CHECK_NEAR(Math::Dot(du, df), 0.0f, 1e-5f);
        CHECK_NEAR(Math::Length(du), 1.0f, 1e-5f);
    }

    // 2. Поза: дефолт, SetPosition(Vec2) не трогает z, Rotation2D, оси.
    {
        BaseCamera cam;
        CheckVec3(cam.Position(), Vec3{ 0.0f, 0.0f, 10.0f }, 0.0f);
        CheckVec3(cam.Forward(), Vec3{ 0.0f, 0.0f, -1.0f }, 0.0f);
        CheckVec3(cam.Up(), Vec3{ 0.0f, 1.0f, 0.0f }, 0.0f);
        BaseCamera& r = cam.SetPosition(Vec2{ 3.0f, -2.0f });
        CHECK(&r == &cam);
        CheckVec3(cam.Position(), Vec3{ 3.0f, -2.0f, 10.0f }, 0.0f);
        cam.SetPosition(Vec3{ 1.0f, 5.0f, 12.0f });
        CheckVec3(cam.Position(), Vec3{ 1.0f, 5.0f, 12.0f }, 0.0f);
        cam.SetRotation2D(0.7f);
        CHECK_NEAR(cam.Rotation2D(), 0.7f, 1e-5f);
        CheckVec3(cam.Forward(), Vec3{ 0.0f, 0.0f, -1.0f }, 1e-6f);   // 2D-поворот не наклоняет
        CheckVec3(cam.Right(), Vec3{ std::cos(0.7f), std::sin(0.7f), 0.0f }, 1e-5f);
    }

    // 3. View(): поворот вокруг Z - та же матрица, что прежняя 2D-сборка.
    {
        BaseCamera cam(10.0f);
        cam.SetPosition(Vec3{ 4.0f, -3.0f, 10.0f }).SetRotation2D(0.6f);
        const float c = std::cos(-0.6f), sn = std::sin(-0.6f);
        Mat4 old;
        old(0, 0) =  c;  old(0, 1) = sn;
        old(1, 0) = -sn; old(1, 1) = c;
        old(3, 0) = -(c * 4.0f - sn * -3.0f);
        old(3, 1) = -(sn * 4.0f + c * -3.0f);
        old(3, 2) = -10.0f;
        const Mat4 v = cam.View();
        for (int i = 0; i < 16; ++i) CHECK_NEAR(v.m[i], old.m[i], 1e-5f);
    }

    // 4. View() 3D == Mat4::LookAt; LookAt ставит цель в центр экрана.
    {
        BaseCamera cam;
        cam.SetPerspective(60.0f).SetPosition(Vec3{ 0.0f, 5.0f, 10.0f }).LookAt(Vec3{ 0.0f, 0.0f, 0.0f });
        CheckVec3(cam.Forward(), Math::Normalize(Vec3{ 0.0f, -5.0f, -10.0f }), 1e-5f);
        CHECK_NEAR(Math::Dot(cam.Up(), cam.Forward()), 0.0f, 1e-5f);
        CHECK(cam.Up().y > 0.0f);
        const Vec3 p = cam.Position();
        const Mat4 la = Mat4::LookAt(p, p + cam.Forward(), cam.Up());
        const Mat4 v = cam.View();
        for (int i = 0; i < 16; ++i) CHECK_NEAR(v.m[i], la.m[i], 1e-5f);
        cam.SetViewport(800, 600);
        const Vec3 sc = cam.WorldToScreen(Vec3{ 0.0f, 0.0f, 0.0f });
        CHECK_NEAR(sc.x, 400.0f, 1e-2f);
        CHECK_NEAR(sc.y, 300.0f, 1e-2f);
        CHECK_NEAR(sc.z, Math::Length(Vec3{ 0.0f, 5.0f, 10.0f }), 1e-3f);
        cam.LookAt(Vec3{ 4.0f, 1.0f, -3.0f });
        const Vec3 sc2 = cam.WorldToScreen(Vec3{ 4.0f, 1.0f, -3.0f });
        CHECK_NEAR(sc2.x, 400.0f, 1e-2f);
        CHECK_NEAR(sc2.y, 300.0f, 1e-2f);
        // цель = позиция: без изменений
        const Vec3 f0 = cam.Forward();
        cam.LookAt(cam.Position());
        CheckVec3(cam.Forward(), f0, 1e-6f);
    }

    // 5. 2D: позиция камеры - в центре экрана, с поворотом и zoom;
    //    ScreenToWorld <-> WorldToScreen.
    {
        BaseCamera cam(10.0f);
        cam.SetPosition(Vec2{ 7.0f, -4.0f }).SetRotation2D(0.4f);
        cam.zoom = 1.5f;
        cam.SetViewport(800, 600);
        const Vec2 sc = cam.WorldToScreen(Vec2{ 7.0f, -4.0f });
        CHECK_NEAR(sc.x, 400.0f, 1e-3f);
        CHECK_NEAR(sc.y, 300.0f, 1e-3f);
        const Vec2 w = cam.ScreenToWorld(Vec2{ 150.0f, 420.0f });
        const Vec2 back = cam.WorldToScreen(w);
        CHECK_NEAR(back.x, 150.0f, 1e-2f);
        CHECK_NEAR(back.y, 420.0f, 1e-2f);
    }

    // 6. Ортопроекция: глубина симметрично вокруг камеры, near не участвует.
    {
        BaseCamera cam(10.0f);
        cam.SetViewport(800, 600);
        cam.SetPosition(Vec3{ 0.0f, 0.0f, 0.0f });             // камера НА плоскости контента
        const float z0 = NdcZ(cam, Vec3{ 0.0f, 0.0f, 0.0f });
        CHECK(z0 > -1.0f && z0 < 1.0f);                        // видна
        const float zFar  = NdcZ(cam, Vec3{ 0.0f, 0.0f, -999.0f });
        const float zBack = NdcZ(cam, Vec3{ 0.0f, 0.0f,  999.0f });
        CHECK(zFar > -1.0f && zFar < 1.0f);
        CHECK(zBack > -1.0f && zBack < 1.0f);
        CHECK(zFar > z0 && z0 > zBack);                        // дальше по взгляду = глубже
        CHECK(NdcZ(cam, Vec3{ 0.0f, 0.0f, -1001.0f }) > 1.0f); // за far - отсечена
        cam.nearClipPlane = 50.0f;                             // ortho: не влияет
        CHECK_NEAR(NdcZ(cam, Vec3{ 0.0f, 0.0f, 0.0f }), z0, 1e-6f);
    }

    // 7. Set* проекции: градусы -> радианы, near/far, цепочка.
    {
        BaseCamera cam;
        cam.projectionType = BaseCamera::ProjectionType::Perspective;
        CHECK(&cam.SetOrthographic(12.0f) == &cam);
        CHECK(cam.projectionType == BaseCamera::ProjectionType::Orthographic);
        CHECK_NEAR(cam.ViewSize(), 12.0f, 1e-6f);
        cam.SetPerspective(60.0f, 0.5f, 200.0f);
        CHECK(cam.projectionType == BaseCamera::ProjectionType::Perspective);
        CHECK_NEAR(cam.fov, 60.0f * Math::Deg2Rad, 1e-6f);
        CHECK_NEAR(cam.FieldOfView(), 60.0f, 1e-4f);
        CHECK_NEAR(cam.nearClipPlane, 0.5f, 1e-6f);
        CHECK_NEAR(cam.farClipPlane, 200.0f, 1e-6f);
        cam.SetFieldOfView(45.0f);
        CHECK_NEAR(cam.fov, 45.0f * Math::Deg2Rad, 1e-6f);
        BaseCamera d;
        d.SetPerspective(70.0f);
        CHECK_NEAR(d.nearClipPlane, 0.1f, 1e-6f);
        CHECK_NEAR(d.farClipPlane, 1000.0f, 1e-3f);
    }

    // 8. Компонент: поза = transform GameObject'а (чтение и запись).
    {
        Scene scene;
        auto* go  = scene.Instantiate<GameObject>();
        auto* cam = go->AddComponent<Camera>(10.0f);
        CheckVec3(cam->Position(), Vec3{ 0.0f, 0.0f, 0.0f }, 0.0f);   // где объект
        go->transform.SetPosition(Vec3{ 3.0f, 4.0f, 10.0f });
        CheckVec3(cam->Position(), Vec3{ 3.0f, 4.0f, 10.0f }, 1e-6f);
        cam->SetPosition(Vec2{ 1.0f, 2.0f });
        CheckVec3(go->transform.position(), Vec3{ 1.0f, 2.0f, 10.0f }, 1e-6f);
        go->transform.SetRotation2D(0.5f);
        CHECK_NEAR(cam->Rotation2D(), 0.5f, 1e-5f);
        cam->SetRotation2D(-0.3f);
        CHECK_NEAR(go->transform.Rotation2D(), -0.3f, 1e-5f);
        // ортокамера на объекте в начале координат видит контент на z=0
        go->transform.SetPosition(Vec3{ 0.0f, 0.0f, 0.0f });
        cam->SetViewport(640, 480);
        const float z0 = NdcZ(*cam, Vec3{ 0.0f, 0.0f, 0.0f });
        CHECK(z0 > -1.0f && z0 < 1.0f);
    }

    // 9. Компонент - дочерний объект игрока: следует за родителем.
    {
        Scene scene;
        auto* player = scene.Instantiate<GameObject>();
        player->transform.SetPosition(Vec3{ 5.0f, 0.0f, 0.0f });
        auto* rig = scene.Instantiate<GameObject>();
        auto* cam = rig->AddComponent<Camera>(10.0f);
        rig->SetParent(player);
        rig->transform.localPosition = Vec3{ 0.0f, 1.0f, 10.0f };
        CheckVec3(cam->Position(), Vec3{ 5.0f, 1.0f, 10.0f }, 1e-5f);
        player->transform.SetPosition(Vec3{ 8.0f, 0.0f, 0.0f });
        CheckVec3(cam->Position(), Vec3{ 8.0f, 1.0f, 10.0f }, 1e-5f);
        cam->SetViewport(800, 600);
        const Vec2 sc = cam->WorldToScreen(Vec2{ 8.0f, 1.0f });
        CHECK_NEAR(sc.x, 400.0f, 1e-3f);
        CHECK_NEAR(sc.y, 300.0f, 1e-3f);
    }

    // 10. Фабрики: GameObject в сцене, (0,0,10), главная камера, режим/параметры.
    {
        Scene scene;
        Camera* a = Camera::CreateOrthographic(scene, 14.0f);
        CHECK(a != nullptr && a->gameObject != nullptr);
        CHECK(a->gameObject->GetScene() == &scene);
        CHECK(a->gameObject->name == "Camera");
        CHECK(a->IsMain());
        CHECK(a->projectionType == BaseCamera::ProjectionType::Orthographic);
        CHECK_NEAR(a->ViewSize(), 14.0f, 1e-6f);
        CheckVec3(a->gameObject->transform.position(), Vec3{ 0.0f, 0.0f, 10.0f }, 1e-6f);

        Camera* b = Camera::CreatePerspective(scene, 50.0f, 0.2f, 300.0f);
        CHECK(b != nullptr && b != a);
        CHECK(b->IsMain());
        CHECK(!a->IsMain());                              // главная - последняя созданная
        CHECK(b->projectionType == BaseCamera::ProjectionType::Perspective);
        CHECK_NEAR(b->FieldOfView(), 50.0f, 1e-4f);
        CHECK_NEAR(b->nearClipPlane, 0.2f, 1e-6f);
        CHECK_NEAR(b->farClipPlane, 300.0f, 1e-3f);
        CheckVec3(b->Position(), Vec3{ 0.0f, 0.0f, 10.0f }, 1e-6f);
        b->SetPosition(Vec3{ 0.0f, 2.0f, 8.0f }).LookAt(Vec3{ 0.0f, 0.0f, 0.0f });
        CHECK(b->Forward().z < 0.0f && b->Forward().y < 0.0f);
        CHECK(Math::Length(b->gameObject->transform.forward() - b->Forward()) < 1e-5f);   // поворот в transform
    }
    Graphics::SetMainCamera(nullptr);
}
