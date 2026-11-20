#include "Fire2D/Graphics/RayTracing/RayTracingShader.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/ColorPipeline.h"
#include "Fire2D/Graphics/EngineConstants.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Graphics/LightConstants.h"
#include "Fire2D/Graphics/RayTracing/RayTracingAccelerationStructure.h"
#include "Fire2D/Graphics/RenderTexture.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/RHI/IRenderDevice.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iterator>

namespace Fire2D::Graphics {

namespace {

using Shading::RayTracingBindingKind;
using Shading::RayTracingConstantBaseType;

// Inline-сэмплер по имени (Unity): point / linear / trilinear + clamp / repeat / mirror.
RHI::SamplerDesc SamplerFromName(std::string_view name) {
    std::string lower(name);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    auto has = [&](const char* s) { return lower.find(s) != std::string::npos; };
    RHI::SamplerDesc s;
    if (has("point")) {
        s.minFilter = s.magFilter = RHI::TextureFilter::Nearest;
        s.mipmaps = false;
    } else {
        s.mipmaps = has("trilinear");
    }
    if (has("clamp"))  s.wrapU = s.wrapV = RHI::TextureWrap::ClampToEdge;
    if (has("mirror")) s.wrapU = s.wrapV = RHI::TextureWrap::MirroredRepeat;
    return s;
}

// Наибольший регистр вида + 1.
uint32_t RegisterCount(const Shading::RayTracingShaderAsset& a, std::initializer_list<RayTracingBindingKind> kinds) {
    uint32_t n = 0;
    for (const auto& b : a.bindings)
        if (std::find(kinds.begin(), kinds.end(), b.kind) != kinds.end()) n = std::max(n, b.slot + 1);
    return n;
}

} // namespace

std::shared_ptr<RayTracingShader> RayTracingShader::FromMemory(const uint8_t* data, std::size_t size) {
    auto asset = Shading::ParseRayTracingShader(data, size);
    if (!asset) {
        FIRE2D_ERROR("RayTracingShader: not a .frt blob (or an old version - re-cook with Fire2DShaderc)");
        return nullptr;
    }
    return std::make_shared<RayTracingShader>(std::move(*asset));
}

std::shared_ptr<RayTracingShader> RayTracingShader::FromFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        FIRE2D_ERROR("RayTracingShader: cannot open " + path);
        return nullptr;
    }
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return FromMemory(bytes.data(), bytes.size());
}

RayTracingShader::RayTracingShader(Shading::RayTracingShaderAsset asset) : m_Asset(std::move(asset)) {
    m_Slots.resize(m_Asset.bindings.size());
    m_ConstantData.resize(RegisterCount(m_Asset, { RayTracingBindingKind::ConstantBuffer }));
    for (const auto& b : m_Asset.bindings)
        if (b.kind == RayTracingBindingKind::ConstantBuffer) m_ConstantData[b.slot].assign(b.size, 0);
}

RayTracingShader::~RayTracingShader() = default;

bool RayTracingShader::IsSupported() const {
    auto* device = CurrentDevice();
    return device && device->IsFeatureSupported(RHI::DeviceFeature::RayTracing) && !m_Asset.library.empty();
}

void RayTracingShader::WarnOnce(const std::string& message) {
    if (std::find(m_Warned.begin(), m_Warned.end(), message) != m_Warned.end()) return;
    m_Warned.push_back(message);
    FIRE2D_WARN("RayTracingShader '" + m_Asset.name + "': " + message);
}

bool RayTracingShader::EnsurePipeline() {
    if (m_Pipeline) return true;
    if (m_PipelineTried || !IsSupported()) return false;
    m_PipelineTried = true;
    auto* device = CurrentDevice();

    std::vector<std::string_view> rayGen(m_Asset.rayGeneration.begin(), m_Asset.rayGeneration.end());
    std::vector<std::string_view> miss(m_Asset.miss.begin(), m_Asset.miss.end());
    std::vector<RHI::RayTracingHitGroupDesc> groups;
    for (const auto& g : m_Asset.hitGroups) groups.push_back({ g.name, g.closestHit, g.anyHit });

    RHI::RayTracingPipelineDesc d;
    d.library           = m_Asset.library.data();
    d.librarySize       = m_Asset.library.size();
    d.rayGeneration     = rayGen;
    d.miss              = miss;
    d.hitGroups         = groups;
    d.maxPayloadSize    = m_Asset.maxPayloadSize;
    d.maxAttributeSize  = m_Asset.maxAttributeSize;
    d.maxRecursionDepth = m_Asset.maxRecursionDepth;
    d.constantBuffers   = uint32_t(m_ConstantData.size());
    d.shaderResources   = RegisterCount(m_Asset, { RayTracingBindingKind::Texture, RayTracingBindingKind::Buffer,
                                                   RayTracingBindingKind::AccelerationStructure });
    d.storageResources  = RegisterCount(m_Asset, { RayTracingBindingKind::StorageTexture });
    d.samplers          = RegisterCount(m_Asset, { RayTracingBindingKind::Sampler });
    d.debugName         = m_Asset.name;
    m_Pipeline = device->CreateRayTracingPipeline(d);
    if (!m_Pipeline) return false;

    m_ConstantBuffers.resize(m_ConstantData.size());
    for (std::size_t i = 0; i < m_ConstantData.size(); ++i) {
        if (m_ConstantData[i].empty()) continue;
        RHI::BufferDesc b;
        b.usage     = RHI::BufferUsage::Uniform;
        b.access    = RHI::BufferAccess::Dynamic;
        b.size      = m_ConstantData[i].size();
        b.debugName = "RayTracingConstants";
        m_ConstantBuffers[i] = device->CreateBuffer(b);
    }
    RHI::BufferDesc e;
    e.usage     = RHI::BufferUsage::Uniform;
    e.access    = RHI::BufferAccess::Dynamic;
    e.size      = sizeof(EngineConstantsLayout);
    e.debugName = "RayTracingEngineConstants";
    m_EngineConstants = device->CreateBuffer(e);
    return m_EngineConstants != nullptr;
}

