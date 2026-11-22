// glTF 2.0 (.gltf + .bin / .glb) через cgltf.
//
// Соглашения glTF совпадают с движком: правая система, Y вверх, метры,
// обход CCW, UV top-down - геометрия переносится без перевода осей. Факторы
// материалов и COLOR_0 в glTF линейные - переводим в author-sRGB движка.

#include "ImportScene.h"

#include "cgltf.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

namespace fs = std::filesystem;

namespace Fire2D::Meshc {

namespace {

struct Mat4 { float m[16]; };   // column-major (как cgltf_node_transform_world)

void TransformPoint(const Mat4& M, const float in[3], float out[3]) {
    const float* m = M.m;
    for (int r = 0; r < 3; ++r)
        out[r] = m[0 * 4 + r] * in[0] + m[1 * 4 + r] * in[1] + m[2 * 4 + r] * in[2] + m[3 * 4 + r];
}

// Нормали - через inverse-transpose верхнего 3x3 (корректно при неравномерном
// масштабе). Хранится как 3x3 column-major.
struct Mat3 { float m[9]; };

Mat3 NormalMatrix(const Mat4& M) {
    const float* a = M.m;
    // 3x3 A (column-major): A(r,c) = a[c*4 + r]
    auto A = [&](int r, int c) { return a[c * 4 + r]; };
    const float c00 = A(1,1) * A(2,2) - A(1,2) * A(2,1);
    const float c01 = A(1,2) * A(2,0) - A(1,0) * A(2,2);
    const float c02 = A(1,0) * A(2,1) - A(1,1) * A(2,0);
    const float c10 = A(0,2) * A(2,1) - A(0,1) * A(2,2);
    const float c11 = A(0,0) * A(2,2) - A(0,2) * A(2,0);
    const float c12 = A(0,1) * A(2,0) - A(0,0) * A(2,1);
    const float c20 = A(0,1) * A(1,2) - A(0,2) * A(1,1);
    const float c21 = A(0,2) * A(1,0) - A(0,0) * A(1,2);
    const float c22 = A(0,0) * A(1,1) - A(0,1) * A(1,0);
    // inverse-transpose = cofactor-матрица / det; знаменатель не важен
    // (нормаль всё равно нормализуется), знак det - важен.
    const float det = A(0,0) * c00 + A(0,1) * c01 + A(0,2) * c02;
    const float s = det < 0.0f ? -1.0f : 1.0f;
    // N(r,c) = cof(r,c); column-major хранение: n[c*3 + r]
    Mat3 n{};
    n.m[0] = c00 * s; n.m[1] = c10 * s; n.m[2] = c20 * s;
    n.m[3] = c01 * s; n.m[4] = c11 * s; n.m[5] = c21 * s;
    n.m[6] = c02 * s; n.m[7] = c12 * s; n.m[8] = c22 * s;
    return n;
}

float Determinant3(const Mat4& M) {
    auto A = [&](int r, int c) { return M.m[c * 4 + r]; };
    return A(0,0) * (A(1,1) * A(2,2) - A(1,2) * A(2,1))
         - A(0,1) * (A(1,0) * A(2,2) - A(1,2) * A(2,0))
         + A(0,2) * (A(1,0) * A(2,1) - A(1,1) * A(2,0));
}

void Normalize3(float v[3], const float fallback[3]) {
    const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 1e-12f) { v[0] /= l; v[1] /= l; v[2] /= l; }
    else            { v[0] = fallback[0]; v[1] = fallback[1]; v[2] = fallback[2]; }
}

void TransformNormal(const Mat3& N, const float in[3], float out[3]) {
    for (int r = 0; r < 3; ++r)
        out[r] = N.m[0 * 3 + r] * in[0] + N.m[1 * 3 + r] * in[1] + N.m[2 * 3 + r] * in[2];
}

bool DecodeBase64(std::string_view s, std::vector<uint8_t>& out) {
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+' || c == '-') return 62;
        if (c == '/' || c == '_') return 63;
        return -1;
    };
    out.clear();
    out.reserve(s.size() * 3 / 4);
    uint32_t acc = 0; int bits = 0;
    for (char c : s) {
        if (c == '=') break;
        const int v = val(c);
        if (v < 0) { if (c == '\r' || c == '\n' || c == ' ') continue; return false; }
        acc = (acc << 6) | uint32_t(v); bits += 6;
        if (bits >= 8) { bits -= 8; out.push_back(uint8_t((acc >> bits) & 0xFF)); }
    }
    return true;
}

