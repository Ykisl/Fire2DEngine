#include "Fire2D/Graphics/AmbientOcclusionRenderer.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Core/AssetManager.h"
#include "Fire2D/Graphics/EngineConstants.h"
#include "Fire2D/Graphics/GraphicsContext.h"

#include <cstring>

namespace Fire2D::Graphics {

namespace {

// Опции загрузки текстуры свойства -> RHI-перечисления.
RHI::TextureFilter ToRhiFilter(IO::ShaderTextureOptions::Filter f) {
    return (f == IO::ShaderTextureOptions::Filter::Nearest)
        ? RHI::TextureFilter::Nearest : RHI::TextureFilter::Linear;
}
RHI::TextureWrap ToRhiWrap(IO::ShaderTextureOptions::Wrap w) {
    switch (w) {
        case IO::ShaderTextureOptions::Wrap::ClampToEdge:    return RHI::TextureWrap::ClampToEdge;
        case IO::ShaderTextureOptions::Wrap::Repeat:         return RHI::TextureWrap::Repeat;
        case IO::ShaderTextureOptions::Wrap::MirroredRepeat: return RHI::TextureWrap::MirroredRepeat;
    }
    return RHI::TextureWrap::ClampToEdge;
}

// Резолв `Texture2D _MainTex = "<name>"` дефолта в реальную текстуру:
//   • "white" | "black" | "gray" | "normal" - встроенные 1×1 заглушки.
//     Filter/Wrap для 1×1 не имеют визуального смысла - opts игнорируются.
//   • любое другое (или пусто) - трактуем как путь, применяя opts из .shader.
std::shared_ptr<Texture> ResolveTextureDefault(
    std::string_view name,
    const std::optional<IO::ShaderTextureOptions>& opts)
{
    if (name == "white"  || name.empty())  return Texture::White();
    if (name == "black")                    return Texture::Black();
    if (name == "gray"   || name == "grey") return Texture::Gray();
    if (name == "normal" || name == "bump") return Texture::Normal();

    if (Assets::Current()) {
        Graphics::TextureOptions to{};
        if (opts) {
            to.minFilter = ToRhiFilter(opts->filter);
            to.magFilter = ToRhiFilter(opts->filter);
            to.wrapU     = ToRhiWrap(opts->wrap);
            to.wrapV     = ToRhiWrap(opts->wrap);
            to.mipmaps   = opts->mipmaps;
        }
        if (auto tex = Assets::LoadTexture(std::string(name), to)) return tex;
    }
    return Texture::White();
}

} // namespace

namespace {

// Записать значение в CPU-side байт-буфер по offset'у. Размер берётся
// из field metadata, поэтому это safe для любой типа (Float/Vec2/Vec4/Mat4).
void WriteField(std::vector<uint8_t>& buf,
                const IO::ShaderUboField& f,
                const void* src, size_t srcSize)
{
    if (f.offset + f.size > buf.size()) return;            // safety
    const size_t toCopy = (srcSize < f.size) ? srcSize : f.size;
    std::memcpy(buf.data() + f.offset, src, toCopy);
}

const IO::ShaderUboField* FindField(const std::vector<IO::ShaderUboField>& fields,
                                    std::string_view name)
{
    for (const auto& f : fields) {
        if (f.name == name) return &f;
    }
    return nullptr;
}

const IO::ShaderSamplerBinding* FindSampler(const std::vector<IO::ShaderSamplerBinding>& samplers,
                                            std::string_view name)
{
    for (const auto& s : samplers) {
        if (s.name == name) return &s;
    }
    return nullptr;
}

} // namespace

// =========================================================================
// Конструкция
// =========================================================================

Material::Material(std::shared_ptr<Shader> shader) : m_Shader(std::move(shader)) {
    // Для UBO-пути сразу создаём GPU-buffer нужного размера и CPU-зеркало.
    // Material не существует без шейдера, поэтому делаем это в конструкторе.
    if (m_Shader && m_Shader->MaterialUboSize() > 0) {
        m_MaterialCpuBuffer.assign(m_Shader->MaterialUboSize(), 0);
        if (auto* dev = CurrentDevice()) {
            RHI::BufferDesc d{};
            d.usage     = RHI::BufferUsage::Uniform;
            d.access    = RHI::BufferAccess::Dynamic;
            d.size      = m_Shader->MaterialUboSize();
            d.debugName = "MaterialConstants";
            m_MaterialUbo = dev->CreateBuffer(d);
        }
    }

    // Property defaults из .shader. Применяются ДО первого Apply, так что
    // если пользователь ничего не сетит, MaterialConstants UBO всё равно
    // получает разумные значения (как в Unity: вытащил Material, _Tint
    // равен дефолту из properties).
    if (m_Shader) {
        for (const auto& p : m_Shader->Properties()) {
            using PT = IO::ShaderProperty::Type;
            switch (p.type) {
                case PT::Float:
                case PT::Range:
                    m_Floats[p.name] = p.defaultValue.fValue;
                    break;
                case PT::Color:
                case PT::Vector:
                    m_Vec4s[p.name] = p.defaultValue.vValue;
                    break;
                case PT::Texture2D:
                    // Имя дефолта - "white"/"black"/"gray"/"normal" (Unity-style)
                    // или путь к файлу. ResolveTextureDefault сам разруливает.
                    SetTexture(p.name,
                               ResolveTextureDefault(p.defaultValue.sValue, p.textureOpts), 0);
                    m_Textures.back().isDefault = true;   // глобальная с этим именем - главнее
                    break;
            }
        }
    }
}

// =========================================================================
// Setters
// =========================================================================

void Material::EnableKeyword(std::string_view name) {
    if (!m_Shader) return;
    m_KeywordMask |= m_Shader->KeywordBit(name);
}

void Material::DisableKeyword(std::string_view name) {
    if (!m_Shader) return;
    m_KeywordMask &= ~m_Shader->KeywordBit(name);
}

bool Material::IsKeywordEnabled(std::string_view name) const {
    if (!m_Shader) return false;
    const uint64_t bit = m_Shader->KeywordBit(name);
    return bit != 0 && (m_KeywordMask & bit) != 0;
}

void Material::SetTexture(std::string name, std::shared_ptr<Texture> tex, int unit) {
    for (auto& b : m_Textures) {
        if (b.uniformName == name) {
            b.texture   = std::move(tex);
            b.unit      = unit;
            b.isDefault = false;
            return;
        }
    }
    m_Textures.push_back({ std::move(name), std::move(tex), unit, false });
}

std::shared_ptr<Texture> Material::GetTexture(const std::string& name) const {
    for (const auto& b : m_Textures)
        if (b.uniformName == name) return b.texture;
    return nullptr;
}

// =========================================================================
// Apply
// =========================================================================

uint32_t Material::PassCount() const {
    return m_Shader ? m_Shader->PassCount() : 0;
}

void Material::ApplyPass(uint32_t passIdx) {
    ApplyPass(passIdx, 0);
}

void Material::ApplyPass(uint32_t passIdx, uint64_t extraKeywordMask) {
    if (!m_Shader) return;
    m_Shader->Bind(passIdx, m_KeywordMask | extraKeywordMask); // pipeline + engine UBO

    auto* dev = CurrentDevice();
    if (!dev) return;

    {
        // ---- Material-properties → MaterialConstants UBO (единственный путь) ----
        // Кешированные значения → байтовый буфер по offsets из reflection.
        const auto& fields = m_Shader->MaterialFields();
        for (const auto& [k, v] : m_Floats) {
            if (auto* f = FindField(fields, k)) WriteField(m_MaterialCpuBuffer, *f, &v, 4);
        }
        for (const auto& [k, v] : m_Vec2s)  {
            if (auto* f = FindField(fields, k)) WriteField(m_MaterialCpuBuffer, *f, &v, 8);
        }
        for (const auto& [k, v] : m_Vec3s)  {
            if (auto* f = FindField(fields, k)) WriteField(m_MaterialCpuBuffer, *f, &v, 12);
        }
        for (const auto& [k, v] : m_Vec4s)  {
            if (auto* f = FindField(fields, k)) WriteField(m_MaterialCpuBuffer, *f, &v, 16);
        }
        for (const auto& [k, v] : m_Mat4s)  {
            if (auto* f = FindField(fields, k)) WriteField(m_MaterialCpuBuffer, *f, v.Data(), 64);
        }

        if (m_MaterialUbo && !m_MaterialCpuBuffer.empty()) {
            m_MaterialUbo->Update(m_MaterialCpuBuffer.data(),
                                  m_MaterialCpuBuffer.size(), 0);
            dev->BindUniformBuffer(kMaterialConstantsBinding, m_MaterialUbo.get());
        }

        // Текстуры: slot из reflection, ручной unit игнорируется.
        // GLSL ES 3.0 не поддерживает `layout(binding=N)` для sampler'ов -
        // texture unit нужно ассоциировать с sampler'ом через glUniform1i.
        const auto& samplers = m_Shader->Samplers();
        for (auto& b : m_Textures) {
            if (auto* s = FindSampler(samplers, b.uniformName)) {
                std::shared_ptr<Texture> tex = b.texture;
                if (b.isDefault)
                    if (auto global = GlobalTexture(b.uniformName)) tex = std::move(global);
                dev->BindTexture(s->unit, tex ? tex->Handle() : nullptr);
                m_Shader->SetInt(b.uniformName.c_str(), (int)s->unit);
            }
        }
        // Sampler'ы, которых материал не задал, - глобальные текстуры
        // (SetGlobalTexture): карта теней _ShadowMap и т.п.
        for (const auto& s : samplers) {
            bool own = false;
            for (const auto& b : m_Textures) own = own || b.uniformName == s.name;
            if (own) continue;
            std::shared_ptr<Texture> tex = GlobalTexture(s.name);
            // AO кадра нет (выключен, вне экранной камеры) - без затенения.
            if (!tex && (s.name == kAmbientOcclusionTextureName || s.name == "_EnvironmentGGX" ||
                         s.name == "_EnvironmentBRDF" || s.name == "_ForwardLights")) tex = Texture::White();
            if (tex) {
                dev->BindTexture(s.unit, tex->Handle());
                m_Shader->SetInt(s.name.c_str(), (int)s.unit);
            }
        }
    }
}

} // namespace Fire2D::Graphics
