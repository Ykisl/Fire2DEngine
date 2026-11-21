// Volume-система (Unity HDRP/URP Volume framework): смешивание параметров по
// типам, профиль, стек (Reset / Apply / копия), VolumeManager::Evaluate -
// порядок по priority, вес, локальные коробка / шар с blendDistance (поворот,
// масштаб), слои камеры, выключенный объём / объект / override, свой override.

#include "TestHarness.h"
#include "Suites.h"

#include <Fire2D/Graphics/AmbientOcclusion.h>
#include <Fire2D/Graphics/PostProcess/Bloom.h>
#include <Fire2D/Graphics/PostProcess/Tonemapping.h>
#include <Fire2D/Graphics/PostProcess/VolumetricFog.h>
#include <Fire2D/Graphics/Volume/VolumeProfile.h>
#include <Fire2D/Graphics/Volume/VolumeStack.h>
#include <Fire2D/Math/Quat.h>
#include <Fire2D/Math/Vec3.h>
#include <Fire2D/Scene/GameObject.h>
#include <Fire2D/Scene/Scene.h>
#include <Fire2D/Scene/Volume.h>

#include <cmath>
#include <memory>

using namespace Fire2D;
using namespace Fire2D::Graphics;
using Math::Vec3;

namespace {

enum class Mood : uint8_t { Calm, Storm };

// Свой override игры - как Unity custom VolumeComponent.
class Rain final : public VolumeComponent {
public:
    VolumeParameter<float> amount { this, 0.0f };
    VolumeParameter<int>   drops  { this, 10 };
    VolumeParameter<Vec3>  wind   { this, Vec3{ 0.0f, 0.0f, 0.0f } };
    VolumeParameter<Mood>  mood   { this, Mood::Calm };
    VolumeParameter<bool>  thunder { this, false };
    VolumeParameter<Color> tint   { this, Color::White() };

    bool IsActive() const { return amount.value > 0.0f; }
};

const Vec3 kOrigin{ 0.0f, 0.0f, 0.0f };

} // namespace

