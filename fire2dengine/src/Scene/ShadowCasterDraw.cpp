#include "ShadowCasterDraw.h"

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

// Материал отбрасывателя под источник: вариант по отсечению граней, вырез
// альфой - значения источника на этот кадр.
Graphics::Material* PrepareCaster(std::shared_ptr<Graphics::Material>& slot,
                                  const Graphics::Material& source, bool twoSided) {
    auto shader = Graphics::BuiltinShaders::ShadowCaster(twoSided);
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

} // namespace

bool CanCastShadowsWith(const Graphics::Mesh& mesh) {
    const Graphics::VertexAttributes& a = mesh.GetVertexAttributes();
    return a.stride == sizeof(Graphics::VertexLit) && a.normal >= 0;
}

void DrawShadowCasterSubMeshes(const Graphics::Mesh& mesh, ShadowCastingMode mode,
                               const std::function<Graphics::Material*(uint32_t)>& materialFor,
                               std::vector<std::shared_ptr<Graphics::Material>>& casterMaterials) {
    if (mode == ShadowCastingMode::Off) return;
    if (!CanCastShadowsWith(mesh)) {
        static bool warned = false;
        if (!warned) {
            warned = true;
            FIRE2D_WARN("Shadows: a mesh without the VertexLit layout casts no shadow "
                        "(the built-in shadow caster reads position + normal)");
        }
        return;
    }
    const uint32_t subMeshes = mesh.SubMeshCount();
    if (casterMaterials.size() < subMeshes) casterMaterials.resize(subMeshes);
    for (uint32_t i = 0; i < subMeshes; ++i) {
        const Graphics::Material* source = materialFor(i);
        if (!source || source->RenderQueue() >= kTransparentQueue) continue;
        const Graphics::Shader* sourceShader = source->GetShader();
        const bool twoSided = mode == ShadowCastingMode::TwoSided
            || (sourceShader && sourceShader->PassCullMode(0) == RHI::CullMode::Off);
        if (Graphics::Material* caster = PrepareCaster(casterMaterials[i], *source, twoSided))
            mesh.DrawSubMesh(i, *caster);
    }
}

} // namespace Fire2D::detail
