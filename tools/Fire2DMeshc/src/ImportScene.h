#pragma once

// Промежуточное представление импортированной модели: всё, что импортёры
// (glTF через cgltf, FBX/OBJ через ufbx) достают из исходника, в соглашениях
// движка - Y вверх, метры, правая система, обход CCW снаружи, UV top-down
// (v=0 - верх картинки), цвета - author-значения (sRGB).
//
// Геометрия - "треугольный суп" по материалам: вершины уже в пространстве
// модели (трансформы узлов запечены). Сварку вершин и упаковку в .fmesh
// делает MeshWriter. Скинированная модель (FBX) - вершины в позе покоя + кости,
// веса вершин и шейпкеи.

#include <Fire2D/Tools/MeshCompiler.h>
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
    float uv1[2]      = { 0, 0 };   // второй UV-канал (top-down), если есть
    // Скиннинг: до 4 костей по убыванию веса, сумма 1; все нули - без кости.
    uint16_t bones[4]   = { 0, 0, 0, 0 };
    float    weights[4] = { 0, 0, 0, 0 };
    // Исходная точка (control point) - сквозной номер по всем мешам; к ней
    // привязаны смещения шейпкеев.
    uint32_t point = 0;
};

// Кость: поза покоя - локальная TRS относительно родителя (корень - модели);
// inverseBind - пространство модели -> пространство кости в позе привязки,
// по столбцам.
struct ImportBone {
    std::string name;
    int   parent         = -1;
    float position[3]    = { 0, 0, 0 };
    float rotation[4]    = { 0, 0, 0, 1 };
    float scale[3]       = { 1, 1, 1 };
    float inverseBind[16] = { 1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0,  0, 0, 0, 1 };
};

struct ImportBlendShapeDelta {
    uint32_t point = 0;
    float    position[3] = { 0, 0, 0 };   // пространство модели
    float    normal[3]   = { 0, 0, 0 };
};

// Шейпкей: смещения точек при весе 1. Одноимённые каналы разных мешей
// сливаются в один (их двигает один вес).
struct ImportBlendShape {
    std::string name;
    std::vector<ImportBlendShapeDelta> deltas;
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
    bool    physicallyBased  = false;   // glTF, PBR-материал FBX -> Lit
    // Карты PBR (индексы в ImportScene::textures), раскладка каналов - glTF.
    int     metallicRoughnessTexture = -1;   // G - roughness, B - metallic
    int     occlusionTexture         = -1;   // R
    float   occlusionStrength        = 1.0f;
    int     emissionTexture          = -1;   // rgb
    int     normalTexture            = -1;   // нормали касательных, +Y - вверх по картинке
    float   normalScale              = 1.0f;
};

// Меш исходника (узел): имя и диапазон его точек в сквозной нумерации
// ImportVertex::point.
struct ImportMesh {
    std::string name;
    uint32_t    firstPoint = 0;
    uint32_t    pointCount = 0;
};

struct ImportScene {
    AnimationSet animation;
    std::vector<CompiledNode> nodes;
    std::vector<ImportMesh>     meshes;      // заполняет импортёр FBX (для переноса весов)
    std::vector<ImportMaterial> materials;
    std::vector<ImportTexture>  textures;
    // triangles[m] - вершины треугольников материала m (по 3 на треугольник).
    std::vector<std::vector<ImportVertex>> triangles;

    std::vector<ImportBone>       bones;         // родитель раньше ребёнка
    std::vector<ImportBlendShape> blendShapes;
    bool hasUv1 = false;

    // Файлы, прочитанные при импорте (кроме самого исходника) - для depfile.
    std::vector<std::filesystem::path> dependencies;

    int AddMaterial(ImportMaterial m) {
        materials.push_back(std::move(m));
        triangles.emplace_back();
        return int(materials.size()) - 1;
    }
};

// Скрытие треугольников по плиткам второго UV (UDIM discard, как у Poiyomi):
// у мешей с подходящим именем узла треугольник выпадает, если хоть одна его
// вершина лежит в плитке (floor(u), floor(v)) исходника (v вверх).
struct UvDiscard {
    std::string                      mesh;    // шаблон имени узла
    std::vector<std::pair<int, int>> tiles;   // (u, v)

    // "Mesh=u,v" (несколько плиток - повтором правила или через ';').
    // false - синтаксис неверен.
    static bool Parse(const std::string& text, UvDiscard& out);
};

// Перенос весов скина (как Data Transfer в Blender): вершины мешей mesh берут
// веса ближайшей точки поверхности мешей source (по треугольнику, с
// интерполяцией) - одежда гнётся вместе с кожей под ней и не протыкается ею.
// Вершина дальше maxDistance от source или с весом в основном (>= половины) на
// костях, которых у source нет (свои цепи лент, юбки), остаётся со своими.
struct WeightTransfer {
    std::string mesh, source;     // шаблоны имён узлов
    float       maxDistance = 0.01f;   // метры (после перевода единиц и scale)

    // "Mesh=Source" или "Mesh=Source,<метры>". false - синтаксис неверен.
    static bool Parse(const std::string& text, WeightTransfer& out);
};

struct ImportOptions {
    bool keepHierarchy = false;
    float scale   = 1.0f;   // поверх перевода единиц исходника в метры
    bool  verbose = false;
    // Фильтр мешей по имени узла (шаблоны с * и ?, регистр важен): пусто -
    // все; include - только подходящие, exclude - кроме подходящих.
    std::vector<std::string> include, exclude;
    // Шейпкеи с подходящим именем не запекаются.
    std::vector<std::string> excludeShapes;
    std::vector<UvDiscard>   uvDiscards;
    std::vector<WeightTransfer> weightTransfers;

    bool IncludesMesh(const std::string& nodeName) const;
};

// Сопоставление с шаблоном: '*' - любая подстрока, '?' - один символ.
bool MatchesPattern(const std::string& text, const std::string& pattern);

// Перенос весов по opts.weightTransfers (после импорта). false - ошибка
// (шаблон не нашёл меш, модель без скелета); сообщение уже напечатано.
bool TransferWeights(const ImportOptions& opts, ImportScene& scene);

// Импортёры. false - фатальная ошибка (сообщение уже напечатано).
bool ImportGltf(const std::filesystem::path& input, const ImportOptions& opts, ImportScene& out);
bool ImportUfbx(const std::filesystem::path& input, const ImportOptions& opts, ImportScene& out, std::string* error = nullptr);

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
