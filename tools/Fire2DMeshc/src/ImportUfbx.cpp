// FBX (binary + ASCII) и OBJ (+ .mtl) через ufbx.
//
// ufbx сам приводит сцену к целевым осям/единицам (правая система, Y вверх,
// метры), триангулирует полигоны и достраивает отсутствующие нормали. Мы
// запекаем geometry_to_world каждого узла в вершины и группируем треугольники
// по материалам. UV у FBX/OBJ bottom-up - переворачиваем в top-down движка.
// Скинированные меши дают ещё скелет, веса и шейпкеи (UfbxSkin).

#include "ImportScene.h"
#include "UfbxSkin.h"
#include "UfbxAnimation.h"

#include "ufbx.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace Fire2D::Meshc {

namespace {

std::string Str(const ufbx_string& s) { return std::string(s.data, s.length); }

class UfbxImporter {
public:
    UfbxImporter(const fs::path& input, const ImportOptions& opts, ImportScene& out)
        : m_Input(input), m_Dir(input.parent_path()), m_Opts(opts), m_Out(out) {}

    bool Run(std::string* error);

private:
    int MaterialIndex(const ufbx_material* mat);
    int TextureIndex(const ufbx_texture* tex);
    bool SelectMeshes(const ufbx_scene* scene);
    void ImportNode(const ufbx_node* node, uint32_t pointBase);
    int AddNode(const ufbx_node* node);
    std::unordered_map<const ufbx_node*,int> m_NodeIndices;

