// Глобальный UBO для per-call массива Mat4 (GPU instancing, Phase 2).
//
// Один на процесс. Создаётся лениво в InstanceConstantsUbo() при первом
// обращении (когда device уже инициализирован). 64 KB - top-end UBO размер
// на GLES3 (kMaxInstancesPerBatch=1024 Mat4). В отличие от EngineConstants,
// заполнение per-call (не per-frame) - данные пишутся Graphics::DrawMeshInstanced
// перед каждым drawIndexedInstanced.

#include "Fire2D/Graphics/InstanceConstants.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/Core/Log.h"

#include <memory>

namespace Fire2D::Graphics {

namespace {
    std::unique_ptr<RHI::IBuffer> g_InstanceUbo;
}

RHI::IBuffer* InstanceConstantsUbo() {
    if (g_InstanceUbo) return g_InstanceUbo.get();

    auto* device = CurrentDevice();
    if (!device) return nullptr;

    RHI::BufferDesc d{};
    d.usage       = RHI::BufferUsage::Uniform;
    d.access      = RHI::BufferAccess::Dynamic;
    d.size        = sizeof(InstanceConstantsLayout);
    d.initialData = nullptr;
    d.debugName   = "InstanceConstants";
    g_InstanceUbo = device->CreateBuffer(d);

    if (!g_InstanceUbo) {
        FIRE2D_ERROR("InstanceConstantsUbo: failed to create UBO");
    }
    return g_InstanceUbo.get();
}

void ResetInstanceConstantsUbo() {
    g_InstanceUbo.reset();
}

} // namespace Fire2D::Graphics
