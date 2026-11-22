#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/IO/Shader/ShaderSerialization.h"

#include <cstddef>
#include <cstdint>

namespace Fire2D::Shading {
    // .fgs байт-массивы, генерируются Fire2DShaderc'ом при билде
    // (fire2d_add_shader в fire2dengine/CMakeLists.txt).
    extern const std::uint8_t kShader_Sprite[];        extern const std::size_t kShader_Sprite_Size;
    extern const std::uint8_t kShader_Line[];          extern const std::size_t kShader_Line_Size;
    extern const std::uint8_t kShader_SDF_Text[];      extern const std::size_t kShader_SDF_Text_Size;
    extern const std::uint8_t kShader_FinalPost[];     extern const std::size_t kShader_FinalPost_Size;
    extern const std::uint8_t kShader_Blit[];          extern const std::size_t kShader_Blit_Size;
    extern const std::uint8_t kShader_ColorGradingLut[]; extern const std::size_t kShader_ColorGradingLut_Size;
    extern const std::uint8_t kShader_MaskResolve[];   extern const std::size_t kShader_MaskResolve_Size;
    extern const std::uint8_t kShader_Unlit[];         extern const std::size_t kShader_Unlit_Size;
    extern const std::uint8_t kShader_Refraction[];    extern const std::size_t kShader_Refraction_Size;
    extern const std::uint8_t kShader_SimpleLit[];     extern const std::size_t kShader_SimpleLit_Size;
    extern const std::uint8_t kShader_Lit[];           extern const std::size_t kShader_Lit_Size;
    extern const std::uint8_t kShader_ShadowCaster[];  extern const std::size_t kShader_ShadowCaster_Size;
    extern const std::uint8_t kShader_ShadowCasterTwoSided[];
    extern const std::size_t  kShader_ShadowCasterTwoSided_Size;
    extern const std::uint8_t kShader_DepthNormals[];  extern const std::size_t kShader_DepthNormals_Size;
    extern const std::uint8_t kShader_DepthNormalsTwoSided[];
    extern const std::size_t  kShader_DepthNormalsTwoSided_Size;
    extern const std::uint8_t kShader_AmbientOcclusion[]; extern const std::size_t kShader_AmbientOcclusion_Size;
    extern const std::uint8_t kShader_Bloom[];         extern const std::size_t kShader_Bloom_Size;
    extern const std::uint8_t kShader_VolumetricFog[]; extern const std::size_t kShader_VolumetricFog_Size;
    extern const std::uint8_t kShader_LensFlare[];     extern const std::size_t kShader_LensFlare_Size;
}

namespace Fire2D::Graphics::BuiltinShaders {
namespace {

// Встроенный .fgs-массив -> шейдер.
std::shared_ptr<Shader> FromBlob(const std::uint8_t* blob, std::size_t size,
                                 const RHI::VertexLayout& vertexLayout = {}) {
    IO::ShaderData data;
    std::string    error;
    if (!IO::ReadShaderData(blob, size, data, &error)) {
        FIRE2D_ERROR("BuiltinShaders: " + error);
        return nullptr;
    }
    return Shader::Create(data, vertexLayout);
}

// weak_ptr-кэш: переиспользуем живой экземпляр, пересоздаём после релиза.
std::shared_ptr<Shader> Cached(std::weak_ptr<Shader>& slot,
                               const std::uint8_t* blob, std::size_t size) {
    if (auto s = slot.lock()) return s;
    auto s = FromBlob(blob, size);
    slot = s;
    return s;
}

} // namespace

std::shared_ptr<Shader> Sprite() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_Sprite, Shading::kShader_Sprite_Size);
}

std::shared_ptr<Shader> Line() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_Line, Shading::kShader_Line_Size);
}

std::shared_ptr<Shader> FinalPost() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_FinalPost, Shading::kShader_FinalPost_Size);
}

std::shared_ptr<Shader> Blit() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_Blit, Shading::kShader_Blit_Size);
}

std::shared_ptr<Shader> ColorGradingLut() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_ColorGradingLut, Shading::kShader_ColorGradingLut_Size);
}

std::shared_ptr<Shader> MaskResolve() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_MaskResolve, Shading::kShader_MaskResolve_Size);
}

std::shared_ptr<Shader> SDFText(const RHI::VertexLayout& vertexLayout) {
    // Без кэша: layout - параметр (разные callers могли бы передать разный),
    // а конструируется он редко (раз на Canvas).
    return FromBlob(Shading::kShader_SDF_Text, Shading::kShader_SDF_Text_Size, vertexLayout);
}

std::shared_ptr<Shader> Unlit() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_Unlit, Shading::kShader_Unlit_Size);
}

std::shared_ptr<Shader> Refraction() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_Refraction, Shading::kShader_Refraction_Size);
}

std::shared_ptr<Shader> SimpleLit() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_SimpleLit, Shading::kShader_SimpleLit_Size);
}

std::shared_ptr<Shader> Lit() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_Lit, Shading::kShader_Lit_Size);
}

std::shared_ptr<Shader> ShadowCaster(bool twoSided) {
    static std::weak_ptr<Shader> cache, cacheTwoSided;
    return twoSided
        ? Cached(cacheTwoSided, Shading::kShader_ShadowCasterTwoSided, Shading::kShader_ShadowCasterTwoSided_Size)
        : Cached(cache, Shading::kShader_ShadowCaster, Shading::kShader_ShadowCaster_Size);
}

std::shared_ptr<Shader> DepthNormals(bool twoSided) {
    static std::weak_ptr<Shader> cache, cacheTwoSided;
    return twoSided
        ? Cached(cacheTwoSided, Shading::kShader_DepthNormalsTwoSided, Shading::kShader_DepthNormalsTwoSided_Size)
        : Cached(cache, Shading::kShader_DepthNormals, Shading::kShader_DepthNormals_Size);
}

std::shared_ptr<Shader> AmbientOcclusion() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_AmbientOcclusion, Shading::kShader_AmbientOcclusion_Size);
}

std::shared_ptr<Shader> Bloom() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_Bloom, Shading::kShader_Bloom_Size);
}

std::shared_ptr<Shader> VolumetricFog() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_VolumetricFog, Shading::kShader_VolumetricFog_Size);
}

std::shared_ptr<Shader> LensFlare() {
    static std::weak_ptr<Shader> cache;
    return Cached(cache, Shading::kShader_LensFlare, Shading::kShader_LensFlare_Size);
}

} // namespace Fire2D::Graphics::BuiltinShaders
