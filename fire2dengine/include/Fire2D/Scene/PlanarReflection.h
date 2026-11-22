#pragma once

#include "Fire2D/Core/WeakRef.h"
#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/RenderLayerMask.h"
#include "Fire2D/Scene/Component.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Fire2D {

class Camera;
namespace Graphics { class Material; class RenderTexture; }

// Плоское отражение (зеркало, мокрый пол, лужи, вода; как HDRP Planar
// Reflection Probe): камера-двойник под плоскостью объекта рисует сцену в
// текстуру, отражающий материал объекта сэмплит её по экранным UV.
//
//   auto* floor = Instantiate<GameObject>();
//   floor->AddComponent<MeshRenderer>()->material = wetFloorMaterial;   // сэмплит _ReflectionTex
//   floor->AddComponent<PlanarReflection>();
//
// Плоскость - позиция объекта и его transform.up(). Двойник - главная камера,
// отражённая плоскостью (Mat4::Reflection), с косой ближней плоскостью
// (CalculateObliqueMatrix): всё ниже зеркала (и сам отражающий объект)
// отсекается проекцией. Поза - перед отрисовкой (Camera::onPreRender), без
// отставания от главной камеры. Текстура задаётся как textureName материалам
// рендереров объекта, у шейдера которых есть такой sampler; в шейдере:
//   float2 suv = ScreenToTargetUV(ClipToScreenUV(i.clip));   // + искажение рябью
//   float3 refl = _ReflectionTex.Sample(_ReflectionTex_sampler, suv).rgb;
// Двойник - дочерний объект (уничтожается и выключается вместе с этим).
//
// Глянцевое отражение (мокрый асфальт, шероховатый металл):
//   blurLevels   - пирамида <textureName>1..N: каждый уровень вдвое меньше и
//                  размыт (13 выборок) - шейдер выбирает уровень по
//                  шероховатости и размаху размытия;
//   depthTexture - <textureName>Depth (глубина двойника) + <textureName>InvVP0..3
//                  (столбцы обратной ViewProjection двойника) + <textureName>Plane
//                  (плоскость, мир) + <textureName>Params (x - глубина NDC [0,1],
//                  y - число уровней, z/w - размер текстуры): мировая точка
//                  отражённого -> её высота над зеркалом -> размытие растёт с ней
//                  (у кромки контакта чётко, высокие предметы - мягко).
class FIRE2D_EXPORT PlanarReflection : public Component {
public:
    using DisallowMultipleComponent = PlanarReflection;

    float                  resolutionScale = 0.5f;     // доля разрешения главной камеры
    float                  clipPlaneOffset = 0.005f;   // отсечение чуть выше зеркала, мир. ед.
    RenderLayerMask        cullingMask;                // что отражается (дефолт - всё)
    bool                   hdr = true;                 // RGBA16F (яркость > 1 - для bloom)
    std::string            textureName = "_ReflectionTex";
    int                    blurLevels   = 0;           // 0..6: пирамида размытия
    bool                   depthTexture = false;       // глубина + матрица для contact hardening

    const std::shared_ptr<Graphics::RenderTexture>& Texture() const { return m_Texture; }
    Camera* ReflectionCamera() const { return m_Camera.Get(); }
    // Уровень пирамиды размытия 1..blurLevels (вдвое меньше предыдущего), иначе null.
    std::shared_ptr<Graphics::RenderTexture> BlurTexture(int level) const {
        return level >= 1 && level <= int(m_Pyramid.size()) ? m_Pyramid[size_t(level - 1)] : nullptr;
    }

    void OnStart() override;
    void OnLateUpdate(float dt) override;

private:
    void UpdateCamera();      // поза и проекция - из главной камеры этого кадра
    void EnsureTexture();     // размер - от вьюпорта главной камеры
    void AssignToMaterials();
    void BuildPyramid();      // onPostRender двойника: уровни размытия

    WeakRef<Camera>                          m_Camera;   // дочерний объект: его могут уничтожить отдельно
    std::shared_ptr<Graphics::RenderTexture> m_Texture;
    std::vector<std::shared_ptr<Graphics::RenderTexture>> m_Pyramid;
    std::shared_ptr<Graphics::Material>      m_Downsample;
    uint32_t                                 m_W = 0, m_H = 0;
    int                                      m_Levels = 0;
    bool                                     m_Depth  = false;
};

} // namespace Fire2D
