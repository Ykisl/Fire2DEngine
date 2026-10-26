// Глобальный UBO для built-in матриц и камеры.
//
// Один на процесс. Создаётся лениво в EngineConstantsUbo() при первом
// обращении. Хранится как std::unique_ptr<RHI::IBuffer>; ResetEngineConstantsUbo
// освобождает его (для smooth shutdown или device-loss).

#include "Fire2D/Graphics/EngineConstants.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/Core/Log.h"

#include <memory>

namespace Fire2D::Graphics {

namespace {
    std::unique_ptr<RHI::IBuffer> g_EngineUbo;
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

} // namespace Fire2D::Graphics
