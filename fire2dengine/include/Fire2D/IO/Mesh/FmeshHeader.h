#pragma once

#include <cstdint>

namespace Fire2D::IO {

#pragma pack(push, 1)

// Header .fmesh blob'а. Все offset'ы - от начала blob'а, все секции
// (вершины, индексы, таблицы, строки, данные) лежат за header'ом.
struct FmeshHeader {
    char     magic[4];        // 'F2MS'
    uint16_t version;         // == kFmeshBinaryVersion
    uint16_t flags;           // FmeshFlags bitset
    uint32_t vertexCount;
    uint32_t vertexStride;    // == sizeof(FmeshVertex) (48)
    uint32_t indexCount;
    uint32_t subMeshCount;    // >= 1
    uint32_t materialCount;   // >= 1 (у модели без материалов - один дефолтный)
    uint32_t textureCount;
    float    boundsMin[3];    // AABB вершин в пространстве модели
    float    boundsMax[3];
    uint32_t vertexOffset;
    uint32_t indexOffset;     // uint16 или uint32 (FmeshFlags::IndexU32)
    uint32_t subMeshOffset;   // FmeshSubMesh[subMeshCount]
    uint32_t materialOffset;  // FmeshMaterial[materialCount]
    uint32_t textureOffset;   // FmeshTexture[textureCount]
    uint32_t stringsOffset;   // UTF-8 пул (имена материалов, пути текстур)
    uint32_t stringsSize;
    uint32_t dataOffset;      // встроенные картинки (PNG/JPG как есть)
    uint32_t dataSize;
    uint32_t reserved;
};
static_assert(sizeof(FmeshHeader) == 96, "FmeshHeader layout");

// Вершина = Graphics::VertexLit (pos + normal + uv + color), побайтно.
// UV - top-down (v=0 - верх картинки), как во всём движке; рантайм
// переворачивает v на бэкендах с IsYFlipped(). Цвет - author-цвет
// (sRGB-значения, как vertex color спрайтов).
struct FmeshVertex {
    float position[3];
    float normal[3];
    float uv[2];
    float color[4];
};
static_assert(sizeof(FmeshVertex) == 48, "FmeshVertex layout");

// Диапазон индексов, рисуемый одним материалом (Unity SubMesh).
struct FmeshSubMesh {
    uint32_t indexStart;
    uint32_t indexCount;
    uint32_t materialIndex;   // < materialCount
    uint32_t reserved;
};
static_assert(sizeof(FmeshSubMesh) == 16, "FmeshSubMesh layout");

enum class FmeshAlphaMode : uint8_t {
    Opaque = 0,
    Mask   = 1,   // alpha-test по alphaCutoff (листва, решётки)
    Blend  = 2,   // полупрозрачный (v1: рисуется как Opaque)
};

// Описание материала из исходной модели. Цвета - author-значения (sRGB),
// glTF-овские linear-факторы тул переводит в sRGB.
struct FmeshMaterial {
    uint32_t       nameOffset;
    uint32_t       nameLength;
    float          baseColor[4];
    float          emission[3];        // rgb, может быть > 1 (HDR)
    float          smoothness;         // 0..1 (glTF: 1 - roughness)
    float          metallic;           // 0..1
    float          specular;           // 0..1, Blender-конвенция: 0.5 = F0 4% у диэлектрика,
                                       // 0 = без бликов (Lambert)
    float          alphaCutoff;        // для FmeshAlphaMode::Mask
    int32_t        baseColorTexture;   // индекс в таблице текстур, -1 = нет
    FmeshAlphaMode alphaMode;
    uint8_t        doubleSided;
    uint16_t       reserved;
};
static_assert(sizeof(FmeshMaterial) == 60, "FmeshMaterial layout");

// Текстура материала: либо встроенная картинка (dataSize > 0, байты PNG/JPG в
// секции data), либо ссылка - путь относительно папки модели ('/' как
// разделитель, с расширением исходника: "../Textures/Ship.png").
struct FmeshTexture {
    uint32_t pathOffset;
    uint32_t pathLength;
    uint32_t dataOffset;   // от header.dataOffset
    uint32_t dataSize;     // 0 = внешний файл по pathOffset
};
static_assert(sizeof(FmeshTexture) == 16, "FmeshTexture layout");

#pragma pack(pop)

enum class FmeshFlags : uint16_t {
    None     = 0,
    IndexU32 = 1 << 0,   // индексы uint32 (иначе uint16)
};

} // namespace Fire2D::IO
