#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Graphics/BaseCamera.h"
#include "Fire2D/Graphics/EngineConstants.h"
#include "Fire2D/Graphics/LightConstants.h"
#include "Fire2D/Graphics/GraphicsContext.h"
#include "Fire2D/Core/Log.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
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

// Unity-parity render-queue из `tags { "Queue" = ... }`: именованные очереди +
// оффсет ("Geometry+10") + сырой int. НЕТ тега → Geometry(2000) (Unity-дефолт,
// opaque). Граница opaque/transparent в Scene::Render - 2500.
int ParseRenderQueue(const IO::SubShader& subShader) {
    const std::string* queue = subShader.FindTag("Queue");
    if (!queue) return 2000;                    // нет тега → Geometry (Unity)
    const std::string& raw = *queue;

    std::string name = raw;
    int offset = 0;
    const size_t op = raw.find_first_of("+-");
    if (op != std::string::npos) {
        name   = raw.substr(0, op);
        offset = std::atoi(raw.c_str() + op);   // "+10" / "-10"
    }
    // trim пробелы у имени
    while (!name.empty() && (name.front() == ' ' || name.front() == '\t')) name.erase(name.begin());
    while (!name.empty() && (name.back()  == ' ' || name.back()  == '\t')) name.pop_back();

    std::string lo;
    lo.reserve(name.size());
    for (char c : name) lo += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    if (lo == "background")  return 1000 + offset;
    if (lo == "geometry")    return 2000 + offset;
    if (lo == "alphatest")   return 2450 + offset;
    if (lo == "transparent") return 3000 + offset;
    if (lo == "overlay")     return 4000 + offset;
    // Сырой int ("2000") или неизвестное имя → Geometry-дефолт.
    return name.empty() ? 2000 : std::atoi(name.c_str());
}

IO::ShaderBinaryTarget TargetForDevice(const RHI::IRenderDevice& d) {
    switch (d.API()) {
        case RHI::GraphicsAPI::OpenGLES3:  return IO::ShaderBinaryTarget::GLSL_ES_300;
        case RHI::GraphicsAPI::Direct3D12: return IO::ShaderBinaryTarget::DXIL;
    }
    return IO::ShaderBinaryTarget::Unknown;
}

const IO::ShaderProgramBlobs*
PickBlobsForTarget(const IO::ShaderVariant& v, IO::ShaderBinaryTarget t) {
    for (const auto& b : v.blobsPerTarget) {
        if (b.target == t) return &b;
    }
    return nullptr;
}

} // namespace

// =========================================================================
// Create - UBO-путь. Multi-pass × multi-variant.
// =========================================================================

