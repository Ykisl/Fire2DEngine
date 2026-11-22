#include "BuiltinPassDraw.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Shader.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/Graphics/VertexLit.h"

namespace Fire2D::detail {

namespace {

constexpr int kTransparentQueue = 2500;

using ShaderFor = std::shared_ptr<Graphics::Shader> (*)(bool twoSided);

// Материал прохода под источник: вариант по отсечению граней, вырез альфой -
// значения источника на этот кадр.
Graphics::Material* PreparePassMaterial(std::shared_ptr<Graphics::Material>& slot,
                                        const Graphics::Material& source,
                                        std::shared_ptr<Graphics::Shader> shader) {
    if (!shader) return nullptr;
    if (!slot || slot->GetShader() != shader.get())
        slot = std::make_shared<Graphics::Material>(shader);

    if (source.IsKeywordEnabled("ALPHA_TEST")) {
        slot->EnableKeyword("ALPHA_TEST");
        auto tex = source.GetTexture("_MainTex");
        slot->SetTexture("_MainTex", tex ? tex : Graphics::Texture::White(), 0);
        // Цвет - как хранится у источника (уже в render-space).
        slot->SetVec4("_Tint", source.GetVec4("_Tint", { 1.0f, 1.0f, 1.0f, 1.0f }));
        slot->SetFloat("_Cutoff", source.GetFloat("_Cutoff", 0.5f));
    } else {
        slot->DisableKeyword("ALPHA_TEST");
    }
    return slot.get();
}

// Сабмеши в проходе mode: свой pass шейдера материала, иначе встроенный shaderFor.
// Возвращает true, если встроенному не подошла раскладка вершин.
bool DrawSubMeshesInPass(const Graphics::Mesh& mesh, Graphics::ShaderLightMode mode, bool forceTwoSided,
                         ShaderFor shaderFor,
                         const std::function<Graphics::Material*(uint32_t)>& materialFor,
                         std::vector<std::shared_ptr<Graphics::Material>>& passMaterials) {
    const bool     builtinLayout = CanDrawBuiltinPassWith(mesh);
    const uint32_t subMeshes     = mesh.SubMeshCount();
    if (passMaterials.size() < subMeshes) passMaterials.resize(subMeshes);
    bool missedLayout = false;
    for (uint32_t i = 0; i < subMeshes; ++i) {
        Graphics::Material* source = materialFor(i);
        if (!source) continue;
        const int own = source->FindPass(mode);
        if (own >= 0 && (mode == Graphics::ShaderLightMode::ShadowCaster
                         || source->RenderQueue() < kTransparentQueue)) {
            mesh.DrawSubMeshPass(i, *source, uint32_t(own));
            continue;
        }
        if (source->RenderQueue() >= kTransparentQueue) continue;
        if (!builtinLayout) { missedLayout = true; continue; }
        const Graphics::Shader* sourceShader = source->GetShader();
        const int  forward  = sourceShader ? sourceShader->FindPass(Graphics::ShaderLightMode::Forward) : -1;
        const bool twoSided = forceTwoSided
            || (forward >= 0 && sourceShader->PassCullMode(uint32_t(forward)) == RHI::CullMode::Off);
        if (Graphics::Material* m = PreparePassMaterial(passMaterials[i], *source, shaderFor(twoSided)))
            mesh.DrawSubMesh(i, *m);
    }
    return missedLayout;
}

} // namespace

bool CanDrawBuiltinPassWith(const Graphics::Mesh& mesh) {
    const Graphics::VertexAttributes& a = mesh.GetVertexAttributes();
    return a.stride == sizeof(Graphics::VertexLit) && a.normal >= 0;
}

bool CanDrawEnginePass(const Graphics::Mesh& mesh, Graphics::ShaderLightMode mode,
                       const std::function<Graphics::Material*(uint32_t)>& materialFor) {
    if (CanDrawBuiltinPassWith(mesh)) return true;
    for (uint32_t i = 0; i < mesh.SubMeshCount(); ++i)
        if (const Graphics::Material* m = materialFor(i); m && m->FindPass(mode) >= 0) return true;
    return false;
}

void DrawShadowCasterSubMeshes(const Graphics::Mesh& mesh, ShadowCastingMode mode,
                               const std::function<Graphics::Material*(uint32_t)>& materialFor,
                               std::vector<std::shared_ptr<Graphics::Material>>& passMaterials) {
    if (mode == ShadowCastingMode::Off) return;
    if (DrawSubMeshesInPass(mesh, Graphics::ShaderLightMode::ShadowCaster, mode == ShadowCastingMode::TwoSided,
                            &Graphics::BuiltinShaders::ShadowCaster, materialFor, passMaterials)) {
        static bool warned = false;
        if (!warned) {
            warned = true;
            FIRE2D_WARN("Shadows: a mesh without the VertexLit layout casts no shadow "
                        "(the built-in shadow caster reads position + normal; give the shader "
                        "its own pass with tags { \"LightMode\" = \"ShadowCaster\" })");
        }
    }
}

void DrawDepthNormalsSubMeshes(const Graphics::Mesh& mesh,
                               const std::function<Graphics::Material*(uint32_t)>& materialFor,
                               std::vector<std::shared_ptr<Graphics::Material>>& passMaterials) {
    DrawSubMeshesInPass(mesh, Graphics::ShaderLightMode::DepthNormals, /*forceTwoSided=*/false,
                        &Graphics::BuiltinShaders::DepthNormals, materialFor, passMaterials);
}

} // namespace Fire2D::detail
