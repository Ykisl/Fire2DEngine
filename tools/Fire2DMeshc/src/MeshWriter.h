#pragma once

#include "ImportScene.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Fire2D::Meshc {

struct WriteOptions {
    // Вшивать в .fmesh и внешние файлы текстур (по умолчанию - только
    // встроенные в исходник; внешние остаются ссылками на соседние ассеты).
    bool embedTextures = false;
    // Корень ассетов: на текстуры внутри него можно ссылаться (в том числе
    // "../Textures/x.png"). Пусто - корнем считается папка модели. Файл вне
    // корня вшивается (иначе в бандле его не будет).
    std::filesystem::path assetRoot;
    bool verbose = false;
};

struct WriteStats {
    uint32_t vertices = 0, indices = 0, subMeshes = 0, materials = 0;
    uint32_t embeddedTextures = 0, referencedTextures = 0;
    uint32_t bones = 0, blendShapes = 0, blendShapeDeltas = 0;
    bool     hasUv1 = false;
    float boundsMin[3] = {}, boundsMax[3] = {};
};

// Сварка вершин, сборка сабмешей и упаковка .fmesh в память.
// false - пустая геометрия (сообщение напечатано).
bool BuildFmesh(const ImportScene& scene, const std::filesystem::path& modelFile,
                const WriteOptions& opts, std::vector<uint8_t>& out, WriteStats& stats);

} // namespace Fire2D::Meshc
