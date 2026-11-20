#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Graphics/Color.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Fire2D::IO { struct FmeshView; }

namespace Fire2D::Graphics {

class Material;
class Mesh;
class Skeleton;
class Texture;

// Материал так, как он описан в файле модели (glTF / FBX / OBJ) - до выбора
// шейдера. Цвета - author-значения (sRGB), как у Color по всему движку.
struct ImportedMaterial {
    enum class AlphaMode : uint8_t { Opaque, Mask, Blend };

    std::string              name;
    Color                    baseColor   = Color::White();
    Color                    emission    = Color::Black();   // rgb, допускает > 1
    float                    smoothness  = 0.5f;
    float                    metallic    = 0.0f;
    float                    specular    = 0.5f;   // 0.5 = F0 4% (Blender), 0 = матовый
    float                    alphaCutoff = 0.5f;
    AlphaMode                alphaMode   = AlphaMode::Opaque;
    bool                     doubleSided = false;
    std::shared_ptr<Texture> baseColorTexture;     // null = без текстуры
};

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
    std::vector<ImportedMaterial>          importedMaterials;  // по материалам файла
    // Материал файла сабмеша i (индекс в importedMaterials): свои материалы
    // по описанию из файла - importedMaterials[subMeshMaterials[i]].
    std::vector<uint32_t>                  subMeshMaterials;
    std::shared_ptr<const Skeleton>        skeleton;           // null - без костей

    // Материал built-in SimpleLit по описанию из файла: _MainTex, _Tint,
    // _Metallic, _Smoothness, _Specular, _EmissionColor; Mask → ALPHA_TEST +
    // _Cutoff. Blend в v1 рисуется как Opaque, doubleSided - с отсечением
    // задних граней (у SimpleLit фиксированный cull).
    static std::shared_ptr<Material> CreateLitMaterial(const ImportedMaterial& info);

    // Текстура таблицы .fmesh по индексу (встроенная или по пути) - решает
    // вызывающий (AssetManager: кэш, путь относительно модели, sRGB).
    using TextureResolver = std::function<std::shared_ptr<Texture>(uint32_t textureIndex)>;

    // Сборка из разобранного .fmesh и уже созданного меша.
    static std::shared_ptr<Model> FromFmesh(const IO::FmeshView& view,
                                            std::shared_ptr<Mesh> mesh,
                                            const TextureResolver& resolveTexture);
};

} // namespace Fire2D::Graphics
