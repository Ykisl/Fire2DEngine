#include "Fire2D/Graphics/Model.h"
#include "Fire2D/Graphics/Skeleton.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Graphics/BuiltinShaders.h"
#include "Fire2D/Graphics/Material.h"
#include "Fire2D/Graphics/Mesh.h"
#include "Fire2D/Graphics/Texture.h"
#include "Fire2D/IO/Mesh/ModelData.h"

namespace Fire2D::Graphics {

std::shared_ptr<Material> Model::CreateMaterial(const IO::ModelMaterial& info) const {
    auto shader = info.physicallyBased ? BuiltinShaders::Lit() : BuiltinShaders::SimpleLit();
    if (!shader) return nullptr;
    auto mat = std::make_shared<Material>(shader);
    mat->SetColor("_Tint", info.baseColor);
    mat->SetFloat("_Metallic",   info.metallic);
    mat->SetFloat("_Smoothness", info.smoothness);
    mat->SetColor("_EmissionColor", Color{ info.emission.r, info.emission.g, info.emission.b, 1.0f });
    if (auto t = TextureAt(info.baseColorTexture)) mat->SetTexture("_MainTex", std::move(t));
    if (auto t = TextureAt(info.emissionTexture))  mat->SetTexture("_EmissionMap", std::move(t));
    if (auto t = TextureAt(info.normalTexture)) {
        mat->SetTexture("_BumpMap", std::move(t));
        mat->SetFloat("_BumpScale", info.normalScale);
        mat->EnableKeyword("_NORMALMAP");
    }
    if (info.physicallyBased) {
        if (auto t = TextureAt(info.metallicRoughnessTexture)) mat->SetTexture("_MetallicRoughnessMap", std::move(t));
        if (auto t = TextureAt(info.occlusionTexture))         mat->SetTexture("_OcclusionMap", std::move(t));
        mat->SetFloat("_OcclusionStrength", info.occlusionStrength);
    } else {
        mat->SetFloat("_Specular", info.specular);
    }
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

    // Текстуры - только те, что берут материалы (по разу), в цветовом пространстве своей
    // роли: цвет (base, emission) - sRGB, данные (metallic-roughness, occlusion, нормали) -
    // linear.
    enum : int8_t { kUnused = -1, kLinear = 0, kSrgb = 1 };
    std::vector<int8_t> role(data.textures.size(), kUnused);
    auto use = [&](int32_t t, bool srgb, const IO::ModelMaterial& m) {
        if (t < 0 || size_t(t) >= role.size()) return;
        const int8_t want = srgb ? kSrgb : kLinear;
        if (role[size_t(t)] == kUnused) role[size_t(t)] = want;
        else if (role[size_t(t)] != want)
            FIRE2D_WARN("Model: texture " + std::to_string(t) + " of material '" + m.name +
                        "' is both a color and a data map - loaded as " +
                        (role[size_t(t)] == kSrgb ? "sRGB" : "linear"));
    };
    for (const IO::ModelMaterial& m : data.materials) {
        use(m.baseColorTexture, true, m);
        use(m.emissionTexture,  true, m);
        use(m.normalTexture,    false, m);
        if (m.physicallyBased) {
            use(m.metallicRoughnessTexture, false, m);
            use(m.occlusionTexture,         false, m);
        }
    }
    model->textures.resize(data.textures.size());
    if (resolveTexture)
        for (size_t t = 0; t < role.size(); ++t)
            if (role[t] != kUnused) model->textures[t] = resolveTexture(uint32_t(t), role[t] == kSrgb);

    model->importedMaterials = data.materials;
    std::vector<std::shared_ptr<Material>> byFileMaterial;
    byFileMaterial.reserve(data.materials.size());
    for (const IO::ModelMaterial& m : data.materials)
        byFileMaterial.push_back(model->CreateMaterial(m));

    model->subMeshMaterials = data.subMeshMaterials;
    model->materials.reserve(data.subMeshMaterials.size());
    for (uint32_t m : data.subMeshMaterials) model->materials.push_back(byFileMaterial[m]);
    return model;
}

} // namespace Fire2D::Graphics
