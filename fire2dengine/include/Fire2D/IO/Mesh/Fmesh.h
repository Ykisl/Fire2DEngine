#pragma once

#include "Fire2D/IO/Mesh/FmeshHeader.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

// .fmesh (Fire2D Mesh) - offline-запечённая 3D-модель. Fire2DMeshc один раз
// читает исходник (glTF/GLB, FBX, OBJ), запекает иерархию узлов в одну
// геометрию пространства модели (Y вверх, метры, правая система), группирует
// треугольники по материалам в сабмеши, достраивает нормали и кладёт рядом
// таблицу материалов + текстуры. Рантайм копирует вершины/индексы в GPU-буферы
// как есть. Скинированная модель (FBX) несёт ещё скелет, веса вершин и
// шейпкеи - вершины тогда в позе покоя.
//
// LAYOUT (little-endian, packed):
//
//   FmeshHeader   header;                       (128 байт)
//   FmeshVertex   vertices[vertexCount];        (с vertexOffset)
//   uint16/32     indices[indexCount];          (с indexOffset)
//   FmeshSubMesh  subMeshes[subMeshCount];      (с subMeshOffset)
//   FmeshMaterial materials[materialCount];     (с materialOffset)
//   FmeshTexture  textures[textureCount];       (с textureOffset)
//   char          strings[stringsSize];         (с stringsOffset)
//   uint8_t       data[dataSize];               (с dataOffset)
//   FmeshBone     bones[boneCount];             (с boneOffset, v2)
//   FmeshSkin     skin[vertexCount];            (с skinOffset, если есть кости)
//   FmeshBlendShape      blendShapes[...];      (с blendShapeOffset)
//   FmeshBlendShapeDelta blendShapeDeltas[...]; (с blendShapeDeltaOffset)
//   float         uv1[vertexCount][2];          (с uv1Offset, FmeshFlags::HasUv1)
//
// Порядок секций не фиксирован - читатель идёт только по offset'ам.

namespace Fire2D::IO {

inline constexpr char     kFmeshBinaryMagic[4] = { 'F', '2', 'M', 'S' };
// v2: заголовок 128 байт + скелет, веса, шейпкеи (скинированные модели) и
// второй UV-канал.
inline constexpr uint16_t kFmeshBinaryVersion  = 2;

// Разобранный .fmesh: копия заголовка + указатели внутрь blob'а (blob должен
// жить, пока используется view). Указатели могут быть невыровненными - читать
// через memcpy (Vertex()/SubMesh()/... ниже).
struct FmeshView {
    FmeshHeader    header{};
    const uint8_t* vertices  = nullptr;
    const uint8_t* indices   = nullptr;
    const uint8_t* subMeshes = nullptr;
    const uint8_t* materials = nullptr;
    const uint8_t* textures  = nullptr;
    const char*    strings   = nullptr;
    const uint8_t* data      = nullptr;
    const uint8_t* bones     = nullptr;   // null - без скелета
    const uint8_t* skin      = nullptr;
    const uint8_t* blendShapes      = nullptr;
    const uint8_t* blendShapeDeltas = nullptr;
    const uint8_t* uv1       = nullptr;   // null - нет второго UV

    bool IndexU32() const {
        return (header.flags & static_cast<uint16_t>(FmeshFlags::IndexU32)) != 0;
    }
    bool HasUv1() const {
        return (header.flags & static_cast<uint16_t>(FmeshFlags::HasUv1)) != 0;
    }
    std::size_t IndexBytes() const { return IndexU32() ? 4u : 2u; }