    fs::path             m_Input, m_Dir;
    const ImportOptions& m_Opts;
    ImportScene&         m_Out;
    int                  m_DefaultMaterial = -1;
    std::vector<const ufbx_node*> m_MeshNodes;
    UfbxSkeleton         m_Skeleton;
    std::unordered_map<const ufbx_material*, int> m_Materials;
    std::unordered_map<const ufbx_texture*,  int> m_Textures;
};

bool UfbxImporter::Run(std::string* error) {
    ufbx_load_opts o{};
    o.target_axes                   = ufbx_axes_right_handed_y_up;
    o.target_unit_meters            = 1.0f;
    // Перевод единиц - в геометрию и переносы узлов, без масштаба на корне:
    // кости остаются с единичным масштабом.
    o.space_conversion              = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
    o.clean_skin_weights            = true;
    o.generate_missing_normals      = true;
    o.ignore_animation              = !m_Opts.keepHierarchy;
    o.load_external_files           = true;    // .mtl у OBJ
    o.ignore_missing_external_files = true;
    o.obj_search_mtl_by_filename    = true;

    // Record the library actually resolved by ufbx, including non-matching mtllib names.
    o.open_file_cb.user = &m_Out;
    o.open_file_cb.fn = [](void* user, ufbx_stream* stream, const char* path, size_t len,
                           const ufbx_open_file_info* info) {
        if (!ufbx_default_open_file(nullptr,stream,path,len,info)) return false;
        if (info->type == UFBX_OPEN_FILE_OBJ_MTL)
            static_cast<ImportScene*>(user)->dependencies.emplace_back(std::string(path,len));
        return true;
    };
    ufbx_error err{};
    const std::string path = m_Input.string();
    ufbx_scene* scene = ufbx_load_file(path.c_str(), &o, &err);
    if (!scene) {
        char buf[1024];
        ufbx_format_error(buf, sizeof buf, &err);
        if (error) *error = buf;
        std::fprintf(stderr, "Fire2DMeshc: cannot load '%s':\n%s\n", path.c_str(), buf);
        return false;
    }
    std::unique_ptr<ufbx_scene, void (*)(ufbx_scene*)> guard(scene, ufbx_free_scene);
    for (size_t i = 0; i < scene->metadata.warnings.count; ++i) {
        const ufbx_warning& w = scene->metadata.warnings.data[i];
        if (m_Opts.verbose || w.type == UFBX_WARNING_MISSING_EXTERNAL_FILE)
            std::fprintf(stderr, "Fire2DMeshc: warning: %s\n", w.description.data);
    }

    if (!SelectMeshes(scene)) return false;
    m_Skeleton.Build(m_MeshNodes, m_Opts.scale, m_Opts.verbose, m_Out);
    if (m_Opts.keepHierarchy && !m_Skeleton.Empty())
        CollectAnimation(*scene, m_Skeleton, m_Out);
    for (const ufbx_node* n : m_MeshNodes)
        if (n->mesh->uv_sets.count > 1) m_Out.hasUv1 = true;

    std::unordered_map<std::string, int> shapesByName;
    uint32_t pointBase = 0;
    for (const ufbx_node* n : m_MeshNodes) {
        m_Out.meshes.push_back({ Str(n->name), pointBase, uint32_t(n->mesh->num_vertices) });
        if (m_Opts.keepHierarchy && m_Skeleton.Empty()) AddNode(n);
        ImportNode(n, pointBase);
        ImportUfbxBlendShapes(n, pointBase, m_Opts, m_Out, shapesByName);
        pointBase += uint32_t(n->mesh->num_vertices);
    }
    return true;
}

// Меши по фильтру имён. Невидимый узел берётся, только если его явно назвал
// include (у аватаров одежда бывает скрыта до включения анимацией).
bool UfbxImporter::SelectMeshes(const ufbx_scene* scene) {
    std::vector<bool> patternUsed(m_Opts.include.size(), false);
    for (const ufbx_node* node : scene->nodes) {
        if (!node->mesh) continue;
        const std::string name = Str(node->name);
        bool named = false;
        for (size_t p = 0; p < m_Opts.include.size(); ++p)
            if (MatchesPattern(name, m_Opts.include[p])) { named = true; patternUsed[p] = true; }
        const bool keep = m_Opts.IncludesMesh(name) && (node->visible || named);
        if (m_Opts.verbose)
            std::printf("  mesh %-32s %s\n", name.c_str(), keep ? "imported" : "skipped");
        if (keep) m_MeshNodes.push_back(node);
    }
    bool ok = true;
    for (size_t p = 0; p < patternUsed.size(); ++p)
        if (!patternUsed[p]) {
            std::fprintf(stderr, "Fire2DMeshc: --include '%s' matches no mesh\n", m_Opts.include[p].c_str());
            ok = false;
        }
    if (!ok) {
        std::fprintf(stderr, "Fire2DMeshc: meshes in '%s':\n", m_Input.filename().string().c_str());
        for (const ufbx_node* node : scene->nodes)
            if (node->mesh) std::fprintf(stderr, "  %s\n", node->name.data);
    }
    return ok;
}

int UfbxImporter::TextureIndex(const ufbx_texture* tex) {
    if (!tex) return -1;
    if (tex->file_textures.count > 0) tex = tex->file_textures.data[0];
    if (auto it = m_Textures.find(tex); it != m_Textures.end()) return it->second;

    ImportTexture t;
    t.label = tex->filename.length ? Str(tex->filename) : Str(tex->name);
    if (tex->content.size > 0) {
        const auto* b = static_cast<const uint8_t*>(tex->content.data);
        t.bytes.assign(b, b + tex->content.size);
    } else if (tex->video && tex->video->content.size > 0) {
        const auto* b = static_cast<const uint8_t*>(tex->video->content.data);
        t.bytes.assign(b, b + tex->video->content.size);
    } else {
        t.file = ResolveTextureFile(m_Dir, { Str(tex->filename), Str(tex->relative_filename),
                                             Str(tex->absolute_filename) });
        if (t.file.empty())
            std::fprintf(stderr, "Fire2DMeshc: warning: texture '%s' not found\n", t.label.c_str());
    }

    int idx = -1;
    if (!t.bytes.empty() || !t.file.empty()) {
        if (!t.file.empty()) m_Out.dependencies.push_back(t.file);
        m_Out.textures.push_back(std::move(t));
        idx = int(m_Out.textures.size()) - 1;
    }
    m_Textures[tex] = idx;
    return idx;
}

int UfbxImporter::MaterialIndex(const ufbx_material* mat) {
    if (!mat) {
        if (m_DefaultMaterial < 0) {
            ImportMaterial m; m.name = "Default";
            m_DefaultMaterial = m_Out.AddMaterial(std::move(m));
        }
        return m_DefaultMaterial;
    }
    if (auto it = m_Materials.find(mat); it != m_Materials.end()) return it->second;

    const auto& pbr = mat->pbr;
    ImportMaterial m;
    m.name = mat->name.length ? Str(mat->name) : "Material";
    const float factor = pbr.base_factor.has_value ? float(pbr.base_factor.value_real) : 1.0f;
    for (int c = 0; c < 3; ++c) m.baseColor[c] = float(pbr.base_color.value_vec4.v[c]) * factor;
    m.baseColor[3] = pbr.opacity.has_value ? float(pbr.opacity.value_real) : 1.0f;
    m.metallic     = float(pbr.metalness.value_real);
    if (pbr.roughness.has_value) {
        const float rough = float(pbr.roughness.value_real);
        m.smoothness = mat->features.roughness_as_glossiness.enabled ? rough : 1.0f - rough;
    }
    // Блики: Lambert / OBJ без Ks - матовые. Phong Ks (цвет * фактор) →
    // интенсивность 0..1 (0.5 = обычный диэлектрик).
    if (!mat->features.specular.enabled) {
        m.specular = 0.0f;
    } else {
        const ufbx_vec3 ks = pbr.specular_color.value_vec3;
        const double f = pbr.specular_factor.has_value ? pbr.specular_factor.value_real : 1.0;
        m.specular = float(std::fmax(ks.x, std::fmax(ks.y, ks.z)) * f);
    }
    const float emissionFactor = pbr.emission_factor.has_value ? float(pbr.emission_factor.value_real) : 1.0f;
    for (int c = 0; c < 3; ++c) m.emission[c] = float(pbr.emission_color.value_vec3.v[c]) * emissionFactor;
    m.alphaMode    = m.baseColor[3] < 0.999f ? 2 : 0;
    m.doubleSided  = mat->features.double_sided.enabled;
    m.baseColorTexture = TextureIndex(pbr.base_color.texture ? pbr.base_color.texture
                                                             : mat->fbx.diffuse_color.texture);
    // PBR-материал FBX (Stingray PBS, 3ds Max Physical, Arnold ...) - Lit; Phong / Lambert
    // и OBJ - SimpleLit.
    m.physicallyBased  = mat->features.pbr.enabled;
    m.occlusionTexture = TextureIndex(pbr.ambient_occlusion.texture);
    m.emissionTexture  = TextureIndex(pbr.emission_color.texture ? pbr.emission_color.texture
                                                                 : mat->fbx.emission_color.texture);
    // Карта нормалей (NormalMap Phong / PBR): сила - BumpFactor FBX, если задан.
    m.normalTexture = TextureIndex(pbr.normal_map.texture ? pbr.normal_map.texture
                                                          : mat->fbx.normal_map.texture);
    if (m.normalTexture >= 0 && mat->fbx.bump_factor.has_value)
        m.normalScale = float(mat->fbx.bump_factor.value_real);
    if (m.normalTexture < 0 && mat->fbx.bump.texture)
        std::fprintf(stderr, "Fire2DMeshc: warning: material '%s': bump (height) map is not imported - "
                             "convert it to a tangent-space normal map\n", m.name.c_str());
    // Карта эмиссии при чёрном цвете эмиссии ничего бы не дала - цвет из карты.
    if (m.emissionTexture >= 0 && m.emission[0] <= 0.0f && m.emission[1] <= 0.0f && m.emission[2] <= 0.0f)
        for (float& c : m.emission) c = emissionFactor > 0.0f ? emissionFactor : 1.0f;
    // Roughness и metalness у FBX - отдельными картами, а Lit ждёт одну (glTF: G, B).
    if (pbr.roughness.texture || pbr.metalness.texture)
        std::fprintf(stderr, "Fire2DMeshc: warning: material '%s': separate roughness / metalness maps "
                             "are not imported - pack them into one texture (glTF: G roughness, B metallic) "
                             "or export glTF\n", m.name.c_str());
    for (float& c : m.baseColor) c = std::fmax(c, 0.0f);
    m.smoothness = std::fmin(std::fmax(m.smoothness, 0.0f), 1.0f);
    m.metallic   = std::fmin(std::fmax(m.metallic,   0.0f), 1.0f);
    m.specular   = std::fmin(std::fmax(m.specular,   0.0f), 1.0f);

    const int idx = m_Out.AddMaterial(std::move(m));
    m_Materials[mat] = idx;
    return idx;
}

int UfbxImporter::AddNode(const ufbx_node* node) {
    if (!node || node->is_root) return -1;
    if (auto it=m_NodeIndices.find(node);it!=m_NodeIndices.end()) return it->second;
    const int parent=AddNode(node->parent);
    const auto index=int(m_Out.nodes.size());
    auto& out=m_Out.nodes.emplace_back();
    out.name=Str(node->name);
    out.parent=parent;
    const auto tr=ufbx_matrix_to_transform(&node->node_to_world);
    for (int i=0;i<3;++i) out.position[i]=float(tr.translation.v[i])*m_Opts.scale;
    for (int i=0;i<4;++i) out.rotation[i]=float(tr.rotation.v[i]);
    m_NodeIndices.emplace(node,index);
    return index;
}

void UfbxImporter::ImportNode(const ufbx_node* node, uint32_t pointBase) {
    const ufbx_mesh* mesh = node->mesh;
    const ufbx_vertex_vec2* uv1 = mesh->uv_sets.count > 1 ? &mesh->uv_sets.data[1].vertex_uv : nullptr;
    // Плитки второго UV, чьи треугольники скрыты (UDIM discard).
    std::vector<std::pair<int, int>> discard;
    for (const UvDiscard& d : m_Opts.uvDiscards)
        if (MatchesPattern(Str(node->name), d.mesh)) discard.insert(discard.end(), d.tiles.begin(), d.tiles.end());
    auto discarded = [&](uint32_t ci) {
        if (discard.empty() || !uv1 || !uv1->exists) return false;
        const ufbx_vec2 uv = ufbx_get_vertex_vec2(uv1, ci);
        const std::pair<int, int> tile{ int(std::floor(uv.x)), int(std::floor(uv.y)) };
        return std::find(discard.begin(), discard.end(), tile) != discard.end();
    };
    size_t droppedTriangles = 0;

    const ufbx_matrix toWorld = node->geometry_to_world;
    const ufbx_matrix nrmMat  = ufbx_matrix_for_normals(&toWorld);
    // Определитель 3x3: < 0 - зеркальный узел (scale -1), обход надо развернуть.
    const ufbx_vec3 c0 = toWorld.cols[0], c1 = toWorld.cols[1], c2 = toWorld.cols[2];
    const double det = c0.x * (c1.y * c2.z - c1.z * c2.y)
                     - c1.x * (c0.y * c2.z - c0.z * c2.y)
                     + c2.x * (c0.y * c1.z - c0.z * c1.y);
    const bool mirror = det < 0.0;
    const float scale = m_Opts.scale;

    std::vector<uint32_t> tri(mesh->max_face_triangles * 3);
    for (size_t pi = 0; pi < mesh->material_parts.count; ++pi) {
        const ufbx_mesh_part& part = mesh->material_parts.data[pi];
        if (part.num_triangles == 0) continue;
        // Пер-инстансные материалы узла - на тех же индексах, что у меша.
        const ufbx_material* mat = nullptr;
        if (part.index < node->materials.count)      mat = node->materials.data[part.index];
        else if (part.index < mesh->materials.count) mat = mesh->materials.data[part.index];
        const auto material=uint32_t(MaterialIndex(mat));
        auto& dst=m_Out.triangles[material];
        const auto first=dst.size();

        for (size_t fi = 0; fi < part.face_indices.count; ++fi) {
            const ufbx_face face = mesh->faces.data[part.face_indices.data[fi]];
            const uint32_t n = ufbx_triangulate_face(tri.data(), tri.size(), mesh, face);
            for (uint32_t t = 0; t < n; ++t) {
                uint32_t corner[3] = { tri[t * 3], tri[t * 3 + 1], tri[t * 3 + 2] };
                if (discarded(corner[0]) || discarded(corner[1]) || discarded(corner[2])) {
                    ++droppedTriangles;
                    continue;
                }
                if (mirror) std::swap(corner[1], corner[2]);
                for (uint32_t ci : corner) {
                    ImportVertex v;
                    const ufbx_vec3 p = ufbx_transform_position(&toWorld,
                                            ufbx_get_vertex_vec3(&mesh->vertex_position, ci));
                    v.position[0] = float(p.x) * scale;
                    v.position[1] = float(p.y) * scale;
                    v.position[2] = float(p.z) * scale;
                    if (mesh->vertex_normal.exists) {
                        ufbx_vec3 nn = ufbx_transform_direction(&nrmMat,
                                           ufbx_get_vertex_vec3(&mesh->vertex_normal, ci));
                        const double l = std::sqrt(nn.x * nn.x + nn.y * nn.y + nn.z * nn.z);
                        if (l > 1e-12) { nn.x /= l; nn.y /= l; nn.z /= l; }
                        v.normal[0] = float(nn.x); v.normal[1] = float(nn.y); v.normal[2] = float(nn.z);
                    }
                    if (mesh->vertex_uv.exists) {
                        const ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, ci);
                        v.uv[0] = float(uv.x);
                        v.uv[1] = 1.0f - float(uv.y);   // bottom-up → top-down
                    }
                    if (mesh->vertex_color.exists) {
                        const ufbx_vec4 col = ufbx_get_vertex_vec4(&mesh->vertex_color, ci);
                        v.color[0] = float(col.x); v.color[1] = float(col.y);
                        v.color[2] = float(col.z); v.color[3] = float(col.w);
                    }
                    // Нет второго UV у меша - (0, 0) исходника (как у Unity).
                    v.uv1[1] = 1.0f;
                    if (uv1 && uv1->exists) {
                        const ufbx_vec2 uv = ufbx_get_vertex_vec2(uv1, ci);
                        v.uv1[0] = float(uv.x);
                        v.uv1[1] = 1.0f - float(uv.y);
                    }
                    const uint32_t point = mesh->vertex_indices.data[ci];
                    v.point = pointBase + point;
                    if (!m_Skeleton.Empty()) m_Skeleton.VertexWeights(node, point, v);
                    dst.push_back(v);
                }
            }
        }
        if (dst.size()>first && !m_NodeIndices.empty())
            m_Out.nodes[m_NodeIndices.at(node)].ranges.push_back({material,uint32_t(first),uint32_t(dst.size()-first)});
    }
    if (!discard.empty() && m_Opts.verbose)
        std::printf("  mesh %s: %zu triangles hidden by uv discard\n", node->name.data, droppedTriangles);
}

} // namespace

bool ImportUfbx(const fs::path& input, const ImportOptions& opts, ImportScene& out, std::string* error) {
    UfbxImporter imp(input, opts, out);
    return imp.Run(error);
}

} // namespace Fire2D::Meshc