class GltfImporter {
public:
    GltfImporter(const fs::path& input, const ImportOptions& opts, ImportScene& out)
        : m_Input(input), m_Dir(input.parent_path()), m_Opts(opts), m_Out(out) {}

    bool Run();

private:
    int  MaterialIndex(const cgltf_material* mat);
    int  TextureIndex(const cgltf_texture_view& view);
    void ImportNode(const cgltf_node* node);
    void ImportPrimitive(const cgltf_primitive& prim, const Mat4& world, const char* meshName);

    fs::path            m_Input, m_Dir;
    const ImportOptions& m_Opts;
    ImportScene&        m_Out;
    cgltf_data*         m_Data = nullptr;
    int                 m_DefaultMaterial = -1;
    std::unordered_map<const cgltf_material*, int> m_Materials;
    std::unordered_map<const cgltf_image*,    int> m_Textures;
};

bool GltfImporter::Run() {
    cgltf_options o{};
    const std::string path = m_Input.string();
    if (cgltf_parse_file(&o, path.c_str(), &m_Data) != cgltf_result_success) {
        std::fprintf(stderr, "Fire2DMeshc: cannot parse glTF '%s'\n", path.c_str());
        return false;
    }
    std::unique_ptr<cgltf_data, void (*)(cgltf_data*)> guard(m_Data, cgltf_free);

    if (cgltf_load_buffers(&o, m_Data, path.c_str()) != cgltf_result_success) {
        std::fprintf(stderr, "Fire2DMeshc: cannot load glTF buffers of '%s'\n", path.c_str());
        return false;
    }
    for (cgltf_size i = 0; i < m_Data->buffers_count; ++i) {
        const char* uri = m_Data->buffers[i].uri;
        if (uri && std::strncmp(uri, "data:", 5) != 0) {
            std::string u = uri;
            cgltf_decode_uri(u.data());
            m_Out.dependencies.push_back(m_Dir / fs::path(u.c_str()));
        }
    }
    if (cgltf_validate(m_Data) != cgltf_result_success) {
        std::fprintf(stderr, "Fire2DMeshc: glTF '%s' failed validation\n", path.c_str());
        return false;
    }
    for (cgltf_size i = 0; i < m_Data->extensions_required_count; ++i) {
        const char* ext = m_Data->extensions_required[i];
        if (std::strcmp(ext, "KHR_materials_emissive_strength") == 0 ||
            std::strcmp(ext, "KHR_texture_transform") == 0 ||
            std::strcmp(ext, "KHR_materials_unlit") == 0) continue;
        std::fprintf(stderr, "Fire2DMeshc: glTF requires unsupported extension '%s' "
                             "(re-export without mesh compression)\n", ext);
        return false;
    }

    const cgltf_scene* scene = m_Data->scene ? m_Data->scene
                             : (m_Data->scenes_count ? &m_Data->scenes[0] : nullptr);
    if (scene) {
        for (cgltf_size i = 0; i < scene->nodes_count; ++i) ImportNode(scene->nodes[i]);
    } else {
        for (cgltf_size i = 0; i < m_Data->nodes_count; ++i)
            if (!m_Data->nodes[i].parent) ImportNode(&m_Data->nodes[i]);
    }
    return true;
}

void GltfImporter::ImportNode(const cgltf_node* node) {
    if (node->mesh && m_Opts.IncludesMesh(node->name ? node->name : "")) {
        Mat4 world;
        cgltf_node_transform_world(node, world.m);
        for (cgltf_size p = 0; p < node->mesh->primitives_count; ++p)
            ImportPrimitive(node->mesh->primitives[p], world, node->mesh->name);
    }
    for (cgltf_size i = 0; i < node->children_count; ++i) ImportNode(node->children[i]);
}

