#pragma once

// Промежуточное представление импортированной модели: всё, что импортёры
// (glTF через cgltf, FBX/OBJ через ufbx) достают из исходника, в соглашениях
// движка - Y вверх, метры, правая система, обход CCW снаружи, UV top-down
// (v=0 - верх картинки), цвета - author-значения (sRGB).
//
// Геометрия - "треугольный суп" по материалам: вершины уже в пространстве
// модели (трансформы узлов запечены). Сварку вершин и упаковку в .fmesh
// делает MeshWriter.

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Fire2D::Meshc {

struct ImportVertex {
    float position[3] = { 0, 0, 0 };
    float normal[3]   = { 0, 1, 0 };
    float uv[2]       = { 0, 0 };
    float color[4]    = { 1, 1, 1, 1 };
};

// Текстура материала: встроенная картинка (bytes) либо файл на диске (file -
// абсолютный путь найденного файла). Пустые оба - картинку не нашли.
struct ImportTexture {
    std::vector<uint8_t>  bytes;
    std::filesystem::path file;
    std::string           label;   // для логов: uri / имя в исходнике
};

struct ImportMaterial {
    std::string name;
    float   baseColor[4]     = { 1, 1, 1, 1 };
    float   emission[3]      = { 0, 0, 0 };
    float   smoothness       = 0.5f;
    float   metallic         = 0.0f;
    float   specular         = 0.5f;   // Blender-конвенция: 0.5 = F0 4%
    float   alphaCutoff      = 0.5f;
    int     baseColorTexture = -1;   // индекс в ImportScene::textures
    uint8_t alphaMode        = 0;    // FmeshAlphaMode
    bool    doubleSided      = false;
};

struct ImportScene {
    std::vector<ImportMaterial> materials;
    std::vector<ImportTexture>  textures;
    // triangles[m] - вершины треугольников материала m (по 3 на треугольник).
    std::vector<std::vector<ImportVertex>> triangles;

    // Файлы, прочитанные при импорте (кроме самого исходника) - для depfile.
    std::vector<std::filesystem::path> dependencies;

    int AddMaterial(ImportMaterial m) {
        materials.push_back(std::move(m));
        triangles.emplace_back();
        return int(materials.size()) - 1;
    }
};

struct ImportOptions {
    float scale   = 1.0f;   // поверх перевода единиц исходника в метры
    bool  verbose = false;
};

// Импортёры. false - фатальная ошибка (сообщение уже напечатано).
bool ImportGltf(const std::filesystem::path& input, const ImportOptions& opts, ImportScene& out);
bool ImportUfbx(const std::filesystem::path& input, const ImportOptions& opts, ImportScene& out);

// sRGB <-> linear (IEC 61966-2-1) для author-цветов.
inline float LinearToSrgb(float c) {
    if (c <= 0.0f) return 0.0f;
    if (c <= 0.0031308f) return c * 12.92f;
    return 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

// Поиск файла текстуры по ссылке из исходника: как есть (абсолютный или от
// папки модели), затем по имени файла в папке модели и в типичных подпапках.
// Пустой путь - не нашли.
std::filesystem::path ResolveTextureFile(const std::filesystem::path& modelDir,
                                         const std::vector<std::string>& candidates);

} // namespace Fire2D::Meshc
