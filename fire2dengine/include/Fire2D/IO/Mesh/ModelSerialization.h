#pragma once

#include "Fire2D/IO/Mesh/Layout/FmeshHeader.h"
#include "Fire2D/IO/Mesh/ModelData.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

// Запечённый модельный ассет (.fmesh) <-> IO::ModelData. Единственное место,
// которое знает раскладку файла: движок читает, импортёр (Fire2DMeshc) пишет.
// Только заголовки - тул без движка.
//
//   IO::ModelData model;
//   if (!IO::ReadModelData(bytes.data(), bytes.size(), model, &error)) ...
//   std::vector<uint8_t> file = IO::WriteModelData(model);
//
// Раскладка (Layout/FmeshHeader.h): FmeshHeader (128 байт) + секции по смещениям
// заголовка - вершины (= VertexLit), индексы u16 / u32, сабмеши, материалы,
// текстуры, пул строк, встроенные картинки, кости, веса, шейпкеи, второй UV.
// Чтение проверяет всё: границы секций, индексы, ссылки, порядок костей.

namespace Fire2D::IO {

inline constexpr char     kFmeshBinaryMagic[4] = { 'F', '2', 'M', 'S' };
// v2: заголовок 128 байт + скелет, веса, шейпкеи и второй UV-канал.
// v3: материал 76 байт - карты PBR (metallic-roughness, occlusion, emission) и флаг PBR.
// v4: вершина 64 байта (тангент MikkTSpace), материал 84 байта (карта нормалей).
inline constexpr uint16_t kFmeshBinaryVersion  = 4;

static_assert(sizeof(Graphics::VertexLit) == sizeof(FmeshVertex), "VertexLit must mirror FmeshVertex");
static_assert(offsetof(Graphics::VertexLit, normal) == offsetof(FmeshVertex, normal), "normal offset");
static_assert(offsetof(Graphics::VertexLit, uv)     == offsetof(FmeshVertex, uv),     "uv offset");
static_assert(offsetof(Graphics::VertexLit, color)  == offsetof(FmeshVertex, color),  "color offset");
static_assert(offsetof(Graphics::VertexLit, tangent) == offsetof(FmeshVertex, tangent), "tangent offset");

// Байты начинаются с магии запечённой модели.
inline bool IsSerializedModel(const void* data, std::size_t size) {
    return data && size >= sizeof(FmeshHeader) && std::memcmp(data, kFmeshBinaryMagic, 4) == 0;
}

namespace detail {

// Чтение записи по смещению (могут быть невыровненными).
template <typename T>
T ReadAt(const uint8_t* base, std::size_t offset) {
    T v;
    std::memcpy(&v, base + offset, sizeof v);
    return v;
}

// Проверка заголовка и секций; false - причина в error.
inline bool ValidateFmesh(const uint8_t* base, std::size_t size, const FmeshHeader& h, std::string* error) {
    auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    if (h.version != kFmeshBinaryVersion)        return fail("unsupported .fmesh version - re-cook the model");
    if (h.vertexStride != sizeof(FmeshVertex))   return fail("unsupported vertex stride");
    if (h.vertexCount == 0 || h.indexCount == 0) return fail("empty mesh");
    if (h.indexCount % 3 != 0)                   return fail("index count is not a multiple of 3");
    if (h.subMeshCount == 0)                     return fail("no submeshes");
    if (h.materialCount == 0)                    return fail("no materials");

    auto inBounds = [&](uint64_t offset, uint64_t count, uint64_t elem) {
        const uint64_t bytes = count * elem;
        return offset >= sizeof(FmeshHeader) && offset <= size && bytes <= size - offset;
    };
    const bool u32 = (h.flags & static_cast<uint16_t>(FmeshFlags::IndexU32)) != 0;
    if (!u32 && h.vertexCount > 65536u)          return fail("uint16 indices with > 65536 vertices");
    if (!inBounds(h.vertexOffset,   h.vertexCount,   sizeof(FmeshVertex)))   return fail("vertices out of bounds");
    if (!inBounds(h.indexOffset,    h.indexCount,    u32 ? 4u : 2u))         return fail("indices out of bounds");
    if (!inBounds(h.subMeshOffset,  h.subMeshCount,  sizeof(FmeshSubMesh)))  return fail("submeshes out of bounds");
    if (!inBounds(h.materialOffset, h.materialCount, sizeof(FmeshMaterial))) return fail("materials out of bounds");
    if (h.textureCount > 0 && !inBounds(h.textureOffset, h.textureCount, sizeof(FmeshTexture)))
                                                                             return fail("textures out of bounds");
    if (h.stringsSize > 0 && !inBounds(h.stringsOffset, h.stringsSize, 1))   return fail("strings out of bounds");
    if (h.dataSize    > 0 && !inBounds(h.dataOffset,    h.dataSize,    1))   return fail("data out of bounds");
    if (h.boneCount > 0) {
        if (h.boneCount > 65535u)                                            return fail("too many bones");
        if (!inBounds(h.boneOffset, h.boneCount,   sizeof(FmeshBone)))       return fail("bones out of bounds");
        if (!inBounds(h.skinOffset, h.vertexCount, sizeof(FmeshSkin)))       return fail("skin weights out of bounds");
    }
    if (h.blendShapeCount > 0 && !inBounds(h.blendShapeOffset, h.blendShapeCount, sizeof(FmeshBlendShape)))
                                                                             return fail("blend shapes out of bounds");
    if (h.blendShapeDeltaCount > 0 &&
        !inBounds(h.blendShapeDeltaOffset, h.blendShapeDeltaCount, sizeof(FmeshBlendShapeDelta)))
                                                                             return fail("blend shape deltas out of bounds");
    const bool hasUv1 = (h.flags & static_cast<uint16_t>(FmeshFlags::HasUv1)) != 0;
    if (hasUv1 && !inBounds(h.uv1Offset, h.vertexCount, 8))                  return fail("uv1 out of bounds");

    auto index = [&](uint32_t i) -> uint32_t {
        return u32 ? ReadAt<uint32_t>(base, h.indexOffset + std::size_t(i) * 4)
                   : ReadAt<uint16_t>(base, h.indexOffset + std::size_t(i) * 2);
    };
    for (uint32_t i = 0; i < h.indexCount; ++i)
        if (index(i) >= h.vertexCount)           return fail("index out of vertex range");
    for (uint32_t i = 0; i < h.subMeshCount; ++i) {
        const auto s = ReadAt<FmeshSubMesh>(base, h.subMeshOffset + std::size_t(i) * sizeof(FmeshSubMesh));
        if (s.indexCount == 0 || s.indexCount % 3 != 0 ||
            s.indexStart > h.indexCount || s.indexCount > h.indexCount - s.indexStart)
                                                 return fail("submesh range out of index buffer");
        if (s.materialIndex >= h.materialCount)  return fail("submesh material index out of range");
    }
    auto strOk = [&](uint32_t off, uint32_t len) { return uint64_t(off) + len <= h.stringsSize; };
    for (uint32_t i = 0; i < h.materialCount; ++i) {
        const auto m = ReadAt<FmeshMaterial>(base, h.materialOffset + std::size_t(i) * sizeof(FmeshMaterial));
        if (!strOk(m.nameOffset, m.nameLength))  return fail("material name out of bounds");
        for (const int32_t t : { m.baseColorTexture, m.metallicRoughnessTexture,
                                 m.occlusionTexture, m.emissionTexture, m.normalTexture })
            if (t < -1 || t >= int32_t(h.textureCount))
                                                 return fail("material texture index out of range");
        if (m.alphaMode > FmeshAlphaMode::Blend) return fail("unknown alpha mode");
    }
    for (uint32_t i = 0; i < h.textureCount; ++i) {
        const auto t = ReadAt<FmeshTexture>(base, h.textureOffset + std::size_t(i) * sizeof(FmeshTexture));
        if (!strOk(t.pathOffset, t.pathLength))  return fail("texture path out of bounds");
        if (t.dataSize > 0 && uint64_t(t.dataOffset) + t.dataSize > h.dataSize)
                                                 return fail("texture data out of bounds");
        if (t.dataSize == 0 && t.pathLength == 0) return fail("texture has neither data nor path");
    }
    for (uint32_t i = 0; i < h.boneCount; ++i) {
        const auto b = ReadAt<FmeshBone>(base, h.boneOffset + std::size_t(i) * sizeof(FmeshBone));
        if (!strOk(b.nameOffset, b.nameLength))  return fail("bone name out of bounds");
        if (b.parent < -1 || b.parent >= int32_t(i)) return fail("bone parent must precede the bone");
    }
    for (uint32_t i = 0; h.boneCount && i < h.vertexCount; ++i) {
        const auto s = ReadAt<FmeshSkin>(base, h.skinOffset + std::size_t(i) * sizeof(FmeshSkin));
        for (int k = 0; k < 4; ++k) {
            if (!(s.weights[k] >= 0.0f && s.weights[k] <= 1.0001f)) return fail("skin weight out of range");
            if (s.weights[k] > 0.0f && s.bones[k] >= h.boneCount)   return fail("skin bone index out of range");
        }
    }
    for (uint32_t i = 0; i < h.blendShapeCount; ++i) {
        const auto s = ReadAt<FmeshBlendShape>(base, h.blendShapeOffset + std::size_t(i) * sizeof(FmeshBlendShape));
        if (!strOk(s.nameOffset, s.nameLength))  return fail("blend shape name out of bounds");
        if (uint64_t(s.deltaStart) + s.deltaCount > h.blendShapeDeltaCount)
                                                 return fail("blend shape deltas out of range");
    }
    for (uint32_t i = 0; i < h.blendShapeDeltaCount; ++i) {
        const auto d = ReadAt<FmeshBlendShapeDelta>(
            base, h.blendShapeDeltaOffset + std::size_t(i) * sizeof(FmeshBlendShapeDelta));
        if (d.vertex >= h.vertexCount)           return fail("blend shape vertex out of range");
    }
    return true;
}

} // namespace detail

// Чтение (байты остаются у вызывающего). false - не модель / битая / другой
// версии; причина в error.
inline bool ReadModelData(const void* blob, std::size_t size, ModelData& out, std::string* error = nullptr) {
    if (!IsSerializedModel(blob, size)) {
        if (error) *error = "not a cooked model (no F2MS header)";
        return false;
    }
    const auto* base = static_cast<const uint8_t*>(blob);
    FmeshHeader h;
    std::memcpy(&h, base, sizeof h);
    if (!detail::ValidateFmesh(base, size, h, error)) return false;
    using detail::ReadAt;
    const char* strings = reinterpret_cast<const char*>(base + h.stringsOffset);
    auto str = [&](uint32_t off, uint32_t len) { return std::string(strings + off, len); };

    out = ModelData{};
    MeshData& mesh = out.mesh;
    mesh.vertices.resize(h.vertexCount);
    std::memcpy(mesh.vertices.data(), base + h.vertexOffset, std::size_t(h.vertexCount) * sizeof(FmeshVertex));
    const bool u32 = (h.flags & static_cast<uint16_t>(FmeshFlags::IndexU32)) != 0;
    mesh.indices.resize(h.indexCount);
    for (uint32_t i = 0; i < h.indexCount; ++i)
        mesh.indices[i] = u32 ? ReadAt<uint32_t>(base, h.indexOffset + std::size_t(i) * 4)
                              : ReadAt<uint16_t>(base, h.indexOffset + std::size_t(i) * 2);
    for (uint32_t i = 0; i < h.subMeshCount; ++i) {
        const auto s = ReadAt<FmeshSubMesh>(base, h.subMeshOffset + std::size_t(i) * sizeof(FmeshSubMesh));
        mesh.subMeshes.push_back({ s.indexStart, s.indexCount });
        out.subMeshMaterials.push_back(s.materialIndex);
    }
    mesh.bounds = Math::Bounds::FromMinMax({ h.boundsMin[0], h.boundsMin[1], h.boundsMin[2] },
                                           { h.boundsMax[0], h.boundsMax[1], h.boundsMax[2] });

    for (uint32_t i = 0; i < h.materialCount; ++i) {
        const auto m = ReadAt<FmeshMaterial>(base, h.materialOffset + std::size_t(i) * sizeof(FmeshMaterial));
        ModelMaterial mm;
        mm.name             = str(m.nameOffset, m.nameLength);
        mm.baseColor        = { m.baseColor[0], m.baseColor[1], m.baseColor[2], m.baseColor[3] };
        mm.emission         = { m.emission[0], m.emission[1], m.emission[2], 1.0f };
        mm.smoothness       = m.smoothness;
        mm.metallic         = m.metallic;
        mm.specular         = m.specular;
        mm.alphaCutoff      = m.alphaCutoff;
        mm.alphaMode        = ModelMaterial::AlphaMode(m.alphaMode);
        mm.doubleSided      = m.doubleSided != 0;
        mm.physicallyBased  = (m.flags & kFmeshMaterialPhysicallyBased) != 0;
        mm.baseColorTexture         = m.baseColorTexture;
        mm.metallicRoughnessTexture = m.metallicRoughnessTexture;
        mm.occlusionTexture         = m.occlusionTexture;
        mm.occlusionStrength        = m.occlusionStrength;
        mm.emissionTexture          = m.emissionTexture;
        mm.normalTexture            = m.normalTexture;
        mm.normalScale              = m.normalScale;
        out.materials.push_back(std::move(mm));
    }
    for (uint32_t i = 0; i < h.textureCount; ++i) {
        const auto t = ReadAt<FmeshTexture>(base, h.textureOffset + std::size_t(i) * sizeof(FmeshTexture));
        ModelTexture mt;
        mt.path = str(t.pathOffset, t.pathLength);
        if (t.dataSize > 0) {
            const uint8_t* p = base + h.dataOffset + t.dataOffset;
            mt.bytes.assign(p, p + t.dataSize);
        }
        out.textures.push_back(std::move(mt));
    }

    for (uint32_t i = 0; i < h.boneCount; ++i) {
        const auto b = ReadAt<FmeshBone>(base, h.boneOffset + std::size_t(i) * sizeof(FmeshBone));
        Graphics::SkeletonBone sb;
        sb.name          = str(b.nameOffset, b.nameLength);
        sb.parent        = b.parent;
        sb.localPosition = { b.position[0], b.position[1], b.position[2] };
        sb.localRotation = { b.rotation[0], b.rotation[1], b.rotation[2], b.rotation[3] };
        sb.localScale    = { b.scale[0], b.scale[1], b.scale[2] };
        out.bones.push_back(std::move(sb));
        Math::Mat4 bind;
        std::memcpy(bind.m, b.inverseBind, sizeof bind.m);
        mesh.bindposes.push_back(bind);
    }
    if (h.boneCount > 0) {
        mesh.boneWeights.resize(h.vertexCount);
        for (uint32_t v = 0; v < h.vertexCount; ++v) {
            const auto s = ReadAt<FmeshSkin>(base, h.skinOffset + std::size_t(v) * sizeof(FmeshSkin));
            std::memcpy(mesh.boneWeights[v].boneIndex, s.bones,   sizeof s.bones);
            std::memcpy(mesh.boneWeights[v].weight,    s.weights, sizeof s.weights);
        }
    }
    for (uint32_t i = 0; i < h.blendShapeCount; ++i) {
        const auto s = ReadAt<FmeshBlendShape>(base, h.blendShapeOffset + std::size_t(i) * sizeof(FmeshBlendShape));
        mesh.blendShapes.push_back({ str(s.nameOffset, s.nameLength), s.deltaStart, s.deltaCount });
    }
    for (uint32_t i = 0; i < h.blendShapeDeltaCount; ++i) {
        const auto d = ReadAt<FmeshBlendShapeDelta>(
            base, h.blendShapeDeltaOffset + std::size_t(i) * sizeof(FmeshBlendShapeDelta));
        mesh.blendShapeDeltas.push_back({ d.vertex, { d.position[0], d.position[1], d.position[2] },
                                                    { d.normal[0],   d.normal[1],   d.normal[2] } });
    }
    if ((h.flags & static_cast<uint16_t>(FmeshFlags::HasUv1)) != 0) {
        mesh.uv2.resize(h.vertexCount);
        for (uint32_t v = 0; v < h.vertexCount; ++v) {
            float uv[2];
            std::memcpy(uv, base + h.uv1Offset + std::size_t(v) * 8, 8);
            mesh.uv2[v] = { uv[0], uv[1] };
        }
    }
    return true;
}

// Запись (данные IsValid). Границы в файле - AABB вершин; индексы u16, пока
// вершин не больше 65536. Пустой вектор - данные битые (причина в error).
inline std::vector<uint8_t> WriteModelData(const ModelData& data, std::string* error = nullptr) {
    if (!data.IsValid(error)) return {};
    const MeshData& mesh = data.mesh;

    auto append = [](std::vector<uint8_t>& buf, const void* p, std::size_t bytes) {
        const auto* b = static_cast<const uint8_t*>(p);
        buf.insert(buf.end(), b, b + bytes);
    };
    auto align4 = [](std::vector<uint8_t>& buf) { while (buf.size() % 4) buf.push_back(0); };

    // Строки и встроенные картинки - в порядке первого упоминания материалами
    // (имя материала, затем его текстура), потом неупомянутые текстуры, имена
    // костей и шейпкеев. Таблица текстур - по индексам ModelData.
    std::string          strings;
    std::vector<uint8_t> blobData;
    auto addString = [&](std::string_view s, uint32_t& off, uint32_t& len) {
        off = uint32_t(strings.size());
        len = uint32_t(s.size());
        strings.append(s);
    };
    std::vector<FmeshTexture> textures(data.textures.size());
    std::vector<bool>         emitted(data.textures.size(), false);
    auto emitTexture = [&](std::size_t i) {
        if (emitted[i]) return;
        emitted[i] = true;
        const ModelTexture& t = data.textures[i];
        FmeshTexture& ft = textures[i];
        if (t.IsEmbedded()) {
            align4(blobData);
            ft.dataOffset = uint32_t(blobData.size());
            ft.dataSize   = uint32_t(t.bytes.size());
            blobData.insert(blobData.end(), t.bytes.begin(), t.bytes.end());
        }
        addString(t.path, ft.pathOffset, ft.pathLength);
    };
    std::vector<FmeshMaterial> materials;
    for (const ModelMaterial& m : data.materials) {
        FmeshMaterial fm{};
        addString(m.name, fm.nameOffset, fm.nameLength);
        const float base[4] = { m.baseColor.r, m.baseColor.g, m.baseColor.b, m.baseColor.a };
        const float emis[3] = { m.emission.r, m.emission.g, m.emission.b };
        std::memcpy(fm.baseColor, base, sizeof base);
        std::memcpy(fm.emission,  emis, sizeof emis);
        fm.smoothness       = m.smoothness;
        fm.metallic         = m.metallic;
        fm.specular         = m.specular;
        fm.alphaCutoff      = m.alphaCutoff;
        fm.baseColorTexture = m.baseColorTexture;
        fm.alphaMode        = FmeshAlphaMode(m.alphaMode);
        fm.doubleSided      = m.doubleSided ? 1 : 0;
        fm.flags            = m.physicallyBased ? kFmeshMaterialPhysicallyBased : 0;
        fm.metallicRoughnessTexture = m.metallicRoughnessTexture;
        fm.occlusionTexture         = m.occlusionTexture;
        fm.occlusionStrength        = m.occlusionStrength;
        fm.emissionTexture          = m.emissionTexture;
        fm.normalTexture            = m.normalTexture;
        fm.normalScale              = m.normalScale;
        for (const int32_t t : { m.baseColorTexture, m.metallicRoughnessTexture,
                                 m.occlusionTexture, m.emissionTexture, m.normalTexture })
            if (t >= 0) emitTexture(std::size_t(t));
        materials.push_back(fm);
    }
    for (std::size_t i = 0; i < data.textures.size(); ++i) emitTexture(i);

    std::vector<FmeshBone> bones;
    for (std::size_t i = 0; i < data.bones.size(); ++i) {
        const Graphics::SkeletonBone& sb = data.bones[i];
        FmeshBone b{};
        addString(sb.name, b.nameOffset, b.nameLength);
        b.parent = sb.parent;
        const float pos[3] = { sb.localPosition.x, sb.localPosition.y, sb.localPosition.z };
        const float rot[4] = { sb.localRotation.x, sb.localRotation.y, sb.localRotation.z, sb.localRotation.w };
        const float scl[3] = { sb.localScale.x, sb.localScale.y, sb.localScale.z };
        std::memcpy(b.position, pos, sizeof pos);
        std::memcpy(b.rotation, rot, sizeof rot);
        std::memcpy(b.scale,    scl, sizeof scl);
        std::memcpy(b.inverseBind, mesh.bindposes[i].m, sizeof b.inverseBind);
        bones.push_back(b);
    }
    std::vector<FmeshBlendShape> shapes;
    for (const auto& s : mesh.blendShapes) {
        FmeshBlendShape fs{};
        addString(s.name, fs.nameOffset, fs.nameLength);
        fs.deltaStart = s.deltaStart;
        fs.deltaCount = s.deltaCount;
        shapes.push_back(fs);
    }

    // Границы - по вершинам (точно, как min / max позиций).
    float bmin[3] = { std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                      std::numeric_limits<float>::max() };
    float bmax[3] = { -bmin[0], -bmin[1], -bmin[2] };
    for (const auto& v : mesh.vertices) {
        const float p[3] = { v.position.x, v.position.y, v.position.z };
        for (int c = 0; c < 3; ++c) {
            bmin[c] = std::min(bmin[c], p[c]);
            bmax[c] = std::max(bmax[c], p[c]);
        }
    }

    const bool u32 = mesh.vertices.size() > 65536;
    std::vector<uint8_t> out(sizeof(FmeshHeader), 0);
    FmeshHeader h{};
    std::memcpy(h.magic, kFmeshBinaryMagic, 4);
    h.version       = kFmeshBinaryVersion;
    h.flags         = uint16_t((u32 ? uint16_t(FmeshFlags::IndexU32) : 0) |
                               (mesh.uv2.empty() ? 0 : uint16_t(FmeshFlags::HasUv1)));
    h.vertexCount   = uint32_t(mesh.vertices.size());
    h.vertexStride  = sizeof(FmeshVertex);
    h.indexCount    = uint32_t(mesh.indices.size());
    h.subMeshCount  = uint32_t(mesh.subMeshes.empty() ? 1 : mesh.subMeshes.size());
    h.materialCount = uint32_t(materials.size());
    h.textureCount  = uint32_t(textures.size());
    std::memcpy(h.boundsMin, bmin, sizeof bmin);
    std::memcpy(h.boundsMax, bmax, sizeof bmax);

    h.vertexOffset = uint32_t(out.size());
    append(out, mesh.vertices.data(), mesh.vertices.size() * sizeof(FmeshVertex));
    h.indexOffset = uint32_t(out.size());
    if (u32) {
        append(out, mesh.indices.data(), mesh.indices.size() * 4);
    } else {
        std::vector<uint16_t> i16;   // вершин <= 65536 - индексы влезают
        i16.reserve(mesh.indices.size());
        for (uint32_t i : mesh.indices) i16.push_back(static_cast<uint16_t>(i));
        append(out, i16.data(), i16.size() * 2);
    }
    align4(out);
    h.subMeshOffset = uint32_t(out.size());
    for (uint32_t s = 0; s < h.subMeshCount; ++s) {
        const Graphics::SubMesh sm = mesh.subMeshes.empty()
            ? Graphics::SubMesh{ 0, uint32_t(mesh.indices.size()) } : mesh.subMeshes[s];
        const FmeshSubMesh fs{ sm.indexStart, sm.indexCount, data.subMeshMaterials[s], 0 };
        append(out, &fs, sizeof fs);
    }
    h.materialOffset = uint32_t(out.size());
    append(out, materials.data(), materials.size() * sizeof(FmeshMaterial));
    h.textureOffset = uint32_t(out.size());
    if (!textures.empty()) append(out, textures.data(), textures.size() * sizeof(FmeshTexture));
    h.stringsOffset = uint32_t(out.size());
    h.stringsSize   = uint32_t(strings.size());
    out.insert(out.end(), strings.begin(), strings.end());
    align4(out);
    h.dataOffset = uint32_t(out.size());
    h.dataSize   = uint32_t(blobData.size());
    out.insert(out.end(), blobData.begin(), blobData.end());
    align4(out);
    if (!bones.empty()) {
        h.boneCount  = uint32_t(bones.size());
        h.boneOffset = uint32_t(out.size());
        append(out, bones.data(), bones.size() * sizeof(FmeshBone));
        h.skinOffset = uint32_t(out.size());
        for (const auto& w : mesh.boneWeights) {
            FmeshSkin s{};
            std::memcpy(s.bones,   w.boneIndex, sizeof s.bones);
            std::memcpy(s.weights, w.weight,    sizeof s.weights);
            append(out, &s, sizeof s);
        }
    }
    if (!shapes.empty()) {
        h.blendShapeCount  = uint32_t(shapes.size());
        h.blendShapeOffset = uint32_t(out.size());
        append(out, shapes.data(), shapes.size() * sizeof(FmeshBlendShape));
    }
    if (!mesh.blendShapeDeltas.empty()) {
        h.blendShapeDeltaCount  = uint32_t(mesh.blendShapeDeltas.size());
        h.blendShapeDeltaOffset = uint32_t(out.size());
        for (const auto& d : mesh.blendShapeDeltas) {
            FmeshBlendShapeDelta fd{};
            fd.vertex = d.vertex;
            const float pos[3] = { d.deltaPosition.x, d.deltaPosition.y, d.deltaPosition.z };
            const float nrm[3] = { d.deltaNormal.x, d.deltaNormal.y, d.deltaNormal.z };
            std::memcpy(fd.position, pos, sizeof pos);
            std::memcpy(fd.normal,   nrm, sizeof nrm);
            append(out, &fd, sizeof fd);
        }
    }
    if (!mesh.uv2.empty()) {
        h.uv1Offset = uint32_t(out.size());
        for (const auto& uv : mesh.uv2) {
            const float f[2] = { uv.x, uv.y };
            append(out, f, sizeof f);
        }
    }
    std::memcpy(out.data(), &h, sizeof h);
    return out;
}

} // namespace Fire2D::IO