int GltfImporter::TextureIndex(const cgltf_texture_view& view) {
    const cgltf_texture* tex = view.texture;
    if (!tex || !tex->image) return -1;
    const cgltf_image* img = tex->image;
    if (auto it = m_Textures.find(img); it != m_Textures.end()) return it->second;

    ImportTexture t;
    t.label = img->name ? img->name : (img->uri && std::strncmp(img->uri, "data:", 5) != 0 ? img->uri : "embedded");
    if (img->buffer_view) {
        const auto* bytes = static_cast<const uint8_t*>(cgltf_buffer_view_data(img->buffer_view));
        if (bytes) t.bytes.assign(bytes, bytes + img->buffer_view->size);
    } else if (img->uri && std::strncmp(img->uri, "data:", 5) == 0) {
        const char* comma = std::strstr(img->uri, ";base64,");
        if (!comma || !DecodeBase64(comma + 8, t.bytes)) {
            std::fprintf(stderr, "Fire2DMeshc: warning: bad data-URI image, texture dropped\n");
            t.bytes.clear();
        }
    } else if (img->uri) {
        std::string u = img->uri;
        cgltf_decode_uri(u.data());
        t.file = ResolveTextureFile(m_Dir, { u.c_str() });
        if (t.file.empty())
            std::fprintf(stderr, "Fire2DMeshc: warning: texture '%s' not found\n", u.c_str());
    }
    int idx = -1;
    if (!t.bytes.empty() || !t.file.empty()) {
        if (!t.file.empty()) m_Out.dependencies.push_back(t.file);
        m_Out.textures.push_back(std::move(t));
        idx = int(m_Out.textures.size()) - 1;
    }
    m_Textures[img] = idx;
    return idx;
}

int GltfImporter::MaterialIndex(const cgltf_material* mat) {
    if (!mat) {
        if (m_DefaultMaterial < 0) {
            ImportMaterial m; m.name = "Default";
            m_DefaultMaterial = m_Out.AddMaterial(std::move(m));
        }
        return m_DefaultMaterial;
    }
    if (auto it = m_Materials.find(mat); it != m_Materials.end()) return it->second;

    ImportMaterial m;
    m.name = mat->name ? mat->name : "Material";
    if (mat->has_pbr_metallic_roughness) {
        const auto& pbr = mat->pbr_metallic_roughness;
        for (int c = 0; c < 3; ++c) m.baseColor[c] = LinearToSrgb(pbr.base_color_factor[c]);
        m.baseColor[3]     = pbr.base_color_factor[3];
        m.metallic         = pbr.metallic_factor;
        m.smoothness       = 1.0f - pbr.roughness_factor;
        m.baseColorTexture = TextureIndex(pbr.base_color_texture);
        m.metallicRoughnessTexture = TextureIndex(pbr.metallic_roughness_texture);
    } else if (mat->has_pbr_specular_glossiness) {
        const auto& sg = mat->pbr_specular_glossiness;
        for (int c = 0; c < 3; ++c) m.baseColor[c] = LinearToSrgb(sg.diffuse_factor[c]);
        m.baseColor[3]     = sg.diffuse_factor[3];
        m.smoothness       = sg.glossiness_factor;
        m.baseColorTexture = TextureIndex(sg.diffuse_texture);
    }
    const float strength = mat->has_emissive_strength ? mat->emissive_strength.emissive_strength : 1.0f;
    for (int c = 0; c < 3; ++c) m.emission[c] = LinearToSrgb(mat->emissive_factor[c] * strength);
    m.physicallyBased   = true;   // glTF - PBR по определению
    m.occlusionTexture  = TextureIndex(mat->occlusion_texture);
    m.occlusionStrength = mat->occlusion_texture.texture ? mat->occlusion_texture.scale : 1.0f;
    m.emissionTexture   = TextureIndex(mat->emissive_texture);
    m.normalTexture     = TextureIndex(mat->normal_texture);
    m.normalScale       = mat->normal_texture.texture ? mat->normal_texture.scale : 1.0f;

    // В вершине один UV-канал (по base color): карта с другим TEXCOORD читается им же.
    const int baseSet = mat->has_pbr_metallic_roughness && mat->pbr_metallic_roughness.base_color_texture.texture
                      ? mat->pbr_metallic_roughness.base_color_texture.texcoord : 0;
    auto checkSet = [&](const cgltf_texture_view& view, const char* what) {
        if (view.texture && view.texcoord != baseSet)
            std::fprintf(stderr, "Fire2DMeshc: warning: material '%s': %s map uses TEXCOORD_%d, "
                                 "the model keeps one UV set - TEXCOORD_%d is used\n",
                         m.name.c_str(), what, view.texcoord, baseSet);
    };
    if (mat->has_pbr_metallic_roughness)
        checkSet(mat->pbr_metallic_roughness.metallic_roughness_texture, "metallic-roughness");
    checkSet(mat->occlusion_texture, "occlusion");
    checkSet(mat->emissive_texture, "emission");
    checkSet(mat->normal_texture, "normal");   // и тангенты MikkTSpace - по этому же UV
    switch (mat->alpha_mode) {
        case cgltf_alpha_mode_mask:  m.alphaMode = 1; break;
        case cgltf_alpha_mode_blend: m.alphaMode = 2; break;
        default:                     m.alphaMode = 0; break;
    }
    m.alphaCutoff = mat->alpha_cutoff;
    m.doubleSided = mat->double_sided != 0;

    const int idx = m_Out.AddMaterial(std::move(m));
    m_Materials[mat] = idx;
    return idx;
}

