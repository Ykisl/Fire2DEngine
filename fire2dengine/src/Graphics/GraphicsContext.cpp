#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/BaseCamera.h"   // полное определение BaseCamera
#include "Fire2D/Graphics/InstanceConstants.h"
#include "Fire2D/Graphics/EngineConstants.h"
#include "Fire2D/Graphics/LightConstants.h"
#include "Fire2D/Graphics/ShadowMap.h"
#include "Fire2D/Graphics/AmbientOcclusionRenderer.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/RHI/IBuffer.h"

#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace Fire2D::Graphics {

static RHI::IRenderDevice* s_Device     = nullptr;
static BaseCamera*           s_MainCamera = nullptr;
static float               s_LastDt     = 1.0f / 60.0f; // дефолт чтобы избежать /0 на первом кадре
static float               s_SmoothDt   = 1.0f / 60.0f;

void SetCurrentDevice(RHI::IRenderDevice* d) {
    if (s_Device == d) return;
    // Глобальные ресурсы принадлежат конкретному устройству. Освобождаем
    // их до Shutdown, иначе следующий backend получит ресурсы предыдущего.
    if (s_Device) {
        SetSceneColorTexture(nullptr);
        SetCameraDepthTexture(nullptr);
        SetGlobalTexture(kAmbientOcclusionTextureName, nullptr);
        ResetShadowMaps();
        ResetEngineConstantsUbo();
        ResetInstanceConstantsUbo();
        ResetLightConstantsUbo();
    }
    s_Device = d;
}

RHI::IRenderDevice* CurrentDevice()                         { return s_Device; }
bool IsFeatureSupported(RHI::DeviceFeature f)              { return s_Device && s_Device->IsFeatureSupported(f); }

void      SetMainCamera(BaseCamera* c) { s_MainCamera = c; }
BaseCamera* MainCamera()               { return s_MainCamera; }

static std::shared_ptr<Texture> s_SceneColor;
// Захваты кадра - ещё и глобальные текстуры: материал, не задавший их сам
// (значение по умолчанию из properties), получает текущий захват.
void SetSceneColorTexture(std::shared_ptr<Texture> tex) {
    SetGlobalTexture("_SceneColor", tex);
    s_SceneColor = std::move(tex);
}
const std::shared_ptr<Texture>& SceneColorTexture()     { return s_SceneColor; }

static std::shared_ptr<Texture> s_CameraDepth;
void SetCameraDepthTexture(std::shared_ptr<Texture> tex) {
    SetGlobalTexture("_CameraDepthTexture", tex);
    s_CameraDepth = std::move(tex);
}
const std::shared_ptr<Texture>& CameraDepthTexture()     { return s_CameraDepth; }

void  SetFrameDeltaTime(float dt) {
    if (dt > 0.0f) {
        s_LastDt   = dt;
        // EMA: tau ~10 кадров. Подходит для motion blur / fade-эффектов.
        s_SmoothDt = s_SmoothDt * 0.9f + dt * 0.1f;
    }
}
float LastDeltaTime()   { return s_LastDt; }
float SmoothDeltaTime() { return s_SmoothDt; }

static float s_RenderAlpha = 0.0f;
void  SetRenderAlpha(float a) {
    s_RenderAlpha = a < 0.0f ? 0.0f : (a >= 1.0f ? 0.9999f : a);
}
float RenderAlpha() { return s_RenderAlpha; }

static Math::Mat4 s_ModelMatrix = Math::Mat4::Identity();
void              SetModelMatrix(const Math::Mat4& m) { s_ModelMatrix = m; }
const Math::Mat4& ModelMatrix()                       { return s_ModelMatrix; }

static bool s_ReceiveShadows = true;
void SetReceiveShadows(bool receive) { s_ReceiveShadows = receive; }
bool ReceiveShadows()                { return s_ReceiveShadows; }

namespace {
std::vector<std::pair<std::string, std::shared_ptr<Texture>>>& GlobalTextures() {
    static std::vector<std::pair<std::string, std::shared_ptr<Texture>>> s;   // единицы штук
    return s;
}
} // namespace