std::shared_ptr<Shader> Shader::Create(
    const IO::ShaderData&    asset,
    const RHI::VertexLayout& overrideLayout)
{
    auto* device = CurrentDevice();
    if (!device) {
        FIRE2D_ERROR("Shader::Create: no active render device");
        return nullptr;
    }

    if (asset.subShaders.empty() || asset.subShaders[0].passes.empty()) {
        FIRE2D_ERROR("Shader::Create: '" + asset.name + "' has no passes");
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

    // UBO-reflection - из первого pass'а: prefix свойств одинаков у всех pass'ов.
    // Keyword'ы - объединение (порядок: pass 0, затем новые из следующих) +
    // раскладка каждого pass'а; LightMode - из тега pass'а.
    s->m_MaterialUboSize = subShader.passes[0].materialUboSize;
    s->m_MaterialFields  = subShader.passes[0].materialFields;
    for (const auto& pass : subShader.passes)
        for (const auto& k : pass.keywords)
            if (std::find(s->m_Keywords.begin(), s->m_Keywords.end(), k) == s->m_Keywords.end())
                s->m_Keywords.push_back(k);
    if (s->m_Keywords.size() > 64) {
        FIRE2D_ERROR("Shader::Create: '" + asset.name + "' declares more than 64 keywords");
        return nullptr;
    }
    for (size_t passIdx = 0; passIdx < subShader.passes.size(); ++passIdx) {
        const auto& pass = subShader.passes[passIdx];
        std::vector<int8_t> bits(s->m_Keywords.size(), int8_t(-1));
        for (size_t local = 0; local < pass.keywords.size(); ++local) {
            const auto it = std::find(s->m_Keywords.begin(), s->m_Keywords.end(), pass.keywords[local]);
            bits[size_t(it - s->m_Keywords.begin())] = int8_t(local);
        }
        s->m_PassKeywordBits.push_back(std::move(bits));

        ShaderLightMode mode = ShaderLightMode::Forward;
        if (const std::string* tag = pass.FindTag("LightMode")) {
            const auto parsed = ParseShaderLightMode(*tag);
            if (!parsed) {
                FIRE2D_ERROR("Shader::Create: '" + asset.name + "' pass " + std::to_string(passIdx) +
                             " has unknown LightMode '" + *tag + "' (Forward | ShadowCaster | DepthNormals)");
                return nullptr;
            }
            mode = *parsed;
        }
        s->m_PassLightModes.push_back(mode);
    }
    // Sampler'ы - объединение по pass'ам (регистр текстуры у всех pass'ов один -
    // индекс свойства; карта теней есть только у освещаемых pass'ов).
    for (const auto& pass : subShader.passes) {
        for (const auto& sb : pass.samplers) {
            bool known = false;
            for (const auto& have : s->m_Samplers) known = known || have.name == sb.name;
            if (!known) s->m_Samplers.push_back(sb);
        }
        s->m_PassCull.push_back(pass.state.cull);
    }
    s->m_Properties      = asset.properties;
    s->m_RenderQueue     = ParseRenderQueue(subShader);   // Unity Queue-тег → int

    for (size_t passIdx = 0; passIdx < subShader.passes.size(); ++passIdx) {
        const auto& pass = subShader.passes[passIdx];
        if (pass.variants.empty()) {
            FIRE2D_ERROR("Shader::Create: '" + asset.name +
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
                FIRE2D_WARN(("Shader::Create: pass " + std::to_string(passIdx) +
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
                FIRE2D_ERROR("Shader::Create: '" + asset.name + "' pass " +
                             std::to_string(passIdx) + " variant " +
                             std::to_string(v.keywordMask) + " compile failed");
                continue;
            }

            RHI::PipelineDesc pipe{};
            pipe.vertex       = vs.get();
            pipe.fragment     = fs.get();
            pipe.vertexLayout = useOverride ? overrideLayout : pass.vertexLayout;
            pipe.primitive    = RHI::PrimitiveType::Triangles;
            pipe.state        = pass.state.ToRenderState();
            pipe.debugName    = asset.name;

            auto pipeline = device->CreatePipeline(pipe);
            if (!pipeline) {
                FIRE2D_ERROR("Shader::Create: '" + asset.name + "' pass " +
                             std::to_string(passIdx) + " variant " +
                             std::to_string(v.keywordMask) + " pipeline link failed");
                continue;
            }

            s->m_PassVertexShaders[passIdx][v.keywordMask]   = std::move(vs);
            s->m_PassFragmentShaders[passIdx][v.keywordMask] = std::move(fs);
            s->m_PassPipelines[passIdx][v.keywordMask]       = std::move(pipeline);
        }

        if (!s->m_PassPipelines[passIdx][0]) {
            FIRE2D_ERROR("Shader::Create: '" + asset.name + "' pass " +
                         std::to_string(passIdx) + " baseline variant failed");
            return nullptr;
        }
    }

    return s;
}

Shader::~Shader() = default;

bool Shader::ReloadPipelines(const IO::ShaderData& data) {
    // Пересоздаём через тот же путь, что Create, но в temporary Shader.
    // При успехе - swap'аем его в this; при ошибке оставляем старое.
    auto fresh = Create(data);
    if (!fresh) return false;

    m_PassVertexShaders   = std::move(fresh->m_PassVertexShaders);
    m_PassFragmentShaders = std::move(fresh->m_PassFragmentShaders);
    m_PassPipelines       = std::move(fresh->m_PassPipelines);
    m_Keywords            = std::move(fresh->m_Keywords);
    m_PassKeywordBits     = std::move(fresh->m_PassKeywordBits);
    m_PassLightModes      = std::move(fresh->m_PassLightModes);
    m_MaterialUboSize     = fresh->m_MaterialUboSize;
    m_MaterialFields      = std::move(fresh->m_MaterialFields);
    m_Samplers            = std::move(fresh->m_Samplers);
    m_PassCull            = std::move(fresh->m_PassCull);
    m_Properties          = std::move(fresh->m_Properties);
    m_RenderQueue         = fresh->m_RenderQueue;
    return true;
}

// =========================================================================
// Keyword API
// =========================================================================

int Shader::FindPass(ShaderLightMode mode) const {
    for (size_t i = 0; i < m_PassLightModes.size(); ++i)
        if (m_PassLightModes[i] == mode) return int(i);
    return -1;
}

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
    // Маска шейдера (объединение keyword'ов) -> варианты этого pass'а.
    if (passIdx < m_PassKeywordBits.size()) {
        const auto& bits = m_PassKeywordBits[passIdx];
        uint64_t local = 0;
        for (size_t i = 0; i < bits.size(); ++i)
            if ((keywordMask >> i) & 1u)
                if (bits[i] >= 0) local |= uint64_t(1) << bits[i];
        keywordMask = local;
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

    {
        // Engine built-ins → EngineConstants UBO (единственный путь).
        EngineConstantsLayout data = MakeEngineConstants(*cam);
        data.u_Model = ModelMatrix();  // per-draw MODEL (MeshRenderer); identity иначе
        data.u_ReceiveShadows = ReceiveShadows() ? 1.0f : 0.0f;   // per-draw Renderer.receiveShadows
        if (auto* ubo = EngineConstantsUbo()) {
            ubo->Update(&data, sizeof(data), 0);
            d->BindUniformBuffer(kEngineConstantsBinding, ubo);
        }
        // LightConstants (b3) существует и привязан до любого draw'а - даже
        // вне Scene::Render (освещаемый шейдер не читает непривязанный блок).
        (void)LightConstantsUbo();
    }
}

// Единственный per-name uniform: sampler-юнит (UBO не покрывает sampler'ы на GLES3).
void Shader::SetInt(const char* name, int v) { if (auto* d = CurrentDevice()) d->SetUniform1i(name, v); }

} // namespace Fire2D::Graphics
