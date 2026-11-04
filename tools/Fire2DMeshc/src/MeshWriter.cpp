#include "MeshWriter.h"

#include "Fire2D/IO/Mesh/Fmesh.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <unordered_map>

namespace fs = std::filesystem;

namespace Fire2D::Meshc {

namespace {

struct VertexKey {
    IO::FmeshVertex v;
    bool operator==(const VertexKey& o) const { return std::memcmp(&v, &o.v, sizeof v) == 0; }
};

struct VertexHash {
    size_t operator()(const VertexKey& k) const {
        const auto* p = reinterpret_cast<const uint8_t*>(&k.v);
        uint64_t h = 1469598103934665603ull;   // FNV-1a
        for (size_t i = 0; i < sizeof k.v; ++i) { h ^= p[i]; h *= 1099511628211ull; }
        return size_t(h);
    }
};

IO::FmeshVertex ToFmesh(const ImportVertex& s) {
    IO::FmeshVertex v{};
    std::memcpy(v.position, s.position, sizeof v.position);
    std::memcpy(v.normal,   s.normal,   sizeof v.normal);
    std::memcpy(v.uv,       s.uv,       sizeof v.uv);
    std::memcpy(v.color,    s.color,    sizeof v.color);
    // -0.0 и 0.0 - одна вершина для сварки.
    for (float& f : v.position) if (f == 0.0f) f = 0.0f;
    for (float& f : v.normal)   if (f == 0.0f) f = 0.0f;
    for (float& f : v.uv)       if (f == 0.0f) f = 0.0f;
    return v;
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

template<typename T>
void Append(std::vector<uint8_t>& buf, const T* data, size_t count) {
    const auto* p = reinterpret_cast<const uint8_t*>(data);
    buf.insert(buf.end(), p, p + sizeof(T) * count);
}

void Align4(std::vector<uint8_t>& buf) { while (buf.size() % 4) buf.push_back(0); }

} // namespace

fs::path ResolveTextureFile(const fs::path& modelDir, const std::vector<std::string>& candidates) {
    std::error_code ec;
    auto exists = [&](const fs::path& p) { return !p.empty() && fs::is_regular_file(p, ec); };
    for (const auto& c : candidates) {
        if (c.empty()) continue;
        fs::path p = fs::path(c);
        if (p.is_relative()) p = modelDir / p;
        if (exists(p)) return p;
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
            if (exists(dir / name)) return dir / name;
        }
    }
    return {};
}

bool BuildFmesh(const ImportScene& scene, const fs::path& modelFile,
                const WriteOptions& opts, std::vector<uint8_t>& out, WriteStats& stats) {
    // --- Сварка вершин + сабмеши (по материалу, пустые материалы выпадают) --
    std::vector<IO::FmeshVertex> vertices;
    std::vector<uint32_t>        indices;
    std::vector<IO::FmeshSubMesh> subMeshes;
    std::vector<int>             usedMaterials;      // fmesh-индекс → индекс в scene
    std::unordered_map<VertexKey, uint32_t, VertexHash> weld;

    for (size_t m = 0; m < scene.materials.size(); ++m) {
        const auto& tris = scene.triangles[m];
        if (tris.size() < 3) continue;
        IO::FmeshSubMesh sm{};
        sm.indexStart    = uint32_t(indices.size());
        sm.materialIndex = uint32_t(usedMaterials.size());
        for (const ImportVertex& iv : tris) {
            const VertexKey key{ ToFmesh(iv) };
            auto [it, inserted] = weld.try_emplace(key, uint32_t(vertices.size()));
            if (inserted) vertices.push_back(key.v);
            indices.push_back(it->second);
        }
        sm.indexCount = uint32_t(indices.size()) - sm.indexStart;
        subMeshes.push_back(sm);
        usedMaterials.push_back(int(m));
    }
    if (vertices.empty() || indices.empty()) {
        std::fprintf(stderr, "Fire2DMeshc: '%s' has no triangle geometry\n",
                     modelFile.string().c_str());
        return false;
    }

    // --- Текстуры: вшить или сослаться --------------------------------------
    const fs::path modelDir = modelFile.parent_path();
    const fs::path root     = opts.assetRoot.empty() ? modelDir : opts.assetRoot;
    std::string             strings;
    std::vector<uint8_t>    data;
    std::vector<IO::FmeshTexture> textures;
    std::vector<int>        textureRemap(scene.textures.size(), -1);

    auto addString = [&](std::string_view s, uint32_t& off, uint32_t& len) {
        off = uint32_t(strings.size()); len = uint32_t(s.size());
        strings.append(s);
    };
    auto textureFor = [&](int src) -> int32_t {
        if (src < 0 || size_t(src) >= scene.textures.size()) return -1;
        if (textureRemap[size_t(src)] >= 0) return textureRemap[size_t(src)];
        const ImportTexture& t = scene.textures[size_t(src)];
        IO::FmeshTexture ft{};
        std::vector<uint8_t> bytes = t.bytes;
        std::string rel;
        if (bytes.empty() && !t.file.empty()) {
            if (!opts.embedTextures) rel = RelativeInside(t.file, modelDir, root);
            if (rel.empty() && !ReadFile(t.file, bytes)) {
                std::fprintf(stderr, "Fire2DMeshc: warning: cannot read texture '%s'\n",
                             t.file.string().c_str());
                return -1;
            }
        }
        if (!bytes.empty()) {
            Align4(data);
            ft.dataOffset = uint32_t(data.size());
            ft.dataSize   = uint32_t(bytes.size());
            data.insert(data.end(), bytes.begin(), bytes.end());
            addString(t.label, ft.pathOffset, ft.pathLength);
            ++stats.embeddedTextures;
        } else {
            addString(rel, ft.pathOffset, ft.pathLength);
            ++stats.referencedTextures;
        }
        if (opts.verbose)
            std::printf("  texture %-40s %s\n", t.label.c_str(),
                        ft.dataSize ? "embedded" : ("-> " + rel).c_str());
        textures.push_back(ft);
        textureRemap[size_t(src)] = int(textures.size()) - 1;
        return textureRemap[size_t(src)];
    };

    std::vector<IO::FmeshMaterial> materials;
    for (int src : usedMaterials) {
        const ImportMaterial& im = scene.materials[size_t(src)];
        IO::FmeshMaterial fm{};
        addString(im.name, fm.nameOffset, fm.nameLength);
        std::memcpy(fm.baseColor, im.baseColor, sizeof fm.baseColor);
        std::memcpy(fm.emission,  im.emission,  sizeof fm.emission);
        fm.smoothness       = im.smoothness;
        fm.metallic         = im.metallic;
        fm.specular         = im.specular;
        fm.alphaCutoff      = im.alphaCutoff;
        fm.baseColorTexture = textureFor(im.baseColorTexture);
        fm.alphaMode        = IO::FmeshAlphaMode(im.alphaMode);
        fm.doubleSided      = im.doubleSided ? 1 : 0;
        materials.push_back(fm);
    }

    // --- Границы -------------------------------------------------------------
    float bmin[3] = { std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                      std::numeric_limits<float>::max() };
    float bmax[3] = { -bmin[0], -bmin[1], -bmin[2] };
    for (const auto& v : vertices)
        for (int c = 0; c < 3; ++c) {
            bmin[c] = std::min(bmin[c], v.position[c]);
            bmax[c] = std::max(bmax[c], v.position[c]);
        }

    // --- Упаковка ------------------------------------------------------------
    const bool u32 = vertices.size() > 65536;
    out.assign(sizeof(IO::FmeshHeader), 0);
    IO::FmeshHeader h{};
    std::memcpy(h.magic, IO::kFmeshBinaryMagic, 4);
    h.version       = IO::kFmeshBinaryVersion;
    h.flags         = u32 ? uint16_t(IO::FmeshFlags::IndexU32) : 0;
    h.vertexCount   = uint32_t(vertices.size());
    h.vertexStride  = sizeof(IO::FmeshVertex);
    h.indexCount    = uint32_t(indices.size());
    h.subMeshCount  = uint32_t(subMeshes.size());
    h.materialCount = uint32_t(materials.size());
    h.textureCount  = uint32_t(textures.size());
    std::memcpy(h.boundsMin, bmin, sizeof bmin);
    std::memcpy(h.boundsMax, bmax, sizeof bmax);

    h.vertexOffset = uint32_t(out.size());
    Append(out, vertices.data(), vertices.size());
    h.indexOffset = uint32_t(out.size());
    if (u32) {
        Append(out, indices.data(), indices.size());
    } else {
        std::vector<uint16_t> i16(indices.begin(), indices.end());
        Append(out, i16.data(), i16.size());
    }
    Align4(out);
    h.subMeshOffset = uint32_t(out.size());
    Append(out, subMeshes.data(), subMeshes.size());
    h.materialOffset = uint32_t(out.size());
    Append(out, materials.data(), materials.size());
    h.textureOffset = uint32_t(out.size());
    if (!textures.empty()) Append(out, textures.data(), textures.size());
    h.stringsOffset = uint32_t(out.size());
    h.stringsSize   = uint32_t(strings.size());
    out.insert(out.end(), strings.begin(), strings.end());
    Align4(out);
    h.dataOffset = uint32_t(out.size());
    h.dataSize   = uint32_t(data.size());
    out.insert(out.end(), data.begin(), data.end());
    std::memcpy(out.data(), &h, sizeof h);

    stats.vertices  = h.vertexCount;
    stats.indices   = h.indexCount;
    stats.subMeshes = h.subMeshCount;
    stats.materials = h.materialCount;
    std::memcpy(stats.boundsMin, bmin, sizeof bmin);
    std::memcpy(stats.boundsMax, bmax, sizeof bmax);

    // Самопроверка тем же разбором, что и в рантайме.
    IO::FmeshView view;
    const char* why = nullptr;
    if (!IO::ParseFmesh(out.data(), out.size(), view, &why)) {
        std::fprintf(stderr, "Fire2DMeshc: internal error, produced invalid .fmesh: %s\n", why);
        return false;
    }
    return true;
}

} // namespace Fire2D::Meshc