void SetGlobalTexture(std::string_view name, std::shared_ptr<Texture> tex) {
    auto& g = GlobalTextures();
    for (auto it = g.begin(); it != g.end(); ++it) {
        if (it->first != name) continue;
        if (tex) it->second = std::move(tex);
        else     g.erase(it);
        return;
    }
    if (tex) g.emplace_back(std::string(name), std::move(tex));
}

std::shared_ptr<Texture> GlobalTexture(std::string_view name) {
    for (const auto& [n, t] : GlobalTextures())
        if (n == name) return t;
    return nullptr;
}

// --- GPU Instancing -------------------------------------------------------

void DrawMeshInstanced(Mesh& mesh, Material& material,
                       std::span<const Math::Mat4> instances) {
    // Весь индекс-буфер, независимо от разбиения на сабмеши.
    DrawMeshInstanced(mesh, UINT32_MAX, material, instances);
}

void DrawMeshInstanced(Mesh& mesh, uint32_t subMeshIndex, Material& material,
                       std::span<const Math::Mat4> instances) {
    if (instances.empty()) return;

    auto* device = CurrentDevice();
    if (!device) return;

    auto* vb = mesh.VertexBuffer();
    auto* ib = mesh.IndexBuffer();
    if (!vb || !ib) return;   // instancing требует indexed mesh

    auto* instUbo = InstanceConstantsUbo();
    if (!instUbo) return;     // device без UBO-поддержки - silent skip

    // UINT32_MAX - весь меш; иначе диапазон сабмеша.
    uint32_t firstIndex = 0, indexCount = mesh.IndexCount();
    if (subMeshIndex != UINT32_MAX) {
        const SubMesh sm = mesh.GetSubMesh(subMeshIndex);
        firstIndex = sm.indexStart;
        indexCount = sm.indexCount;
        if (indexCount == 0) return;
    }
    // Вариант INSTANCING_ON (если шейдер его объявляет; иначе бит = 0).
    const uint64_t instancingBit = material.GetShader()
        ? material.GetShader()->KeywordBit("INSTANCING_ON") : 0;

    const std::size_t total = instances.size();
    const std::size_t kChunk = (std::size_t)kMaxInstancesPerBatch;

    // Multi-pass material: применяем каждый pass для КАЖДОГО chunk'а.
    // Внутри одного chunk'а - один DrawIndexedInstanced.
    const uint32_t passes = material.PassCount();
    if (passes == 0) return;

    for (std::size_t offset = 0; offset < total; offset += kChunk) {
        const std::size_t count = (offset + kChunk <= total)
                                  ? kChunk : (total - offset);

        // Загрузить chunk Mat4'ов в UBO. Используем sub-range update (от offset
        // 0, count*sizeof(Mat4)) - остаток UBO остаётся неинициализированным,
        // но VS читает только [0..count). Это и быстрее (меньше bytes) и
        // подходит для GLES3 (glBufferSubData может быть orphan-friendly).
        const Math::Mat4* src = instances.data() + offset;
        const std::size_t bytes = count * sizeof(Math::Mat4);
        instUbo->Update(src, bytes, 0);

        // BindUniformBuffer ставится один раз на chunk; ApplyPass переставляет
        // EngineConstants и MaterialConstants - они на других binding'ах,
        // конфликта нет. Но binding=2 (instance) надо переставить ПОСЛЕ
        // ApplyPass (на случай, если backend сбросил при BindPipeline).
        for (uint32_t p = 0; p < passes; ++p) {
            if (!material.IsForwardPass(p)) continue;   // ShadowCaster / DepthNormals - проходы движка
            material.ApplyPass(p, instancingBit);
            device->BindUniformBuffer(kInstanceConstantsBinding, instUbo);

            device->BindVertexBuffer(vb);
            device->BindIndexBuffer(ib, mesh.IndexFormat());
            device->DrawIndexedInstanced(indexCount, (uint32_t)count,
                                          firstIndex, /*baseInstance=*/0);
        }
    }
}

} // namespace Fire2D::Graphics
