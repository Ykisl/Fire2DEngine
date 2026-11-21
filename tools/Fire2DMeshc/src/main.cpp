// Fire2DMeshc - offline компилятор 3D-моделей: glTF/GLB, FBX, OBJ → .fmesh.
//
//   Fire2DMeshc --input <model.gltf|.glb|.fbx|.obj> --output <out.fmesh>
//               [--scale <f>]            множитель поверх перевода в метры
//               [--embed-textures]       вшить и внешние текстуры
//               [--asset-root <dir>]     на текстуры внутри можно ссылаться
//               [--include <pattern>]    только меши с подходящим именем узла (* ?),
//                                        можно несколько; невидимые - тоже
//               [--exclude <pattern>]    кроме подходящих (поверх --include)
//               [--exclude-shape <pattern>]  не запекать шейпкеи с подходящим именем
//               [--uv-discard <mesh>=<u>,<v>]  скрыть треугольники меша в плитке
//                                        второго UV (UDIM discard), можно несколько
//               [--weights-from <mesh>=<source>[,<m>]]  веса скина меша - с
//                                        поверхности source (одежда по коже), до <m>
//                                        метров (по умолчанию 0.01), можно несколько
//               [--depfile <path>]       Make-style depfile (для CMake DEPFILE)
//               [--verbose]
//
// Иерархия узлов запекается в одну геометрию пространства модели (Y вверх,
// метры, правая система); треугольники группируются по материалам в сабмеши;
// отсутствующие нормали достраиваются. Скинированный FBX - вершины в позе
// покоя + скелет, веса и шейпкеи. Пишет IO::WriteModelData (Fire2D/IO/Mesh/ModelSerialization.h).

#include "ImportScene.h"
#include "MeshWriter.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using namespace Fire2D::Meshc;

namespace {

void PrintUsage() {
    std::fprintf(stderr,
        "Usage: Fire2DMeshc --input <model.gltf|glb|fbx|obj> --output <out.fmesh>\n"
        "                   [--scale <f>] [--embed-textures] [--asset-root <dir>]\n"
        "                   [--include <pattern>]... [--exclude <pattern>]...\n"
        "                   [--exclude-shape <pattern>]... [--uv-discard <mesh>=<u>,<v>]...\n"
        "                   [--weights-from <mesh>=<source>[,<meters>]]...\n"
        "                   [--depfile <path>] [--verbose]\n");
}

// Пробелы в путях depfile экранируются (Make/Ninja).
std::string DepPath(const fs::path& p) {
    std::error_code ec;
    fs::path abs = fs::absolute(p, ec);
    std::string s = (ec ? p : abs).lexically_normal().generic_string();
    std::string r;
    for (char c : s) { if (c == ' ') r += '\\'; r += c; }
    return r;
}

} // namespace

