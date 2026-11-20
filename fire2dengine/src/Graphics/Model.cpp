#include "Fire2D/Graphics/Model.h"
#include "Fire2D/Graphics/Skeleton.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/IO/Mesh/Fmesh.h"

namespace Fire2D::Graphics {

std::shared_ptr<Material> Model::CreateLitMaterial(const ImportedMaterial& info) {
    auto shader = BuiltinShaders::SimpleLit();
    if (!shader) return nullptr;
    auto mat = std::make_shared<Material>(shader);
    mat->SetColor("_Tint", info.baseColor);
    mat->SetFloat("_Metallic",   info.metallic);
    mat->SetFloat("_Smoothness", info.smoothness);
    mat->SetFloat("_Specular",   info.specular);
    mat->SetColor("_EmissionColor", Color{ info.emission.r, info.emission.g, info.emission.b, 1.0f });
    if (info.baseColorTexture) mat->SetTexture("_MainTex", info.baseColorTexture);
    if (info.alphaMode == ImportedMaterial::AlphaMode::Mask) {
        mat->EnableKeyword("ALPHA_TEST");
        mat->SetFloat("_Cutoff", info.alphaCutoff);
    }
    return mat;
}

std::shared_ptr<Model> Model::FromFmesh(const IO::FmeshView& view, std::shared_ptr<Mesh> mesh,
                                        const TextureResolver& resolveTexture) {
    if (!mesh) return nullptr;
    auto model  = std::make_shared<Model>();
    model->mesh = std::move(mesh);
    if (view.header.boneCount > 0)
        model->skeleton = std::make_shared<const Skeleton>(Skeleton::FromFmesh(view));

    const IO::FmeshHeader& h = view.header;
    std::vector<std::shared_ptr<Texture>> textures(h.textureCount);
    std::vector<bool>                     resolved(h.textureCount, false);
    auto textureAt = [&](int32_t index) -> std::shared_ptr<Texture> {
        if (index < 0 || uint32_t(index) >= h.textureCount || !resolveTexture) return nullptr;
        if (!resolved[size_t(index)]) {
            textures[size_t(index)] = resolveTexture(uint32_t(index));
            resolved[size_t(index)] = true;
        }
        return textures[size_t(index)];
    };

    std::vector<std::shared_ptr<Material>> byFileMaterial;
    model->importedMaterials.reserve(h.materialCount);
    byFileMaterial.reserve(h.materialCount);
    for (uint32_t i = 0; i < h.materialCount; ++i) {
        const IO::FmeshMaterial m = view.Material(i);
        ImportedMaterial info;
        info.name        = std::string(view.MaterialName(m));
        info.baseColor   = { m.baseColor[0], m.baseColor[1], m.baseColor[2], m.baseColor[3] };
        info.emission    = { m.emission[0], m.emission[1], m.emission[2], 1.0f };
        info.smoothness  = m.smoothness;
        info.metallic    = m.metallic;
        info.specular    = m.specular;
        info.alphaCutoff = m.alphaCutoff;
        info.alphaMode   = ImportedMaterial::AlphaMode(m.alphaMode);
        info.doubleSided = m.doubleSided != 0;
        info.baseColorTexture = textureAt(m.baseColorTexture);
        byFileMaterial.push_back(CreateLitMaterial(info));
        model->importedMaterials.push_back(std::move(info));
    }

    model->materials.reserve(h.subMeshCount);
    model->subMeshMaterials.reserve(h.subMeshCount);
    for (uint32_t s = 0; s < h.subMeshCount; ++s) {
        const uint32_t m = view.SubMesh(s).materialIndex;
        model->materials.push_back(byFileMaterial[m]);
        model->subMeshMaterials.push_back(m);
    }
    return model;
}

} // namespace Fire2D::Graphics
