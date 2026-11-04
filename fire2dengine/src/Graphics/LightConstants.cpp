// Глобальный UBO освещения сцены (binding 3). Один на процесс, ~1 КБ;
// Scene::Render заливает его перед проходами каждой камеры.

#include "Fire2D/Graphics/LightConstants.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/Core/Log.h"

#include <memory>

namespace Fire2D::Graphics {

namespace {
    std::unique_ptr<RHI::IBuffer> g_LightUbo;
}

RHI::IBuffer* LightConstantsUbo() {
    if (g_LightUbo) return g_LightUbo.get();

    auto* device = CurrentDevice();
    if (!device) return nullptr;

    const LightConstantsLayout empty{};
    RHI::BufferDesc d{};
    d.usage       = RHI::BufferUsage::Uniform;
    d.access      = RHI::BufferAccess::Dynamic;
    d.size        = sizeof(LightConstantsLayout);
    d.initialData = &empty;
    d.debugName   = "LightConstants";
    g_LightUbo = device->CreateBuffer(d);
    if (!g_LightUbo) {
        FIRE2D_ERROR("LightConstantsUbo: failed to create UBO");
        return nullptr;
    }
    device->BindUniformBuffer(kLightConstantsBinding, g_LightUbo.get());
    return g_LightUbo.get();
}

void UploadLightConstants(const LightConstantsLayout& data) {
    auto* device = CurrentDevice();
    auto* ubo    = LightConstantsUbo();
    if (!device || !ubo) return;
    ubo->Update(&data, sizeof data, 0);
    device->BindUniformBuffer(kLightConstantsBinding, ubo);
}

void ResetLightConstantsUbo() {
    g_LightUbo.reset();
}

} // namespace Fire2D::Graphics
