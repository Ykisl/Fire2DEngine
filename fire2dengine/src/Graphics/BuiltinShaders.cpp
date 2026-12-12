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
    extern const std::uint8_t kShader_Skybox_Panoramic[];     extern const std::size_t kShader_Skybox_Panoramic_Size;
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

struct Builtin {
    std::string_view uri;
    const std::uint8_t* blob;
    std::size_t size;
    std::weak_ptr<Shader> cached;

    std::shared_ptr<Shader> Load() {
        if (auto shader = cached.lock()) return shader;
        auto shader = FromBlob(blob,size);
        cached = shader;
        return shader;
    }
};

Builtin kSprite{"builtin://Shaders/Sprite", Shading::kShader_Sprite, Shading::kShader_Sprite_Size, {}};
Builtin kLine{"builtin://Shaders/Line", Shading::kShader_Line, Shading::kShader_Line_Size, {}};
Builtin kFinalPost{"builtin://Shaders/FinalPost", Shading::kShader_FinalPost, Shading::kShader_FinalPost_Size, {}};
Builtin kBlit{"builtin://Shaders/Blit", Shading::kShader_Blit, Shading::kShader_Blit_Size, {}};
Builtin kColorGradingLut{"builtin://Shaders/ColorGradingLut", Shading::kShader_ColorGradingLut, Shading::kShader_ColorGradingLut_Size, {}};
Builtin kMaskResolve{"builtin://Shaders/MaskResolve", Shading::kShader_MaskResolve, Shading::kShader_MaskResolve_Size, {}};
Builtin kUnlit{"builtin://Shaders/Unlit", Shading::kShader_Unlit, Shading::kShader_Unlit_Size, {}};
Builtin kRefraction{"builtin://Shaders/Refraction", Shading::kShader_Refraction, Shading::kShader_Refraction_Size, {}};
Builtin kSkybox{"builtin://Shaders/Skybox/Panoramic", Shading::kShader_Skybox_Panoramic, Shading::kShader_Skybox_Panoramic_Size, {}};
Builtin kSimpleLit{"builtin://Shaders/SimpleLit", Shading::kShader_SimpleLit, Shading::kShader_SimpleLit_Size, {}};
Builtin kLit{"builtin://Shaders/Lit", Shading::kShader_Lit, Shading::kShader_Lit_Size, {}};
Builtin kShadowCaster{"builtin://Shaders/ShadowCaster", Shading::kShader_ShadowCaster, Shading::kShader_ShadowCaster_Size, {}};
Builtin kShadowCasterTwoSided{"builtin://Shaders/ShadowCasterTwoSided", Shading::kShader_ShadowCasterTwoSided, Shading::kShader_ShadowCasterTwoSided_Size, {}};
Builtin kDepthNormals{"builtin://Shaders/DepthNormals", Shading::kShader_DepthNormals, Shading::kShader_DepthNormals_Size, {}};
Builtin kDepthNormalsTwoSided{"builtin://Shaders/DepthNormalsTwoSided", Shading::kShader_DepthNormalsTwoSided, Shading::kShader_DepthNormalsTwoSided_Size, {}};
Builtin kAmbientOcclusion{"builtin://Shaders/AmbientOcclusion", Shading::kShader_AmbientOcclusion, Shading::kShader_AmbientOcclusion_Size, {}};
Builtin kBloom{"builtin://Shaders/Bloom", Shading::kShader_Bloom, Shading::kShader_Bloom_Size, {}};
Builtin kVolumetricFog{"builtin://Shaders/VolumetricFog", Shading::kShader_VolumetricFog, Shading::kShader_VolumetricFog_Size, {}};
Builtin kLensFlare{"builtin://Shaders/LensFlare", Shading::kShader_LensFlare, Shading::kShader_LensFlare_Size, {}};

Builtin* const entries[] = {
    &kSprite, &kLine, &kFinalPost, &kBlit,
    &kColorGradingLut, &kMaskResolve, &kUnlit, &kRefraction,
    &kSkybox, &kSimpleLit, &kLit, &kShadowCaster, &kShadowCasterTwoSided,
    &kDepthNormals, &kDepthNormalsTwoSided, &kAmbientOcclusion, &kBloom,
    &kVolumetricFog, &kLensFlare,
};
} // namespace

std::string_view UriOf(const std::shared_ptr<Shader>& shader) {
    if (shader) for (auto* entry : entries)
        if (entry->cached.lock() == shader) return entry->uri;
    return {};
}

std::shared_ptr<Shader> LoadByUri(std::string_view uri) {
    if (uri=="builtin://Shaders/Skybox") return kSkybox.Load();
    for (auto* entry : entries)
        if (entry->uri == uri) return entry->Load();
    return {};
}

std::shared_ptr<Shader> Sprite() { return kSprite.Load(); }
std::shared_ptr<Shader> Line() { return kLine.Load(); }
std::shared_ptr<Shader> FinalPost() { return kFinalPost.Load(); }
std::shared_ptr<Shader> Blit() { return kBlit.Load(); }
std::shared_ptr<Shader> ColorGradingLut() { return kColorGradingLut.Load(); }
std::shared_ptr<Shader> MaskResolve() { return kMaskResolve.Load(); }
std::shared_ptr<Shader> Unlit() { return kUnlit.Load(); }
std::shared_ptr<Shader> Refraction() { return kRefraction.Load(); }
std::shared_ptr<Shader> SimpleLit() { return kSimpleLit.Load(); }
std::shared_ptr<Shader> Lit() { return kLit.Load(); }
std::shared_ptr<Shader> ShadowCaster(bool twoSided) {
    return (twoSided ? kShadowCasterTwoSided : kShadowCaster).Load();
}
std::shared_ptr<Shader> DepthNormals(bool twoSided) {
    return (twoSided ? kDepthNormalsTwoSided : kDepthNormals).Load();
}
std::shared_ptr<Shader> AmbientOcclusion() { return kAmbientOcclusion.Load(); }
std::shared_ptr<Shader> Bloom() { return kBloom.Load(); }
std::shared_ptr<Shader> VolumetricFog() { return kVolumetricFog.Load(); }
std::shared_ptr<Shader> LensFlare() { return kLensFlare.Load(); }

std::shared_ptr<Shader> SDFText(const RHI::VertexLayout& vertexLayout) {
    return FromBlob(Shading::kShader_SDF_Text, Shading::kShader_SDF_Text_Size, vertexLayout);
}

} // namespace Fire2D::Graphics::BuiltinShaders
