#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Graphics/Camera2D.h"
#include "Fire2D/Graphics/EngineConstants.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Core/Log.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <unordered_set>

namespace Fire2D::Graphics {
using namespace Math;

namespace {

// Глобальные keyword'ы (game-wide). Хранятся по имени; на момент Bind'а
// каждый Shader сам проверяет, объявил ли он keyword с таким именем, и
// OR'ит соответствующий bit в effective mask.
std::unordered_set<std::string>& GlobalKeywords() {
    static std::unordered_set<std::string> s;
    return s;
}

// Глобальное время процесса в секундах. Заполняется в Shader::Bind для UBO
// path — даёт Unity-style `_Time` готовым к использованию в любом шейдере.
float GlobalTimeSeconds() {
    using clk = std::chrono::steady_clock;
    static const auto s_Start = clk::now();
    return std::chrono::duration<float>(clk::now() - s_Start).count();
}

Shading::ShaderBinaryTarget TargetForDevice(const RHI::IRenderDevice& d) {
    switch (d.API()) {
        case RHI::GraphicsAPI::OpenGLES3: return Shading::ShaderBinaryTarget::GLSL_ES_300;
    }
    return Shading::ShaderBinaryTarget::Unknown;
}

const Shading::CompiledBlobs*
PickBlobsForTarget(const Shading::ShaderVariant& v, Shading::ShaderBinaryTarget t) {
    for (const auto& b : v.blobsPerTarget) {
        if (b.target == t) return &b;
    }
    return nullptr;
}

} // namespace

// =========================================================================
// FromSource — legacy путь (inline GLSL ES 3.00 строки). Всегда single-pass.
// =========================================================================

std::shared_ptr<Shader> Shader::FromSource(
    std::string_view vertexSrc,
    std::string_view fragmentSrc,
    const RHI::VertexLayout& layout,
    const RHI::RenderState& state,
    std::string_view debugName)
{
    auto* device = CurrentDevice();
    if (!device) {
        FIRE2D_ERROR("Shader::FromSource: no active render device");
        return nullptr;
    }

    const RHI::ShaderFormat fmt = device->PreferredShaderFormat();

    RHI::ShaderDesc vsDesc{};
    vsDesc.stage     = RHI::ShaderStage::Vertex;
    vsDesc.format    = fmt;
    vsDesc.data      = vertexSrc.data();
    vsDesc.size      = vertexSrc.size();
    vsDesc.debugName = debugName;

    RHI::ShaderDesc fsDesc{};
    fsDesc.stage     = RHI::ShaderStage::Fragment;
    fsDesc.format    = fmt;
    fsDesc.data      = fragmentSrc.data();
    fsDesc.size      = fragmentSrc.size();
    fsDesc.debugName = debugName;

    auto vs = device->CreateShader(vsDesc);
    auto fs = device->CreateShader(fsDesc);
    if (!vs || !fs) {
        FIRE2D_ERROR("Shader::FromSource: compile failed");
        return nullptr;
    }

    RHI::PipelineDesc pipe{};
    pipe.vertex       = vs.get();
    pipe.fragment     = fs.get();
    pipe.vertexLayout = layout;
    pipe.primitive    = RHI::PrimitiveType::Triangles;
    pipe.state        = state;
    pipe.debugName    = debugName;

    auto pipeline = device->CreatePipeline(pipe);
    if (!pipeline) {
        FIRE2D_ERROR("Shader::FromSource: pipeline link failed");
        return nullptr;
    }

    auto s = std::shared_ptr<Shader>(new Shader());
    s->m_PassVertexShaders.resize(1);
    s->m_PassFragmentShaders.resize(1);
    s->m_PassPipelines.resize(1);
    s->m_PassVertexShaders[0].push_back(std::move(vs));
    s->m_PassFragmentShaders[0].push_back(std::move(fs));
    s->m_PassPipelines[0].push_back(std::move(pipeline));
    s->m_UsesUbo = false;
    return s;
}

// =========================================================================
// FromBinary — UBO-путь. Multi-pass × multi-variant.
// =========================================================================

std::shared_ptr<Shader> Shader::FromBinary(
    const Shading::ShaderAsset& asset,
    const RHI::VertexLayout&    overrideLayout)
{
    auto* device = CurrentDevice();
    if (!device) {
        FIRE2D_ERROR("Shader::FromBinary: no active render device");
        return nullptr;
    }

    if (asset.subShaders.empty() || asset.subShaders[0].passes.empty()) {
        FIRE2D_ERROR("Shader::FromBinary: '" + asset.name + "' has no passes");
        return nullptr;
    }
    const bool useOverride = !overrideLayout.attributes.empty();

    const auto& subShader  = asset.subShaders[0];
    const auto target      = TargetForDevice(*device);
    const RHI::ShaderFormat fmt = device->PreferredShaderFormat();

    auto s = std::shared_ptr<Shader>(new Shader());
    s->m_PassVertexShaders.resize(subShader.passes.size());
    s->m_PassFragmentShaders.resize(subShader.passes.size());
    s->m_PassPipelines.resize(subShader.passes.size());

    // Keywords/UBO-reflection берём из первого pass'а — MVP допущение,
    // что они общие (см. ShaderAsset::keywords / materialFields комментарии).
    s->m_Keywords        = subShader.passes[0].keywords;
    s->m_UsesUbo         = true;
    s->m_MaterialUboSize = subShader.passes[0].materialUboSize;
    s->m_MaterialFields  = subShader.passes[0].materialFields;
    s->m_Samplers        = subShader.passes[0].samplers;
    s->m_Properties      = asset.properties;

    for (size_t passIdx = 0; passIdx < subShader.passes.size(); ++passIdx) {
        const auto& pass = subShader.passes[passIdx];
        if (pass.variants.empty()) {
            FIRE2D_ERROR("Shader::FromBinary: '" + asset.name +
                         "' pass " + std::to_string(passIdx) + " has no variants");
            return nullptr;
        }

        const size_t variantCount = (size_t)1 << pass.keywords.size();
        s->m_PassVertexShaders[passIdx].resize(variantCount);
        s->m_PassFragmentShaders[passIdx].resize(variantCount);
        s->m_PassPipelines[passIdx].resize(variantCount);

        for (const auto& v : pass.variants) {
            if (v.keywordMask >= variantCount) continue;
            const auto* blobs = PickBlobsForTarget(v, target);
            if (!blobs) {
                FIRE2D_WARN(("Shader::FromBinary: pass " + std::to_string(passIdx) +
                             " variant 0x" + std::to_string(v.keywordMask) +
                             " has no blob for active backend").c_str());
                continue;
            }

            RHI::ShaderDesc vsDesc{};
            vsDesc.stage     = RHI::ShaderStage::Vertex;
            vsDesc.format    = fmt;
            vsDesc.data      = blobs->vertex.data();
            vsDesc.size      = blobs->vertex.size();
            vsDesc.debugName = asset.name;

            RHI::ShaderDesc fsDesc{};
            fsDesc.stage     = RHI::ShaderStage::Fragment;
            fsDesc.format    = fmt;
            fsDesc.data      = blobs->fragment.data();
            fsDesc.size      = blobs->fragment.size();
            fsDesc.debugName = asset.name;

            auto vs = device->CreateShader(vsDesc);
            auto fs = device->CreateShader(fsDesc);
            if (!vs || !fs) {
                FIRE2D_ERROR("Shader::FromBinary: '" + asset.name + "' pass " +
                             std::to_string(passIdx) + " variant " +
                             std::to_string(v.keywordMask) + " compile failed");
                continue;
            }

            RHI::PipelineDesc pipe{};
            pipe.vertex       = vs.get();
            pipe.fragment     = fs.get();
            pipe.vertexLayout = useOverride ? overrideLayout : pass.vertexLayout;
            pipe.primitive    = RHI::PrimitiveType::Triangles;
            pipe.state        = pass.state;
            pipe.debugName    = asset.name;

            auto pipeline = device->CreatePipeline(pipe);
            if (!pipeline) {
                FIRE2D_ERROR("Shader::FromBinary: '" + asset.name + "' pass " +
                             std::to_string(passIdx) + " variant " +
                             std::to_string(v.keywordMask) + " pipeline link failed");
                continue;
            }

            s->m_PassVertexShaders[passIdx][v.keywordMask]   = std::move(vs);
            s->m_PassFragmentShaders[passIdx][v.keywordMask] = std::move(fs);
            s->m_PassPipelines[passIdx][v.keywordMask]       = std::move(pipeline);
        }

        if (!s->m_PassPipelines[passIdx][0]) {
            FIRE2D_ERROR("Shader::FromBinary: '" + asset.name + "' pass " +
                         std::to_string(passIdx) + " baseline variant failed");
            return nullptr;
        }
    }

    return s;
}

std::shared_ptr<Shader> Shader::FromFile(
    const std::string&       path,
    const RHI::VertexLayout& overrideLayout)
{
    auto asset = Shading::LoadShaderBinaryFile(path);
    if (!asset) {
        FIRE2D_ERROR("Shader::FromFile: cannot load " + path);
        return nullptr;
    }
    return FromBinary(*asset, overrideLayout);
}

Shader::~Shader() = default;

bool Shader::ReloadPipelines(const Shading::ShaderAsset& asset) {
    // Пересоздаём через тот же путь, что FromBinary, но в temporary Shader.
    // При успехе — swap'аем его в this; при ошибке оставляем старое.
    auto fresh = FromBinary(asset);
    if (!fresh) return false;

    m_PassVertexShaders   = std::move(fresh->m_PassVertexShaders);
    m_PassFragmentShaders = std::move(fresh->m_PassFragmentShaders);
    m_PassPipelines       = std::move(fresh->m_PassPipelines);
    m_Keywords            = std::move(fresh->m_Keywords);
    m_UsesUbo             = fresh->m_UsesUbo;
    m_MaterialUboSize     = fresh->m_MaterialUboSize;
    m_MaterialFields      = std::move(fresh->m_MaterialFields);
    m_Samplers            = std::move(fresh->m_Samplers);
    m_Properties          = std::move(fresh->m_Properties);
    return true;
}

// =========================================================================
// Keyword API
// =========================================================================

uint64_t Shader::KeywordBit(std::string_view name) const {
    for (size_t i = 0; i < m_Keywords.size(); ++i) {
        if (m_Keywords[i] == name) return (uint64_t)1 << i;
    }
    return 0;
}

void Shader::EnableGlobalKeyword(std::string_view name) {
    GlobalKeywords().emplace(name);
}
void Shader::DisableGlobalKeyword(std::string_view name) {
    GlobalKeywords().erase(std::string(name));
}
bool Shader::IsGlobalKeywordEnabled(std::string_view name) {
    return GlobalKeywords().contains(std::string(name));
}

// =========================================================================
// Bind
// =========================================================================

void Shader::Bind(uint32_t passIdx, uint64_t keywordMask) {
    auto* d = CurrentDevice();
    if (!d || passIdx >= m_PassPipelines.size()) return;

    auto& passVariants = m_PassPipelines[passIdx];
    if (passVariants.empty()) return;

    // OR'им глобальные keyword'ы. Те, которые шейдер не объявлял в
    // multi_compile, имеют KeywordBit=0 и не влияют на mask.
    for (const auto& gk : GlobalKeywords()) {
        keywordMask |= KeywordBit(gk);
    }

    // Fallback на baseline (mask=0), если запрошенный variant не собрался.
    RHI::IPipeline* pipeline = nullptr;
    if (keywordMask < passVariants.size() && passVariants[keywordMask]) {
        pipeline = passVariants[keywordMask].get();
    } else if (passVariants[0]) {
        pipeline = passVariants[0].get();
    }
    if (!pipeline) return;
    d->BindPipeline(pipeline);

    auto* cam = MainCamera();
    if (!cam) return;

    if (m_UsesUbo) {
        const float t  = GlobalTimeSeconds();
        const float dt = LastDeltaTime();
        const float sdt = SmoothDeltaTime();
        const float vw = (float)cam->ViewportWidth();
        const float vh = (float)cam->ViewportHeight();
        const float invDt  = (dt  > 0.0f) ? 1.0f / dt  : 0.0f;
        const float invSdt = (sdt > 0.0f) ? 1.0f / sdt : 0.0f;
        const float invW   = (vw  > 0.0f) ? 1.0f / vw  : 0.0f;
        const float invH   = (vh  > 0.0f) ? 1.0f / vh  : 0.0f;

        EngineConstantsLayout data;
        data.u_ViewProj   = cam->ViewProjection();
        data.u_View       = cam->View();
        data.u_Projection = cam->Projection();
        data.u_CameraPos  = cam->position;
        data.u_Time       = { t * 0.05f, t, t * 2.0f, t * 3.0f };
        data.u_DeltaTime  = { dt, invDt, sdt, invSdt };
        data.u_Resolution = { vw, vh, invW, invH };
        data.u_SinTime    = { std::sin(t*0.125f), std::sin(t*0.25f),
                              std::sin(t*0.5f),  std::sin(t) };
        data.u_CosTime    = { std::cos(t*0.125f), std::cos(t*0.25f),
                              std::cos(t*0.5f),  std::cos(t) };
        if (auto* ubo = EngineConstantsUbo()) {
            ubo->Update(&data, sizeof(data), 0);
            d->BindUniformBuffer(kEngineConstantsBinding, ubo);
        }
    } else {
        d->SetUniformMat4("u_ViewProj",   cam->ViewProjection().Data());
        d->SetUniformMat4("u_View",       cam->View().Data());
        d->SetUniformMat4("u_Projection", cam->Projection().Data());
        d->SetUniform2f ("u_CameraPos",   cam->position.x, cam->position.y);
    }
}

void Shader::SetFloat(const char* name, float v)       { if (auto* d = CurrentDevice()) d->SetUniform1f(name, v); }
void Shader::SetVec2 (const char* name, Vec2  v)       { if (auto* d = CurrentDevice()) d->SetUniform2f(name, v.x, v.y); }
void Shader::SetVec4 (const char* name, Vec4  v)       { if (auto* d = CurrentDevice()) d->SetUniform4f(name, v.x, v.y, v.z, v.w); }
void Shader::SetInt  (const char* name, int   v)       { if (auto* d = CurrentDevice()) d->SetUniform1i(name, v); }
void Shader::SetMat4 (const char* name, const Mat4& m) { if (auto* d = CurrentDevice()) d->SetUniformMat4(name, m.Data()); }

} // namespace Fire2D::Graphics
