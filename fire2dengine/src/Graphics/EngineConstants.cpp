// Глобальный UBO для built-in матриц и камеры.
//
// Один на процесс. Создаётся лениво в EngineConstantsUbo() при первом
// обращении. Хранится как std::unique_ptr<RHI::IBuffer>; ResetEngineConstantsUbo
// освобождает его (для smooth shutdown или device-loss).

#include "Fire2D/Graphics/EngineConstants.h"
#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/Core/Log.h"

#include <chrono>
#include <cmath>
#include <memory>

namespace Fire2D::Graphics {

namespace {
    std::unique_ptr<RHI::IBuffer> g_EngineUbo;

    // Глобальное время процесса в секундах. Заполняется в Shader::Bind для UBO
    // path - даёт Unity-style `_Time` готовым к использованию в любом шейдере.
    float GlobalTimeSeconds() {
        using clk = std::chrono::steady_clock;
        static const auto s_Start = clk::now();
        return std::chrono::duration<float>(clk::now() - s_Start).count();
    }
}

RHI::IBuffer* EngineConstantsUbo() {
    if (g_EngineUbo) return g_EngineUbo.get();

    auto* device = CurrentDevice();
    if (!device) return nullptr;

    RHI::BufferDesc d{};
    d.usage       = RHI::BufferUsage::Uniform;
    d.access      = RHI::BufferAccess::Dynamic;
    d.size        = sizeof(EngineConstantsLayout);
    d.initialData = nullptr;
    d.debugName   = "EngineConstants";
    g_EngineUbo = device->CreateBuffer(d);

    if (!g_EngineUbo) {
        FIRE2D_ERROR("EngineConstantsUbo: failed to create UBO");
    }
    return g_EngineUbo.get();
}

void ResetEngineConstantsUbo() {
    g_EngineUbo.reset();
}

EngineConstantsLayout MakeEngineConstants(const BaseCamera& cam) {
    const float t   = GlobalTimeSeconds();
    const float dt  = LastDeltaTime();
    const float sdt = SmoothDeltaTime();
    const float vw  = (float)cam.ViewportWidth();
    const float vh  = (float)cam.ViewportHeight();
    const float invDt  = (dt  > 0.0f) ? 1.0f / dt  : 0.0f;
    const float invSdt = (sdt > 0.0f) ? 1.0f / sdt : 0.0f;
    const float invW   = (vw  > 0.0f) ? 1.0f / vw  : 0.0f;
    const float invH   = (vh  > 0.0f) ? 1.0f / vh  : 0.0f;

    EngineConstantsLayout data;
    data.u_ViewProj   = cam.ViewProjection();
    data.u_View       = cam.View();
    data.u_Projection = cam.Projection();
    data.u_CameraPos  = cam.Position();
    data.u_Time       = { t * 0.05f, t, t * 2.0f, t * 3.0f };
    data.u_DeltaTime  = { dt, invDt, sdt, invSdt };
    data.u_Resolution = { vw, vh, invW, invH };
    data.u_SinTime    = { std::sin(t*0.125f), std::sin(t*0.25f),
                          std::sin(t*0.5f),  std::sin(t) };
    data.u_CosTime    = { std::cos(t*0.125f), std::cos(t*0.25f),
                          std::cos(t*0.5f),  std::cos(t) };
    data.u_InvViewProj = cam.InverseViewProjection();  // screen→world для post-fx
    // 3D-camera built-ins (Phase 1 Unity-like pipeline): оси из поворота
    // камеры (Identity: вперёд -Z, верх +Y); near/far/fov под ortho-проекцией -
    // metadata. Шейдеры, не читающие эти поля, не затронуты.
    const Math::Vec3 camFwd = cam.Forward();
    const Math::Vec3 camUp  = cam.Up();
    data.u_CameraForward    = { camFwd.x, camFwd.y, camFwd.z, 0.0f };
    data.u_CameraUp         = { camUp.x,  camUp.y,  camUp.z,  0.0f };
    data.u_NearFarFovAspect = { cam.nearClipPlane, cam.farClipPlane, cam.fov, cam.Aspect() };
    data.u_Model            = Math::Mat4::Identity();
    data.u_ReceiveShadows   = 1.0f;
    return data;
}

} // namespace Fire2D::Graphics
