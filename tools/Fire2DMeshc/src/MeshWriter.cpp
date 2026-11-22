#include "MeshWriter.h"
#include "SkinWriter.h"

#include "Fire2D/IO/Mesh/MeshTangents.h"
#include "Fire2D/IO/Mesh/ModelSerialization.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <unordered_map>

namespace fs = std::filesystem;

namespace Fire2D::Meshc {

namespace {

// Ключ сварки: вершина + второй UV + веса; при шейпкеях ещё исходная точка
// (разные точки в одном месте двигаются шейпкеями по-разному).
struct VertexKey {
    IO::FmeshVertex v;
    float    uv1[2];
    uint16_t bones[4];
    float    weights[4];
    uint32_t point;
    bool operator==(const VertexKey& o) const { return std::memcmp(this, &o, sizeof *this) == 0; }
};
static_assert(sizeof(VertexKey) == 100, "VertexKey must have no padding (memcmp/hash)");

struct VertexHash {
    size_t operator()(const VertexKey& k) const {
        const auto* p = reinterpret_cast<const uint8_t*>(&k);
        uint64_t h = 1469598103934665603ull;   // FNV-1a
        for (size_t i = 0; i < sizeof k; ++i) { h ^= p[i]; h *= 1099511628211ull; }
        return size_t(h);
    }
};

IO::FmeshVertex ToFmesh(const ImportVertex& s, const Math::Vec4& tangent) {
    IO::FmeshVertex v{};
    std::memcpy(v.position, s.position, sizeof v.position);
    std::memcpy(v.normal,   s.normal,   sizeof v.normal);
    std::memcpy(v.uv,       s.uv,       sizeof v.uv);
    std::memcpy(v.color,    s.color,    sizeof v.color);
    v.tangent[0] = tangent.x; v.tangent[1] = tangent.y; v.tangent[2] = tangent.z; v.tangent[3] = tangent.w;
    // -0.0 и 0.0 - одна вершина для сварки.
    for (float& f : v.position) if (f == 0.0f) f = 0.0f;
    for (float& f : v.normal)   if (f == 0.0f) f = 0.0f;
    for (float& f : v.uv)       if (f == 0.0f) f = 0.0f;
    for (float& f : v.tangent)  if (f == 0.0f) f = 0.0f;
    return v;
}

VertexKey MakeKey(const ImportVertex& s, const Math::Vec4& tangent, bool keyPoint) {
    VertexKey k;
    std::memset(&k, 0, sizeof k);
    k.v = ToFmesh(s, tangent);
    for (int i = 0; i < 2; ++i) k.uv1[i] = s.uv1[i] == 0.0f ? 0.0f : s.uv1[i];
    std::memcpy(k.bones,   s.bones,   sizeof k.bones);
    std::memcpy(k.weights, s.weights, sizeof k.weights);
    k.point = keyPoint ? s.point : 0;
    return k;
}

bool ReadFile(const fs::path& p, std::vector<uint8_t>& out) {
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f) return false;
    const auto size = f.tellg();
    if (size <= 0) return false;
    out.resize(size_t(size));
    f.seekg(0);
    f.read(reinterpret_cast<char*>(out.data()), size);
    return bool(f);
}

// Путь `file` относительно `base`, если файл лежит внутри `root`; иначе пусто.
std::string RelativeInside(const fs::path& file, const fs::path& base, const fs::path& root) {
    std::error_code ec;
    const fs::path f = fs::weakly_canonical(file, ec);
    const fs::path r = fs::weakly_canonical(root, ec);
    const fs::path inRoot = f.lexically_relative(r);
    if (inRoot.empty() || *inRoot.begin() == "..") return {};
    const fs::path rel = f.lexically_relative(fs::weakly_canonical(base, ec));
    if (rel.empty()) return {};
    return rel.generic_string();
}

} // namespace