void GltfImporter::ImportPrimitive(const cgltf_primitive& prim, const Mat4& world,
                                   const char* meshName) {
    const char* name = meshName ? meshName : "mesh";
    if (prim.has_draco_mesh_compression) {
        std::fprintf(stderr, "Fire2DMeshc: warning: '%s' uses Draco compression - skipped\n", name);
        return;
    }
    if (prim.type != cgltf_primitive_type_triangles &&
        prim.type != cgltf_primitive_type_triangle_strip &&
        prim.type != cgltf_primitive_type_triangle_fan) {
        if (m_Opts.verbose)
            std::printf("  skip non-triangle primitive in '%s'\n", name);
        return;
    }

    const cgltf_accessor *pos = nullptr, *nrm = nullptr, *col = nullptr;
    const cgltf_accessor* uvs[8] = {};
    for (cgltf_size a = 0; a < prim.attributes_count; ++a) {
        const cgltf_attribute& at = prim.attributes[a];
        switch (at.type) {
            case cgltf_attribute_type_position: pos = at.data; break;
            case cgltf_attribute_type_normal:   nrm = at.data; break;
            case cgltf_attribute_type_texcoord: if (at.index >= 0 && at.index < 8) uvs[at.index] = at.data; break;
            case cgltf_attribute_type_color:    if (at.index == 0) col = at.data; break;
            default: break;
        }
    }
    if (!pos || pos->count == 0) return;

    const int matIdx = MaterialIndex(prim.material);
    int uvSet = 0;
    if (prim.material && prim.material->has_pbr_metallic_roughness &&
        prim.material->pbr_metallic_roughness.base_color_texture.texture)
        uvSet = prim.material->pbr_metallic_roughness.base_color_texture.texcoord;
    const cgltf_accessor* uv = (uvSet >= 0 && uvSet < 8) ? uvs[uvSet] : nullptr;
    if (!uv) uv = uvs[0];

    const cgltf_size n = pos->count;
    std::vector<float> P(n * 3), N, T, C;
    cgltf_accessor_unpack_floats(pos, P.data(), n * 3);
    if (nrm && nrm->count == n) { N.resize(n * 3); cgltf_accessor_unpack_floats(nrm, N.data(), n * 3); }
    if (uv  && uv->count  == n) { T.resize(n * 2); cgltf_accessor_unpack_floats(uv,  T.data(), n * 2); }
    int colComps = 0;
    if (col && col->count == n) {
        colComps = int(cgltf_num_components(col->type));
        C.resize(n * colComps);
        cgltf_accessor_unpack_floats(col, C.data(), n * colComps);
    }

    // Индексы → список треугольников (strip/fan разворачиваются).
    std::vector<uint32_t> idx;
    if (prim.indices) {
        idx.resize(prim.indices->count);
        for (cgltf_size i = 0; i < idx.size(); ++i)
            idx[i] = uint32_t(cgltf_accessor_read_index(prim.indices, i));
    } else {
        idx.resize(n);
        for (cgltf_size i = 0; i < n; ++i) idx[i] = uint32_t(i);
    }
    std::vector<uint32_t> tris;
    if (prim.type == cgltf_primitive_type_triangles) {
        tris.assign(idx.begin(), idx.end() - idx.size() % 3);
    } else if (prim.type == cgltf_primitive_type_triangle_strip) {
        for (size_t i = 2; i < idx.size(); ++i) {
            if (i % 2 == 0) tris.insert(tris.end(), { idx[i - 2], idx[i - 1], idx[i] });
            else            tris.insert(tris.end(), { idx[i - 1], idx[i - 2], idx[i] });
        }
    } else {
        for (size_t i = 2; i < idx.size(); ++i) tris.insert(tris.end(), { idx[0], idx[i - 1], idx[i] });
    }

    const Mat3  normalM = NormalMatrix(world);
    const bool  mirror  = Determinant3(world) < 0.0f;
    const float scale   = m_Opts.scale;
    auto& dst = m_Out.triangles[size_t(matIdx)];
    static const float kUp[3] = { 0, 1, 0 };

    for (size_t t = 0; t + 2 < tris.size(); t += 3) {
        uint32_t c[3] = { tris[t], tris[t + 1], tris[t + 2] };
        if (c[0] >= n || c[1] >= n || c[2] >= n) continue;
        if (mirror) std::swap(c[1], c[2]);   // зеркальный узел - сохранить CCW

        ImportVertex v[3];
        for (int k = 0; k < 3; ++k) {
            const uint32_t i = c[k];
            TransformPoint(world, &P[i * 3], v[k].position);
            for (float& x : v[k].position) x *= scale;
            if (!T.empty()) { v[k].uv[0] = T[i * 2]; v[k].uv[1] = T[i * 2 + 1]; }
            if (colComps >= 3) {
                for (int ch = 0; ch < 3; ++ch) v[k].color[ch] = LinearToSrgb(C[i * colComps + ch]);
                v[k].color[3] = colComps == 4 ? C[i * colComps + 3] : 1.0f;
            }
        }
        // Нормали: из файла (трансформированные), иначе - плоские по грани
        // (так требует спецификация glTF при отсутствии NORMAL).
        float face[3];
        {
            const float* a = v[0].position; const float* b = v[1].position; const float* d = v[2].position;
            const float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
            const float e2[3] = { d[0] - a[0], d[1] - a[1], d[2] - a[2] };
            face[0] = e1[1] * e2[2] - e1[2] * e2[1];
            face[1] = e1[2] * e2[0] - e1[0] * e2[2];
            face[2] = e1[0] * e2[1] - e1[1] * e2[0];
            Normalize3(face, kUp);
        }
        for (int k = 0; k < 3; ++k) {
            if (!N.empty()) {
                TransformNormal(normalM, &N[c[k] * 3], v[k].normal);
                Normalize3(v[k].normal, face);
            } else {
                for (int ch = 0; ch < 3; ++ch) v[k].normal[ch] = face[ch];
            }
            dst.push_back(v[k]);
        }
    }
}

} // namespace

bool ImportGltf(const fs::path& input, const ImportOptions& opts, ImportScene& out) {
    GltfImporter imp(input, opts, out);
    return imp.Run();
}

} // namespace Fire2D::Meshc
