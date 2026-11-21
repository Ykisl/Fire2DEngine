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

void DrawOpaqueSubMeshesWith(const Graphics::Mesh& mesh, bool forceTwoSided, ShaderFor shaderFor,
                             const std::function<Graphics::Material*(uint32_t)>& materialFor,
                             std::vector<std::shared_ptr<Graphics::Material>>& passMaterials) {
    const uint32_t subMeshes = mesh.SubMeshCount();
    if (passMaterials.size() < subMeshes) passMaterials.resize(subMeshes);
    for (uint32_t i = 0; i < subMeshes; ++i) {
        const Graphics::Material* source = materialFor(i);
        if (!source || source->RenderQueue() >= kTransparentQueue) continue;
        const Graphics::Shader* sourceShader = source->GetShader();
        const bool twoSided = forceTwoSided
            || (sourceShader && sourceShader->PassCullMode(0) == RHI::CullMode::Off);
        if (Graphics::Material* m = PreparePassMaterial(passMaterials[i], *source, shaderFor(twoSided)))
            mesh.DrawSubMesh(i, *m);
    }
}

} // namespace

bool CanDrawBuiltinPassWith(const Graphics::Mesh& mesh) {
    const Graphics::VertexAttributes& a = mesh.GetVertexAttributes();
    return a.stride == sizeof(Graphics::VertexLit) && a.normal >= 0;
}

void DrawShadowCasterSubMeshes(const Graphics::Mesh& mesh, ShadowCastingMode mode,
                               const std::function<Graphics::Material*(uint32_t)>& materialFor,
                               std::vector<std::shared_ptr<Graphics::Material>>& passMaterials) {
    if (mode == ShadowCastingMode::Off) return;
    if (!CanDrawBuiltinPassWith(mesh)) {
        static bool warned = false;
        if (!warned) {
            warned = true;
            FIRE2D_WARN("Shadows: a mesh without the VertexLit layout casts no shadow "
                        "(the built-in shadow caster reads position + normal)");
        }
        return;
    }
    DrawOpaqueSubMeshesWith(mesh, mode == ShadowCastingMode::TwoSided, &Graphics::BuiltinShaders::ShadowCaster,
                            materialFor, passMaterials);
}

void DrawDepthNormalsSubMeshes(const Graphics::Mesh& mesh,
                               const std::function<Graphics::Material*(uint32_t)>& materialFor,
                               std::vector<std::shared_ptr<Graphics::Material>>& passMaterials) {
    if (!CanDrawBuiltinPassWith(mesh)) return;
    DrawOpaqueSubMeshesWith(mesh, /*forceTwoSided=*/false, &Graphics::BuiltinShaders::DepthNormals,
                            materialFor, passMaterials);
}

} // namespace Fire2D::detail