namespace {

// Путь с регистром, как на диске: на Windows "textures/x.png" находится и в
// папке Textures, а ключи .fres регистрозависимы. Компонент без совпадения
// (или ошибка обхода) остаётся как есть.
fs::path WithDiskCase(const fs::path& p) {
    std::error_code ec;
    const fs::path abs = fs::absolute(p, ec).lexically_normal();
    if (ec) return p;
    fs::path out = abs.root_path();
    for (const fs::path& part : abs.relative_path()) {
        fs::path match = part;
        const std::string want = part.string();
        for (fs::directory_iterator it(out.empty() ? fs::path(".") : out, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string name = it->path().filename().string();
            if (name.size() == want.size() &&
                std::equal(name.begin(), name.end(), want.begin(), [](char a, char b) {
                    return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
                })) {
                match = it->path().filename();
                if (name == want) break;   // точное совпадение важнее
            }
        }
        ec.clear();
        out /= match;
    }
    return out;
}

} // namespace

fs::path ResolveTextureFile(const fs::path& modelDir, const std::vector<std::string>& candidates) {
    std::error_code ec;
    auto exists = [&](const fs::path& p) { return !p.empty() && fs::is_regular_file(p, ec); };
    for (const auto& c : candidates) {
        if (c.empty()) continue;
        fs::path p = fs::path(c);
        if (p.is_relative()) p = modelDir / p;
        if (exists(p)) return WithDiskCase(p);
    }
    // Экспортёры часто пишут абсолютный путь с машины художника - ищем по
    // имени файла рядом с моделью.
    for (const auto& c : candidates) {
        if (c.empty()) continue;
        std::string s = c;
        std::replace(s.begin(), s.end(), '\\', '/');
        const fs::path name = fs::path(s).filename();
        for (const fs::path& dir : { modelDir, modelDir / "textures", modelDir / "Textures",
                                     modelDir / ".." / "textures", modelDir / ".." / "Textures" }) {
            if (exists(dir / name)) return WithDiskCase(dir / name);
        }
    }
    return {};
}

bool BuildFmesh(const ImportScene& scene, const fs::path& modelFile,
                const WriteOptions& opts, std::vector<uint8_t>& out, WriteStats& stats) {
    IO::ModelData model;
    IO::MeshData& mesh = model.mesh;

    // --- Сварка вершин + сабмеши (по материалу, пустые материалы выпадают) --
    std::vector<int>                 usedMaterials;  // индекс в model.materials -> индекс в scene
    std::vector<const ImportVertex*> sources;        // вершина -> исходная (для скина)
    std::unordered_map<VertexKey, uint32_t, VertexHash> weld;
    const bool keyPoint = !scene.blendShapes.empty();

    // Тангенты MikkTSpace - по углам всей модели до сварки (как Blender и Unity
    // "Calculate Mikktspace"): угол со своим тангентом на шве / зеркале - своя вершина.
    std::vector<size_t> cornerBase(scene.materials.size(), 0);
    std::vector<Math::Vec3> cp, cn;
    std::vector<Math::Vec2> cuv;
    for (size_t m = 0; m < scene.materials.size(); ++m) {
        cornerBase[m] = cp.size();
        for (const ImportVertex& iv : scene.triangles[m]) {
            cp.push_back({ iv.position[0], iv.position[1], iv.position[2] });
            cn.push_back({ iv.normal[0], iv.normal[1], iv.normal[2] });
            cuv.push_back({ iv.uv[0], iv.uv[1] });
        }
    }
    std::vector<Math::Vec4> tangents(cp.size(), Math::Vec4{ 1.0f, 0.0f, 0.0f, 1.0f });
    IO::ComputeMikkTangents(cp, cn, cuv, tangents);

    for (size_t m = 0; m < scene.materials.size(); ++m) {
        const auto& tris = scene.triangles[m];
        if (tris.size() < 3) continue;
        Graphics::SubMesh sm;
        sm.indexStart = uint32_t(mesh.indices.size());
        for (size_t c = 0; c < tris.size(); ++c) {
            const ImportVertex& iv = tris[c];
            const VertexKey key = MakeKey(iv, tangents[cornerBase[m] + c], keyPoint);
            auto [it, inserted] = weld.try_emplace(key, uint32_t(mesh.vertices.size()));
            if (inserted) {
                Graphics::VertexLit v;
                std::memcpy(&v, &key.v, sizeof v);   // VertexLit == FmeshVertex
                mesh.vertices.push_back(v);
                sources.push_back(&iv);
            }
            mesh.indices.push_back(it->second);
        }
        sm.indexCount = uint32_t(mesh.indices.size()) - sm.indexStart;
        mesh.subMeshes.push_back(sm);
        model.subMeshMaterials.push_back(uint32_t(usedMaterials.size()));
        usedMaterials.push_back(int(m));
    }
    if (mesh.vertices.empty() || mesh.indices.empty()) {
        std::fprintf(stderr, "Fire2DMeshc: '%s' has no triangle geometry\n",
                     modelFile.string().c_str());
        return false;
    }
    mesh.RecalculateBounds();

    // --- Текстуры: вшить или сослаться (в порядке первого упоминания) ------
    const fs::path modelDir = modelFile.parent_path();
    const fs::path root     = opts.assetRoot.empty() ? modelDir : opts.assetRoot;
    std::vector<int> textureRemap(scene.textures.size(), -1);
    auto textureFor = [&](int src) -> int32_t {
        if (src < 0 || size_t(src) >= scene.textures.size()) return -1;
        if (textureRemap[size_t(src)] >= 0) return textureRemap[size_t(src)];
        const ImportTexture& t = scene.textures[size_t(src)];
        IO::ModelTexture mt;
        mt.bytes = t.bytes;
        std::string rel;
        if (mt.bytes.empty() && !t.file.empty()) {
            if (!opts.embedTextures) rel = RelativeInside(t.file, modelDir, root);
            if (rel.empty() && !ReadFile(t.file, mt.bytes)) {
                std::fprintf(stderr, "Fire2DMeshc: warning: cannot read texture '%s'\n",
                             t.file.string().c_str());
                return -1;
            }
        }
        if (mt.IsEmbedded()) {
            mt.path = t.label;
            ++stats.embeddedTextures;
        } else {
            mt.path = rel;
            ++stats.referencedTextures;
        }
        if (opts.verbose)
            std::printf("  texture %-40s %s\n", t.label.c_str(),
                        mt.IsEmbedded() ? "embedded" : ("-> " + rel).c_str());
        model.textures.push_back(std::move(mt));
        textureRemap[size_t(src)] = int(model.textures.size()) - 1;
        return textureRemap[size_t(src)];
    };

    for (int src : usedMaterials) {
        const ImportMaterial& im = scene.materials[size_t(src)];
        IO::ModelMaterial mm;
        mm.name             = im.name;
        mm.baseColor        = { im.baseColor[0], im.baseColor[1], im.baseColor[2], im.baseColor[3] };
        mm.emission         = { im.emission[0], im.emission[1], im.emission[2], 1.0f };
        mm.smoothness       = im.smoothness;
        mm.metallic         = im.metallic;
        mm.specular         = im.specular;
        mm.alphaCutoff      = im.alphaCutoff;
        mm.alphaMode        = IO::ModelMaterial::AlphaMode(im.alphaMode);
        mm.doubleSided      = im.doubleSided;
        mm.physicallyBased  = im.physicallyBased;
        mm.baseColorTexture         = textureFor(im.baseColorTexture);
        mm.metallicRoughnessTexture = textureFor(im.metallicRoughnessTexture);
        mm.occlusionTexture         = textureFor(im.occlusionTexture);
        mm.occlusionStrength        = im.occlusionStrength;
        mm.emissionTexture          = textureFor(im.emissionTexture);
        mm.normalTexture            = textureFor(im.normalTexture);
        mm.normalScale              = im.normalScale;
        model.materials.push_back(std::move(mm));
    }

    BuildSkinSections(scene, sources, model);

    // --- Запись (раскладку файла знает только IO::WriteModelData) -----------
    std::string error;
    out = IO::WriteModelData(model, &error);
    if (out.empty()) {
        std::fprintf(stderr, "Fire2DMeshc: internal error, invalid model data: %s\n", error.c_str());
        return false;
    }
    // Самопроверка тем же разбором, что и в рантайме.
    IO::ModelData check;   // только проверка
    if (!IO::ReadModelData(out.data(), out.size(), check, &error)) {
        std::fprintf(stderr, "Fire2DMeshc: internal error, produced invalid .fmesh: %s\n", error.c_str());
        return false;
    }

    stats.vertices         = uint32_t(mesh.vertices.size());
    stats.indices          = uint32_t(mesh.indices.size());
    stats.subMeshes        = uint32_t(mesh.subMeshes.size());
    stats.materials        = uint32_t(model.materials.size());
    stats.bones            = uint32_t(model.bones.size());
    stats.blendShapes      = uint32_t(mesh.blendShapes.size());
    stats.blendShapeDeltas = uint32_t(mesh.blendShapeDeltas.size());
    stats.hasUv1           = !mesh.uv2.empty();
    for (int c = 0; c < 3; ++c) {   // точные min / max позиций (как в файле)
        stats.boundsMin[c] = std::numeric_limits<float>::max();
        stats.boundsMax[c] = -std::numeric_limits<float>::max();
    }
    for (const auto& v : mesh.vertices) {
        const float p[3] = { v.position.x, v.position.y, v.position.z };
        for (int c = 0; c < 3; ++c) {
            stats.boundsMin[c] = std::min(stats.boundsMin[c], p[c]);
            stats.boundsMax[c] = std::max(stats.boundsMax[c], p[c]);
        }
    }
    return true;
}

} // namespace Fire2D::Meshc