// ---- Параметры --------------------------------------------------------------

RayTracingShader::Slot* RayTracingShader::FindSlot(std::string_view name, const char* what) {
    for (std::size_t i = 0; i < m_Asset.bindings.size(); ++i)
        if (m_Asset.bindings[i].name == name) return &m_Slots[i];
    WarnOnce(std::string("no ") + what + " '" + std::string(name) + "' in the shader");
    return nullptr;
}

const Shading::RayTracingConstant* RayTracingShader::FindConstant(std::string_view name) {
    for (const auto& c : m_Asset.constants)
        if (c.name == name) return &c;
    WarnOnce("no variable '" + std::string(name) + "' in the shader (or the compiler removed it as unused)");
    return nullptr;
}

void RayTracingShader::WriteConstant(std::string_view name, const void* data, std::size_t size,
                                     RayTracingConstantBaseType type) {
    const Shading::RayTracingConstant* c = FindConstant(name);
    if (!c || c->buffer >= m_ConstantData.size()) return;
    std::vector<uint8_t>& buf = m_ConstantData[c->buffer];
    if (c->offset >= buf.size()) return;
    const std::size_t n = std::min({ size, std::size_t(c->size), buf.size() - c->offset });
    // Скаляр float <-> int: значение переводится в тип переменной.
    if (n == 4 && type != c->baseType && (type == RayTracingConstantBaseType::Float) !=
                                         (c->baseType == RayTracingConstantBaseType::Float)) {
        int32_t i = 0;
        float   f = 0.0f;
        if (type == RayTracingConstantBaseType::Float) { std::memcpy(&f, data, 4); i = int32_t(f); std::memcpy(buf.data() + c->offset, &i, 4); }
        else                                           { std::memcpy(&i, data, 4); f = float(i);   std::memcpy(buf.data() + c->offset, &f, 4); }
        return;
    }
    std::memcpy(buf.data() + c->offset, data, n);
}

void RayTracingShader::SetFloat(std::string_view name, float v)   { WriteConstant(name, &v, 4, RayTracingConstantBaseType::Float); }
void RayTracingShader::SetInt(std::string_view name, int32_t v)   { WriteConstant(name, &v, 4, RayTracingConstantBaseType::Int); }
void RayTracingShader::SetVector(std::string_view name, Math::Vec4 v) { WriteConstant(name, &v, 16, RayTracingConstantBaseType::Float); }
void RayTracingShader::SetColor(std::string_view name, Fire2D::Color c) {
    const Math::Vec4 v = ColorPipeline::ToRender(c);
    WriteConstant(name, &v, 16, RayTracingConstantBaseType::Float);
}

void RayTracingShader::SetMatrix(std::string_view name, const Math::Mat4& m) {
    const Shading::RayTracingConstant* c = FindConstant(name);
    if (!c) return;
    if (c->rows != 4 || c->columns != 4) {
        WarnOnce("'" + std::string(name) + "' is not a float4x4");
        return;
    }
    Math::Mat4 data = m;   // column_major (дефолт HLSL) = раскладка Mat4
    if (c->rowMajor)
        for (int col = 0; col < 4; ++col)
            for (int row = 0; row < 4; ++row) data(col, row) = m(row, col);
    WriteConstant(name, data.Data(), 64, RayTracingConstantBaseType::Float);
}

void RayTracingShader::SetTexture(std::string_view name, std::shared_ptr<Texture> texture) {
    if (Slot* s = FindSlot(name, "texture")) s->texture = std::move(texture);
}

void RayTracingShader::SetTexture(std::string_view name, const std::shared_ptr<RenderTexture>& target) {
    SetTexture(name, target ? target->AsTexture() : nullptr);
}

void RayTracingShader::SetBuffer(std::string_view name, RHI::IBuffer* buffer) {
    if (Slot* s = FindSlot(name, "buffer")) s->buffer = buffer;
}

void RayTracingShader::SetSampler(std::string_view name, const RHI::SamplerDesc& sampler) {
    if (Slot* s = FindSlot(name, "sampler")) { s->sampler = sampler; s->hasSampler = true; }
}