void RunVolumeTests() {
    Test::Suite suite("Volume");

    // ---------- Смешивание параметров по типам ----------
    {
        CHECK_NEAR(VolumeInterpolate(2.0f, 6.0f, 0.25f), 3.0f, 1e-6f);
        CHECK(VolumeInterpolate(10, 20, 0.55f) == 15);                         // целое - дробная часть отброшена
        CHECK(VolumeInterpolate(false, true, 0.01f) == true);                  // ступенька: любой вес берёт to
        CHECK(VolumeInterpolate(true, false, 0.0f) == true);
        CHECK(VolumeInterpolate(Mood::Calm, Mood::Storm, 0.3f) == Mood::Storm);
        const Vec3 v = VolumeInterpolate(Vec3{ 0, 0, 0 }, Vec3{ 2, 4, 8 }, 0.5f);
        CHECK_NEAR(v.x, 1.0f, 1e-6f); CHECK_NEAR(v.y, 2.0f, 1e-6f); CHECK_NEAR(v.z, 4.0f, 1e-6f);
        const Color c = VolumeInterpolate(Color::Black(), Color::White(), 0.5f);
        CHECK_NEAR(c.r, 0.5f, 1e-6f);
        const HDRColor h = VolumeInterpolate(HDRColor(Color::Black(), 0.0f), HDRColor(Color::White(), 2.0f), 0.5f);
        CHECK_NEAR(h.color.g, 0.5f, 1e-6f);
        CHECK_NEAR(h.intensity, 1.0f, 1e-6f);
    }

    // ---------- Компонент и профиль ----------
    {
        Rain rain;
        CHECK_MSG(rain.Parameters().size() == 6, "parameters register themselves in declaration order");
        CHECK(rain.Parameters()[0] == &rain.amount && rain.Parameters()[5] == &rain.tint);
        CHECK(!rain.AnyOverride());
        rain.amount.Override(0.5f);
        CHECK(rain.amount.overrideState && rain.amount.value == 0.5f && rain.AnyOverride());
        rain.SetAllOverridesTo(false);
        CHECK(!rain.AnyOverride());

        VolumeProfile p;
        CHECK(p.Get<Rain>() == nullptr && !p.Has<Rain>());
        Rain& a = p.Add<Rain>();
        CHECK_MSG(&p.Add<Rain>() == &a && p.Components().size() == 1, "Add of an existing type returns it");
        CHECK(!a.AnyOverride());
        auto& ao = p.Add<AmbientOcclusion>(/*overrides=*/true);
        CHECK_MSG(ao.intensity.overrideState && ao.halfResolution.overrideState, "Add(true) marks all parameters");
        CHECK(p.Get<AmbientOcclusion>() == &ao);
        p.Remove<Rain>();
        CHECK(!p.Has<Rain>() && p.Components().size() == 1);
    }

    // ---------- Стек: значения по умолчанию, Apply, Reset, копия ----------
    {
        VolumeStack s;
        CHECK_MSG(s.Get<Rain>().drops.value == 10 && !s.Get<Rain>().IsActive(), "unknown override - defaults");
        CHECK(!s.Get<Bloom>().IsActive() && !s.Get<AmbientOcclusion>().IsActive() && !s.Get<VolumetricFog>().IsActive());

        VolumeProfile p;
        auto& r = p.Add<Rain>();
        r.amount.Override(1.0f);
        r.drops.Override(30);
        r.mood.Override(Mood::Storm);
        r.tint.value = Color::Red();   // без overrideState - не задаётся
        s.Apply(p, 0.5f);
        const Rain& got = s.Get<Rain>();
        CHECK_NEAR(got.amount.value, 0.5f, 1e-6f);
        CHECK(got.drops.value == 20);
        CHECK(got.mood.value == Mood::Storm);
        CHECK_MSG(got.tint.value.g == 1.0f && !got.tint.overrideState, "a parameter without override keeps its default");
        CHECK_MSG(got.amount.overrideState, "the stack marks parameters a volume set");

        VolumeStack copy = s;
        CHECK_MSG(copy.Get<Rain>().drops.value == 20 && copy.Get<Rain>().amount.overrideState, "copy keeps values");

        s.Apply(p, 1.0f);   // второй объём поверх: до значения профиля
        CHECK_NEAR(s.Get<Rain>().amount.value, 1.0f, 1e-6f);
        s.Reset();
        CHECK_MSG(s.Get<Rain>().amount.value == 0.0f && !s.Get<Rain>().amount.overrideState, "Reset - defaults");
        CHECK_NEAR(copy.Get<Rain>().amount.value, 0.5f, 1e-6f);

        s.Apply(p, 0.0f);
        CHECK_MSG(s.Get<Rain>().amount.value == 0.0f, "weight 0 changes nothing");
        r.active = false;
        s.Apply(p, 1.0f);
        CHECK_MSG(s.Get<Rain>().amount.value == 0.0f, "inactive override is skipped");
    }

    // ---------- VolumeManager: глобальные, priority, вес ----------
    {
        Scene scene;
        auto* low  = Volume::CreateGlobal(scene);
        auto* high = Volume::CreateGlobal(scene);
        low->profile->Add<Rain>().amount.Override(0.2f);
        low->profile->Get<Rain>()->drops.Override(40);
        high->profile->Add<Rain>().amount.Override(0.8f);
        high->priority = 5.0f;
        scene.Update(0.016f);
        CHECK(scene.VolumeMgr().Size() == 2);

        VolumeStack s;
        scene.VolumeMgr().Evaluate(s, kOrigin, RenderLayerMask::Everything());
        CHECK_NEAR(s.Get<Rain>().amount.value, 0.8f, 1e-6f);
        CHECK_MSG(s.Get<Rain>().drops.value == 40, "a parameter the top volume leaves alone comes from below");

        high->weight = 0.5f;
        scene.VolumeMgr().Evaluate(s, kOrigin, RenderLayerMask::Everything());
        CHECK_NEAR(s.Get<Rain>().amount.value, 0.5f, 1e-6f);   // 0.2 -> 0.8 наполовину

        high->priority = -1.0f;   // теперь снизу: low перекрывает его полностью
        scene.VolumeMgr().Evaluate(s, kOrigin, RenderLayerMask::Everything());
        CHECK_NEAR(s.Get<Rain>().amount.value, 0.2f, 1e-6f);

        // Слои: камера без слоя объёма его не видит.
        high->priority = 5.0f;
        high->weight   = 1.0f;
        high->layer    = 3;
        scene.VolumeMgr().Evaluate(s, kOrigin, ~RenderLayerMask{ RenderLayerMask::Bit(3) });
        CHECK_NEAR(s.Get<Rain>().amount.value, 0.2f, 1e-6f);

        // Выключенный компонент / неактивный объект / уничтоженный объём не участвуют.
        high->layer = 0;
        high->SetEnabled(false);
        scene.VolumeMgr().Evaluate(s, kOrigin, RenderLayerMask::Everything());
        CHECK_NEAR(s.Get<Rain>().amount.value, 0.2f, 1e-6f);
        high->SetEnabled(true);
        high->gameObject->SetActive(false);
        scene.VolumeMgr().Evaluate(s, kOrigin, RenderLayerMask::Everything());
        CHECK_NEAR(s.Get<Rain>().amount.value, 0.2f, 1e-6f);
        high->gameObject->SetActive(true);
        scene.VolumeMgr().Evaluate(s, kOrigin, RenderLayerMask::Everything());
        CHECK_NEAR(s.Get<Rain>().amount.value, 0.8f, 1e-6f);
        high->gameObject->Destroy();
        scene.Update(0.016f);
        scene.VolumeMgr().Evaluate(s, kOrigin, RenderLayerMask::Everything());
        CHECK_NEAR(s.Get<Rain>().amount.value, 0.2f, 1e-6f);
        CHECK(scene.VolumeMgr().Size() == 1);

        // Без профиля - ничего.
        low->profile.reset();
        scene.VolumeMgr().Evaluate(s, kOrigin, RenderLayerMask::Everything());
        CHECK(s.Get<Rain>().amount.value == 0.0f);
    }

    // ---------- Локальные объёмы: коробка, шар, blendDistance ----------
    {
        Scene scene;
        auto* box = Volume::CreateBox(scene, Vec3{ 10.0f, 0.0f, 0.0f }, Vec3{ 4.0f, 2.0f, 2.0f }, 2.0f);
        box->profile->Add<Rain>().amount.Override(1.0f);
        scene.Update(0.016f);
        VolumeStack s;
        auto at = [&](Vec3 p) {
            scene.VolumeMgr().Evaluate(s, p, RenderLayerMask::Everything());
            return s.Get<Rain>().amount.value;
        };
        CHECK_NEAR(at(Vec3{ 10.0f, 0.0f, 0.0f }), 1.0f, 1e-6f);    // внутри
        CHECK_NEAR(at(Vec3{ 11.9f, 0.0f, 0.0f }), 1.0f, 1e-6f);    // у грани изнутри
        CHECK_NEAR(at(Vec3{ 13.0f, 0.0f, 0.0f }), 0.5f, 1e-5f);    // 1 м снаружи из 2 м края
        CHECK_NEAR(at(Vec3{ 14.5f, 0.0f, 0.0f }), 0.0f, 1e-6f);    // за краем
        CHECK_NEAR(box->DistanceTo(Vec3{ 13.0f, 2.0f, 0.0f }), std::sqrt(2.0f), 1e-5f);   // до ребра

        // Поворот и масштаб объекта: коробка 4x2x2, повёрнутая на 90 вокруг Y и
        // растянутая вдвое по своей X - вдоль мировой Z от -4 до 4.
        box->gameObject->transform.SetRotation(Math::Quat::AngleAxis(90.0f, Vec3{ 0, 1, 0 }));
        box->gameObject->transform.localScale = { 2.0f, 1.0f, 1.0f };
        CHECK_NEAR(box->DistanceTo(Vec3{ 10.0f, 0.0f, 3.9f }), 0.0f, 1e-5f);
        CHECK_NEAR(box->DistanceTo(Vec3{ 10.0f, 0.0f, 5.0f }), 1.0f, 1e-4f);
        CHECK_NEAR(box->DistanceTo(Vec3{ 12.0f, 0.0f, 0.0f }), 1.0f, 1e-4f);   // поперёк - полуширина 1

        // Без blendDistance снаружи - ноль, внутри - весь вес.
        box->blendDistance = 0.0f;
        box->weight        = 0.7f;
        CHECK_NEAR(box->WeightAt(Vec3{ 10.0f, 0.0f, 0.0f }), 0.7f, 1e-6f);
        CHECK(box->WeightAt(Vec3{ 10.0f, 0.0f, 4.5f }) == 0.0f);

        // Шар: радиус * наибольший масштаб.
        auto* sphereGo = scene.Instantiate<GameObject>();
        sphereGo->transform.localPosition = { -5.0f, 0.0f, 0.0f };
        sphereGo->transform.localScale    = { 1.0f, 3.0f, 1.0f };
        auto* sphere   = sphereGo->AddComponent<Volume>();
        sphere->isGlobal = false;
        sphere->shape    = VolumeShape::Sphere;
        sphere->radius   = 1.0f;
        CHECK_NEAR(sphere->DistanceTo(Vec3{ -5.0f, 2.9f, 0.0f }), 0.0f, 1e-6f);
        CHECK_NEAR(sphere->DistanceTo(Vec3{ -5.0f, 0.0f, 4.0f }), 1.0f, 1e-5f);

        // Глобальный под локальным: локальный с приоритетом перекрывает в своей зоне.
        auto* global = Volume::CreateGlobal(scene);
        global->profile->Add<Rain>().amount.Override(0.25f);
        global->priority = -1.0f;
        box->priority    = 1.0f;
        box->weight      = 1.0f;
        box->blendDistance = 2.0f;
        scene.Update(0.016f);
        CHECK_NEAR(at(Vec3{ 10.0f, 0.0f, 0.0f }), 1.0f, 1e-6f);
        CHECK_NEAR(at(Vec3{ 10.0f, 0.0f, 5.0f }), 0.625f, 1e-4f);   // 0.25 -> 1.0 на половину края
        CHECK_NEAR(at(Vec3{ -40.0f, 0.0f, 0.0f }), 0.25f, 1e-6f);
    }

    // ---------- Override'ы движка: активность ----------
    {
        VolumeProfile p;
        VolumeStack   s;
        auto& fog = p.Add<VolumetricFog>();
        fog.density.Override(0.3f);
        s.Apply(p, 1.0f);
        CHECK_MSG(!s.Get<VolumetricFog>().IsActive(), "fog needs enabled (HDRP Fog.enabled)");
        fog.enabled.Override(true);
        s.Reset();
        s.Apply(p, 0.2f);
        CHECK_MSG(s.Get<VolumetricFog>().IsActive(), "enabled switches on with any weight");
        CHECK_NEAR(s.Get<VolumetricFog>().density.value, 0.12f + (0.3f - 0.12f) * 0.2f, 1e-6f);

        auto& tone = p.Add<Tonemapping>();
        tone.mode.Override(TonemappingMode::AgX);
        p.Add<Bloom>().intensity.Override(0.6f);
        s.Reset();
        s.Apply(p, 1.0f);
        CHECK(s.Get<Tonemapping>().IsActive() && s.Get<Bloom>().IsActive());
        CHECK(s.Get<Bloom>().Settings().intensity == 0.6f && s.Get<Bloom>().Settings().maxIterations == 6);
    }
}
