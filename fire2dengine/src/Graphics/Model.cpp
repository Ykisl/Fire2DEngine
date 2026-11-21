#include "Fire2D/Graphics/Model.h"
#include "Fire2D/Graphics/Skeleton.h"

#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/IO/Mesh/ModelData.h"

namespace Fire2D::Graphics {

std::shared_ptr<Material> Model::CreateLitMaterial(const IO::ModelMaterial& info,
                                                   std::shared_ptr<Texture> baseColorTexture) {
    auto shader = BuiltinShaders::SimpleLit();
    if (!shader) return nullptr;
    auto mat = std::make_shared<Material>(shader);
    mat->SetColor("_Tint", info.baseColor);
    mat->SetFloat("_Metallic",   info.metallic);
    mat->SetFloat("_Smoothness", info.smoothness);
    mat->SetFloat("_Specular",   info.specular);
    mat->SetColor("_EmissionColor", Color{ info.emission.r, info.emission.g, info.emission.b, 1.0f });
    if (baseColorTexture) mat->SetTexture("_MainTex", std::move(baseColorTexture));
    if (info.alphaMode == IO::ModelMaterial::AlphaMode::Mask) {
        mat->EnableKeyword("ALPHA_TEST");
        mat->SetFloat("_Cutoff", info.alphaCutoff);
    }
    return mat;
}

std::shared_ptr<Model> Model::Create(const IO::ModelData& data, std::shared_ptr<Mesh> mesh,
                                     const TextureResolver& resolveTexture) {
    if (!mesh) return nullptr;
    auto model  = std::make_shared<Model>();
    model->mesh = std::move(mesh);
    if (!data.bones.empty()) {
        auto skeleton   = std::make_shared<Skeleton>();
        skeleton->bones = data.bones;
        model->skeleton = std::move(skeleton);
    }

    // Текстуры - только те, что нужны материалам (по разу).
    model->textures.resize(data.textures.size());
    std::vector<bool> resolved(data.textures.size(), false);
    for (const IO::ModelMaterial& m : data.materials) {
        const int32_t t = m.baseColorTexture;
        if (t < 0 || size_t(t) >= data.textures.size() || resolved[size_t(t)] || !resolveTexture) continue;
        model->textures[size_t(t)] = resolveTexture(uint32_t(t));
        resolved[size_t(t)] = true;
    }

    model->importedMaterials = data.materials;
    std::vector<std::shared_ptr<Material>> byFileMaterial;
    byFileMaterial.reserve(data.materials.size());
    for (const IO::ModelMaterial& m : data.materials)
        byFileMaterial.push_back(CreateLitMaterial(m, model->TextureAt(m.baseColorTexture)));

    model->subMeshMaterials = data.subMeshMaterials;
    model->materials.reserve(data.subMeshMaterials.size());
    for (uint32_t m : data.subMeshMaterials) model->materials.push_back(byFileMaterial[m]);
    return model;
}

} // namespace Fire2D::Graphics