void RayTracingShader::SetAccelerationStructure(std::string_view name, RayTracingAccelerationStructure& scene) {
    m_Scene = &scene;   // данные сцены движка (GetHitSurface) - от последней заданной
    if (name == "_RaytracingAccelerationStructure") {
        // Своё объявление этого имени - в space0, иначе - инжект движка (space1).
        for (std::size_t i = 0; i < m_Asset.bindings.size(); ++i)
            if (m_Asset.bindings[i].name == name) m_Slots[i].scene = &scene;
        return;
    }
    if (Slot* s = FindSlot(name, "acceleration structure")) s->scene = &scene;
}

// ---- Запуск -----------------------------------------------------------------

bool RayTracingShader::Dispatch(std::string_view rayGeneration, uint32_t width, uint32_t height, uint32_t depth,
                                const BaseCamera* camera) {
    if (width == 0 || height == 0 || depth == 0) return false;
    if (!EnsurePipeline()) {
        if (!IsSupported()) WarnOnce("ray tracing is not supported on this device - Dispatch skipped");
        return false;
    }
    uint32_t rayGen = 0;
    if (!rayGeneration.empty()) {
        auto it = std::find(m_Asset.rayGeneration.begin(), m_Asset.rayGeneration.end(), rayGeneration);
        if (it == m_Asset.rayGeneration.end()) {
            WarnOnce("no ray generation shader '" + std::string(rayGeneration) + "'");
            return false;
        }
        rayGen = uint32_t(it - m_Asset.rayGeneration.begin());
    }

    std::vector<RHI::IBuffer*> constants(m_ConstantData.size(), nullptr);
    for (std::size_t i = 0; i < m_ConstantData.size(); ++i) {
        if (!m_ConstantBuffers[i]) continue;
        m_ConstantBuffers[i]->Update(m_ConstantData[i].data(), m_ConstantData[i].size(), 0);
        constants[i] = m_ConstantBuffers[i].get();
    }
    std::vector<RHI::RayTracingResource> resources(
        RegisterCount(m_Asset, { RayTracingBindingKind::Texture, RayTracingBindingKind::Buffer,
                                 RayTracingBindingKind::AccelerationStructure }));
    std::vector<RHI::ITexture*>   storage(RegisterCount(m_Asset, { RayTracingBindingKind::StorageTexture }), nullptr);
    std::vector<RHI::SamplerDesc> samplers(RegisterCount(m_Asset, { RayTracingBindingKind::Sampler }));
    for (std::size_t i = 0; i < m_Asset.bindings.size(); ++i) {
        const Shading::RayTracingBinding& b = m_Asset.bindings[i];
        const Slot& s = m_Slots[i];
        switch (b.kind) {
            case RayTracingBindingKind::ConstantBuffer:
                break;
            case RayTracingBindingKind::Texture: {
                const std::shared_ptr<Texture> tex = s.texture ? s.texture : Texture::White();
                resources[b.slot] = RHI::RayTracingResource::Texture(tex ? tex->Handle() : nullptr);
                break;
            }
            case RayTracingBindingKind::Buffer:
                if (!s.buffer) WarnOnce("buffer '" + b.name + "' is not set (reads return 0)");
                resources[b.slot] = RHI::RayTracingResource::Buffer(s.buffer);
                break;
            case RayTracingBindingKind::AccelerationStructure:
                resources[b.slot] = RHI::RayTracingResource::Scene(s.scene ? s.scene->TopLevel() : nullptr);
                break;
            case RayTracingBindingKind::StorageTexture:
                if (!s.texture || !s.texture->Handle()) {
                    WarnOnce("output '" + b.name + "' is not set (SetTexture with a randomWrite RenderTexture)");
                    return false;
                }
                storage[b.slot] = s.texture->Handle();
                break;
            case RayTracingBindingKind::Sampler:
                samplers[b.slot] = s.hasSampler ? s.sampler : SamplerFromName(b.name);
                break;
        }
    }

    // Встроенные значения камеры; u_Resolution - размер запуска.
    if (!camera) camera = MainCamera();
    EngineConstantsLayout engine{};
    if (camera) engine = MakeEngineConstants(*camera);
    engine.u_Resolution = { float(width), float(height), 1.0f / float(width), 1.0f / float(height) };
    m_EngineConstants->Update(&engine, sizeof engine, 0);

    RHI::RayTracingDispatchDesc d;
    d.pipeline        = m_Pipeline.get();
    d.rayGeneration   = rayGen;
    d.width           = width;
    d.height          = height;
    d.depth           = depth;
    d.constantBuffers = constants;
    d.shaderResources = resources;
    d.storageTextures = storage;
    d.samplers        = samplers;
    if (m_Scene) d.globals = m_Scene->Globals();
    d.globals.engineConstants = m_EngineConstants.get();
    d.globals.lightConstants  = m_Scene && m_Scene->Lights() ? m_Scene->Lights() : LightConstantsUbo();
    CurrentDevice()->DispatchRays(d);
    return true;
}

} // namespace Fire2D::Graphics
