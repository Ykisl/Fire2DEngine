#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/IO/Mesh/ModelMaterial.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace Fire2D::IO { struct ModelData; }

namespace Fire2D::Graphics {

class Material;
class Mesh;
class Skeleton;
class Texture;

// Импортированная модель (Unity: префаб из FBX без иерархии) - меш +
// материалы, созданные по описанию из файла (+ скелет у скинированной
// модели). Обычно грузится через Assets::LoadModel и надевается на
// MeshRenderer (скинированная - на SkinnedMeshRenderer, он создаёт кости):
//
//   auto model = Assets::LoadModel("fres://Models/Ship");
//   auto* mr   = AddComponent<MeshRenderer>();
//   mr->SetModel(*model);                  // mesh + materials по сабмешам
//
// materials[i] рисует сабмеш i (Unity sharedMaterials). Материалы общие для
// всех, кто взял модель из кэша - для своего цвета на одном объекте
// скопируй материал (std::make_shared<Material>(*model->materials[0])).
class FIRE2D_EXPORT Model {
public:
    std::shared_ptr<Mesh>                  mesh;
    std::vector<std::shared_ptr<Material>> materials;          // по сабмешам
    std::vector<IO::ModelMaterial>         importedMaterials;  // описания из файла, по материалам файла
    // Материал файла сабмеша i (индекс в importedMaterials): свои материалы
    // по описанию из файла - importedMaterials[subMeshMaterials[i]].
    std::vector<uint32_t>                  subMeshMaterials;
    // Текстуры модели по индексу ModelMaterial::baseColorTexture (null - не
    // найдена / не нужна ни одному материалу).
    std::vector<std::shared_ptr<Texture>>  textures;
    std::shared_ptr<const Skeleton>        skeleton;           // null - без костей

    // Текстура по индексу из описания материала (-1 / нет - null).
    std::shared_ptr<Texture> TextureAt(int32_t index) const {
        return index >= 0 && size_t(index) < textures.size() ? textures[size_t(index)] : nullptr;
    }

    // Материал built-in SimpleLit по описанию из файла: _MainTex, _Tint,
    // _Metallic, _Smoothness, _Specular, _EmissionColor; Mask → ALPHA_TEST +
    // _Cutoff. Blend в v1 рисуется как Opaque, doubleSided - с отсечением
    // задних граней (у SimpleLit фиксированный cull).
    static std::shared_ptr<Material> CreateLitMaterial(const IO::ModelMaterial& info,
                                                       std::shared_ptr<Texture> baseColorTexture = nullptr);

    // Текстура модели по индексу (встроенная или по пути) - решает вызывающий
    // (AssetManager: кэш, путь относительно модели, sRGB).
    using TextureResolver = std::function<std::shared_ptr<Texture>(uint32_t textureIndex)>;

    // Сборка из данных модели и уже созданного меша (Mesh::Create(data.mesh)):
    // скелет, текстуры (только нужные материалам), материалы SimpleLit.
    static std::shared_ptr<Model> Create(const IO::ModelData& data, std::shared_ptr<Mesh> mesh,
                                         const TextureResolver& resolveTexture);
};

} // namespace Fire2D::Graphics
