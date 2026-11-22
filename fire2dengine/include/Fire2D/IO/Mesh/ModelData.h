#pragma once

#include "Fire2D/Graphics/SkeletonBone.h"
#include "Fire2D/IO/Mesh/MeshData.h"
#include "Fire2D/IO/Mesh/ModelMaterial.h"
#include "Fire2D/IO/Mesh/ModelTexture.h"

#include <cstdint>
#include <string>
#include <vector>

// Модель на CPU - всё, что хранит модельный ассет (Unity: то, что импорт FBX
// кладёт в префаб - меш, описания материалов, текстуры, скелет). Её читает
// IO::ReadModelData и пишет импортёр (Fire2DMeshc, IO::WriteModelData);
// Assets::LoadModel создаёт из неё Graphics::Mesh + Graphics::Model.

namespace Fire2D::IO {

struct ModelData {
    MeshData                   mesh;
    std::vector<ModelMaterial> materials;          // хотя бы один
    std::vector<uint32_t>      subMeshMaterials;   // материал сабмеша i - индекс в materials
    std::vector<ModelTexture>  textures;
    // Скелет: кости в позе покоя, родитель раньше ребёнка; кость i - bindpose i
    // меша. Пусто - модель без костей (Graphics::Model::skeleton - из них).
    std::vector<Graphics::SkeletonBone> bones;

    // Сабмешей столько, сколько материалов у сабмешей; ссылки в пределах;
    // скелет согласован с bindposes меша. false - причина в error.
    bool IsValid(std::string* error = nullptr) const {
        auto fail = [&](const char* why) {
            if (error) *error = why;
            return false;
        };
        if (!mesh.IsValid(error))                  return false;
        if (materials.empty())                     return fail("no materials");
        const std::size_t subMeshCount = mesh.subMeshes.empty() ? 1 : mesh.subMeshes.size();
        if (subMeshMaterials.size() != subMeshCount)
                                                   return fail("submesh materials do not match the submesh count");
        for (uint32_t m : subMeshMaterials)
            if (m >= materials.size())             return fail("submesh material index out of range");
        for (const auto& m : materials)
            for (const int32_t t : { m.baseColorTexture, m.metallicRoughnessTexture,
                                     m.occlusionTexture, m.emissionTexture, m.normalTexture })
                if (t < -1 || t >= int32_t(textures.size()))
                                                   return fail("material texture index out of range");
        for (const auto& t : textures)
            if (t.bytes.empty() && t.path.empty()) return fail("texture has neither data nor path");
        if (bones.size() != mesh.bindposes.size()) return fail("bones do not match the mesh bindposes");
        if (bones.size() > 65535u)                 return fail("too many bones");
        for (std::size_t i = 0; i < bones.size(); ++i)
            if (bones[i].parent < -1 || bones[i].parent >= int(i))
                                                   return fail("bone parent must precede the bone");
        if (!bones.empty() && mesh.boneWeights.empty())
                                                   return fail("skeleton without bone weights");
        return true;
    }
};

} // namespace Fire2D::IO