    FmeshVertex Vertex(uint32_t i) const {
        FmeshVertex v; std::memcpy(&v, vertices + std::size_t(i) * sizeof(FmeshVertex), sizeof v); return v;
    }
    uint32_t Index(uint32_t i) const {
        if (IndexU32()) { uint32_t v; std::memcpy(&v, indices + std::size_t(i) * 4, 4); return v; }
        uint16_t v; std::memcpy(&v, indices + std::size_t(i) * 2, 2); return v;
    }
    FmeshSubMesh SubMesh(uint32_t i) const {
        FmeshSubMesh s; std::memcpy(&s, subMeshes + std::size_t(i) * sizeof s, sizeof s); return s;
    }
    FmeshMaterial Material(uint32_t i) const {
        FmeshMaterial m; std::memcpy(&m, materials + std::size_t(i) * sizeof m, sizeof m); return m;
    }
    FmeshTexture Texture(uint32_t i) const {
        FmeshTexture t; std::memcpy(&t, textures + std::size_t(i) * sizeof t, sizeof t); return t;
    }
    void Uv1(uint32_t i, float out[2]) const { std::memcpy(out, uv1 + std::size_t(i) * 8, 8); }
    FmeshBone Bone(uint32_t i) const {
        FmeshBone b; std::memcpy(&b, bones + std::size_t(i) * sizeof b, sizeof b); return b;
    }
    FmeshSkin Skin(uint32_t i) const {
        FmeshSkin s; std::memcpy(&s, skin + std::size_t(i) * sizeof s, sizeof s); return s;
    }
    FmeshBlendShape BlendShape(uint32_t i) const {
        FmeshBlendShape s; std::memcpy(&s, blendShapes + std::size_t(i) * sizeof s, sizeof s); return s;
    }
    FmeshBlendShapeDelta BlendShapeDelta(uint32_t i) const {
        FmeshBlendShapeDelta d; std::memcpy(&d, blendShapeDeltas + std::size_t(i) * sizeof d, sizeof d); return d;
    }
    std::string_view String(uint32_t offset, uint32_t length) const {
        return std::string_view(strings + offset, length);
    }
    std::string_view MaterialName(const FmeshMaterial& m) const { return String(m.nameOffset, m.nameLength); }
    std::string_view TexturePath(const FmeshTexture& t) const   { return String(t.pathOffset, t.pathLength); }
    const uint8_t*   TextureData(const FmeshTexture& t) const   { return data + t.dataOffset; }
};

inline bool IsFmesh(const void* data, std::size_t size) {
    return data && size >= sizeof(FmeshHeader) &&
           std::memcmp(data, kFmeshBinaryMagic, sizeof(kFmeshBinaryMagic)) == 0;
}

// Разбор + полная валидация (границы секций, индексы < vertexCount, сабмеши
// внутри индекс-буфера, ссылки материал/текстура). false - не .fmesh либо
// битый/несовместимый; `error` (если не null) получает причину.
inline bool ParseFmesh(const void* blob, std::size_t size, FmeshView& out,
                       const char** error = nullptr) {
    auto fail = [&](const char* why) { if (error) *error = why; return false; };

    if (!IsFmesh(blob, size)) return fail("not an .fmesh blob (magic)");
    std::memcpy(&out.header, blob, sizeof(FmeshHeader));
    const FmeshHeader& h = out.header;
    const auto* base = static_cast<const uint8_t*>(blob);

    if (h.version != kFmeshBinaryVersion)       return fail("unsupported .fmesh version");
    if (h.vertexStride != sizeof(FmeshVertex))  return fail("unsupported vertex stride");
    if (h.vertexCount == 0 || h.indexCount == 0) return fail("empty mesh");
    if (h.indexCount % 3 != 0)                  return fail("index count is not a multiple of 3");
    if (h.subMeshCount == 0)                    return fail("no submeshes");
    if (h.materialCount == 0)                   return fail("no materials");

    auto inBounds = [&](uint64_t offset, uint64_t count, uint64_t elem) {
        const uint64_t bytes = count * elem;
        return offset >= sizeof(FmeshHeader) && offset <= size && bytes <= size - offset;
    };
    const bool u32 = (h.flags & static_cast<uint16_t>(FmeshFlags::IndexU32)) != 0;
    if (!u32 && h.vertexCount > 65536u)         return fail("uint16 indices with > 65536 vertices");
    if (!inBounds(h.vertexOffset,   h.vertexCount,   sizeof(FmeshVertex)))   return fail("vertices out of bounds");
    if (!inBounds(h.indexOffset,    h.indexCount,    u32 ? 4u : 2u))         return fail("indices out of bounds");
    if (!inBounds(h.subMeshOffset,  h.subMeshCount,  sizeof(FmeshSubMesh)))  return fail("submeshes out of bounds");
    if (!inBounds(h.materialOffset, h.materialCount, sizeof(FmeshMaterial))) return fail("materials out of bounds");
    if (h.textureCount > 0 &&
        !inBounds(h.textureOffset,  h.textureCount,  sizeof(FmeshTexture)))  return fail("textures out of bounds");
    if (h.stringsSize > 0 && !inBounds(h.stringsOffset, h.stringsSize, 1))   return fail("strings out of bounds");
    if (h.dataSize    > 0 && !inBounds(h.dataOffset,    h.dataSize,    1))   return fail("data out of bounds");
    if (h.boneCount > 0) {
        if (h.boneCount > 65535u)                                            return fail("too many bones");
        if (!inBounds(h.boneOffset, h.boneCount,   sizeof(FmeshBone)))       return fail("bones out of bounds");
        if (!inBounds(h.skinOffset, h.vertexCount, sizeof(FmeshSkin)))       return fail("skin weights out of bounds");
    }
    if (h.blendShapeCount > 0 &&
        !inBounds(h.blendShapeOffset, h.blendShapeCount, sizeof(FmeshBlendShape)))       return fail("blend shapes out of bounds");
    if (h.blendShapeDeltaCount > 0 &&
        !inBounds(h.blendShapeDeltaOffset, h.blendShapeDeltaCount, sizeof(FmeshBlendShapeDelta)))
                                                                             return fail("blend shape deltas out of bounds");
    const bool hasUv1 = (h.flags & static_cast<uint16_t>(FmeshFlags::HasUv1)) != 0;
    if (hasUv1 && !inBounds(h.uv1Offset, h.vertexCount, 8))                  return fail("uv1 out of bounds");

    out.vertices  = base + h.vertexOffset;
    out.indices   = base + h.indexOffset;
    out.subMeshes = base + h.subMeshOffset;
    out.materials = base + h.materialOffset;
    out.textures  = h.textureCount ? base + h.textureOffset : nullptr;
    out.strings   = reinterpret_cast<const char*>(base + h.stringsOffset);
    out.data      = h.dataSize ? base + h.dataOffset : nullptr;
    out.bones     = h.boneCount ? base + h.boneOffset : nullptr;
    out.skin      = h.boneCount ? base + h.skinOffset : nullptr;
    out.blendShapes      = h.blendShapeCount ? base + h.blendShapeOffset : nullptr;
    out.blendShapeDeltas = h.blendShapeDeltaCount ? base + h.blendShapeDeltaOffset : nullptr;
    out.uv1       = hasUv1 ? base + h.uv1Offset : nullptr;

    for (uint32_t i = 0; i < h.indexCount; ++i) {
        if (out.Index(i) >= h.vertexCount)      return fail("index out of vertex range");
    }
    for (uint32_t i = 0; i < h.subMeshCount; ++i) {
        const FmeshSubMesh s = out.SubMesh(i);
        if (s.indexCount == 0 || s.indexCount % 3 != 0 ||
            s.indexStart > h.indexCount || s.indexCount > h.indexCount - s.indexStart)
                                                return fail("submesh range out of index buffer");
        if (s.materialIndex >= h.materialCount) return fail("submesh material index out of range");
    }
    auto strOk = [&](uint32_t off, uint32_t len) {
        return uint64_t(off) + len <= h.stringsSize;
    };
    for (uint32_t i = 0; i < h.materialCount; ++i) {
        const FmeshMaterial m = out.Material(i);
        if (!strOk(m.nameOffset, m.nameLength))  return fail("material name out of bounds");
        if (m.baseColorTexture < -1 ||
            m.baseColorTexture >= int32_t(h.textureCount))
                                                return fail("material texture index out of range");
        if (m.alphaMode > FmeshAlphaMode::Blend) return fail("unknown alpha mode");
    }
    for (uint32_t i = 0; i < h.textureCount; ++i) {
        const FmeshTexture t = out.Texture(i);
        if (!strOk(t.pathOffset, t.pathLength))  return fail("texture path out of bounds");
        if (t.dataSize > 0 && uint64_t(t.dataOffset) + t.dataSize > h.dataSize)
                                                return fail("texture data out of bounds");
        if (t.dataSize == 0 && t.pathLength == 0) return fail("texture has neither data nor path");
    }
    for (uint32_t i = 0; i < h.boneCount; ++i) {
        const FmeshBone b = out.Bone(i);
        if (!strOk(b.nameOffset, b.nameLength))  return fail("bone name out of bounds");
        if (b.parent < -1 || b.parent >= int32_t(i)) return fail("bone parent must precede the bone");
    }
    for (uint32_t i = 0; h.boneCount && i < h.vertexCount; ++i) {
        const FmeshSkin s = out.Skin(i);
        for (int k = 0; k < 4; ++k) {
            if (!(s.weights[k] >= 0.0f && s.weights[k] <= 1.0001f)) return fail("skin weight out of range");
            if (s.weights[k] > 0.0f && s.bones[k] >= h.boneCount)   return fail("skin bone index out of range");
        }
    }
    for (uint32_t i = 0; i < h.blendShapeCount; ++i) {
        const FmeshBlendShape s = out.BlendShape(i);
        if (!strOk(s.nameOffset, s.nameLength))  return fail("blend shape name out of bounds");
        if (uint64_t(s.deltaStart) + s.deltaCount > h.blendShapeDeltaCount)
                                                return fail("blend shape deltas out of range");
    }
    for (uint32_t i = 0; i < h.blendShapeDeltaCount; ++i) {
        if (out.BlendShapeDelta(i).vertex >= h.vertexCount) return fail("blend shape vertex out of range");
    }
    return true;
}

} // namespace Fire2D::IO