int main(int argc, char** argv) {
    fs::path input, output, depfile;
    ImportOptions imp;
    WriteOptions  wr;

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> const char* {
            if (i + 1 >= argc) { std::fprintf(stderr, "Fire2DMeshc: %s needs a value\n", a.c_str()); std::exit(2); }
            return argv[++i];
        };
        if      (a == "--input")          input  = fs::path(next());
        else if (a == "--output")         output = fs::path(next());
        else if (a == "--depfile")        depfile = fs::path(next());
        else if (a == "--asset-root")     wr.assetRoot = fs::path(next());
        else if (a == "--scale")          imp.scale = std::strtof(next(), nullptr);
        else if (a == "--embed-textures") wr.embedTextures = true;
        else if (a == "--include")        imp.include.emplace_back(next());
        else if (a == "--exclude")        imp.exclude.emplace_back(next());
        else if (a == "--exclude-shape")  imp.excludeShapes.emplace_back(next());
        else if (a == "--uv-discard") {
            UvDiscard d;
            const char* text = next();
            if (!UvDiscard::Parse(text, d)) {
                std::fprintf(stderr, "Fire2DMeshc: --uv-discard '%s': expected <mesh>=<u>,<v>\n", text);
                return 2;
            }
            imp.uvDiscards.push_back(std::move(d));
        }
        else if (a == "--weights-from") {
            WeightTransfer t;
            const char* text = next();
            if (!WeightTransfer::Parse(text, t)) {
                std::fprintf(stderr, "Fire2DMeshc: --weights-from '%s': expected <mesh>=<source>[,<meters>]\n", text);
                return 2;
            }
            imp.weightTransfers.push_back(std::move(t));
        }
        else if (a == "--verbose")        imp.verbose = wr.verbose = true;
        else { std::fprintf(stderr, "Fire2DMeshc: unknown option '%s'\n", a.c_str()); PrintUsage(); return 2; }
    }
    if (input.empty() || output.empty()) { PrintUsage(); return 2; }
    if (!(imp.scale > 0.0f)) { std::fprintf(stderr, "Fire2DMeshc: --scale must be > 0\n"); return 2; }

    std::string ext = input.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });

    ImportScene scene;
    bool ok = false;
    if (ext == ".gltf" || ext == ".glb")     ok = ImportGltf(input, imp, scene);
    else if (ext == ".fbx" || ext == ".obj") ok = ImportUfbx(input, imp, scene);
    else {
        std::fprintf(stderr, "Fire2DMeshc: unsupported format '%s' (gltf, glb, fbx, obj)\n", ext.c_str());
        return 1;
    }
    if (!ok) return 1;
    if (!TransferWeights(imp, scene)) return 1;
    if (imp.verbose)
        for (const ImportBlendShape& s : scene.blendShapes)
            std::printf("  blend shape %-32s %zu points\n", s.name.c_str(), s.deltas.size());

    std::vector<uint8_t> blob;
    WriteStats stats;
    if (!BuildFmesh(scene, input, wr, blob, stats)) return 1;

    std::error_code ec;
    if (output.has_parent_path()) fs::create_directories(output.parent_path(), ec);
    {
        std::ofstream f(output, std::ios::binary);
        if (!f || !f.write(reinterpret_cast<const char*>(blob.data()), std::streamsize(blob.size()))) {
            std::fprintf(stderr, "Fire2DMeshc: cannot write '%s'\n", output.string().c_str());
            return 1;
        }
    }
    if (!depfile.empty()) {
        if (depfile.has_parent_path()) fs::create_directories(depfile.parent_path(), ec);
        std::ofstream d(depfile);
        d << DepPath(output) << ":";
        d << " \\\n  " << DepPath(input);
        for (const auto& dep : scene.dependencies) d << " \\\n  " << DepPath(dep);
        d << "\n";
        if (!d) {
            std::fprintf(stderr, "Fire2DMeshc: cannot write depfile '%s'\n", depfile.string().c_str());
            return 1;
        }
    }

    {
        std::printf("Fire2DMeshc: %s -> %s: %u verts, %u tris, %u submesh, %u mat, "
                    "tex %u embedded / %u ref, %zu bytes\n",
                    input.filename().string().c_str(), output.filename().string().c_str(),
                    stats.vertices, stats.indices / 3, stats.subMeshes, stats.materials,
                    stats.embeddedTextures, stats.referencedTextures, blob.size());
        if (stats.bones || stats.blendShapes || stats.hasUv1)
            std::printf("  skinned: %u bones, %u blend shapes (%u deltas)%s\n",
                        stats.bones, stats.blendShapes, stats.blendShapeDeltas,
                        stats.hasUv1 ? ", uv1" : "");
        if (imp.verbose)
            std::printf("  bounds (%.3f %.3f %.3f) .. (%.3f %.3f %.3f)\n",
                        stats.boundsMin[0], stats.boundsMin[1], stats.boundsMin[2],
                        stats.boundsMax[0], stats.boundsMax[1], stats.boundsMax[2]);
    }
    return 0;
}
