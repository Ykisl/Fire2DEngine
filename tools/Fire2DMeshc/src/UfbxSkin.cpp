#include "UfbxSkin.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_set>

namespace Fire2D::Meshc {

namespace {

std::string Str(const ufbx_string& s) { return std::string(s.data, s.length); }

// Наибольшее отклонение элементов 3x4-матрицы от единичной.
double DeviationFromIdentity(const ufbx_matrix& m) {
    double d = 0.0;
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 3; ++r)
            d = std::max(d, std::fabs(m.cols[c].v[r] - (c == r ? 1.0 : 0.0)));
    return d;
}

double MaxDifference(const ufbx_matrix& a, const ufbx_matrix& b) {
    double d = 0.0;
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 3; ++r) d = std::max(d, std::fabs(a.cols[c].v[r] - b.cols[c].v[r]));
    return d;
}

} // namespace

int UfbxSkeleton::BoneOf(const ufbx_node* node) const {
    if (!node) return -1;
    const auto it = m_Bones.find(node);
    return it == m_Bones.end() ? -1 : it->second;
}

int UfbxSkeleton::RigidBoneOf(const ufbx_node* meshNode) const {
    for (const ufbx_node* p = meshNode->parent; p && !p->is_root; p = p->parent)
        if (const int b = BoneOf(p); b >= 0) return b;
    return -1;
}

bool UfbxSkeleton::Build(const std::vector<const ufbx_node*>& meshNodes, float scale,
                         bool verbose, ImportScene& out) {
    std::vector<const ufbx_node*>         used;
    std::unordered_set<const ufbx_node*> usedSet;
    for (const ufbx_node* n : meshNodes)
        for (const ufbx_skin_deformer* skin : n->mesh->skin_deformers)
            for (const ufbx_skin_cluster* cl : skin->clusters)
                if (cl->bone_node && usedSet.insert(cl->bone_node).second) used.push_back(cl->bone_node);
    if (used.empty()) return false;

    // Корни арматур - предки костей прямо под корнем сцены.
    std::vector<const ufbx_node*> roots;
    for (const ufbx_node* b : used) {
        const ufbx_node* r = b;
        while (r->parent && !r->parent->is_root) r = r->parent;
        if (std::find(roots.begin(), roots.end(), r) == roots.end()) roots.push_back(r);
    }
    std::sort(roots.begin(), roots.end(),
              [](const ufbx_node* a, const ufbx_node* b) { return a->typed_id < b->typed_id; });

    // Обход в глубину: родитель раньше детей. Узел-меш (не кластерный) - не
    // кость, его дети-кости цепляются к ближайшей кости выше.
    struct Item { const ufbx_node* node; int parent; };
    std::vector<Item> stack;
    for (auto it = roots.rbegin(); it != roots.rend(); ++it) stack.push_back({ *it, -1 });
    std::vector<const ufbx_node*> order;
    std::vector<int>              parents;
    while (!stack.empty()) {
        const Item item = stack.back();
        stack.pop_back();
        int self = item.parent;
        if (!item.node->mesh || usedSet.count(item.node)) {
            self = int(order.size());
            m_Bones[item.node] = self;
            order.push_back(item.node);
            parents.push_back(item.parent);
        }
        const ufbx_node_list& ch = item.node->children;
        for (size_t i = ch.count; i-- > 0;) stack.push_back({ ch.data[i], self });
    }
    if (order.size() > 65535) {
        std::fprintf(stderr, "Fire2DMeshc: skeleton has %zu bones (max 65535)\n", order.size());
        m_Bones.clear();
        return false;
    }

    // Поза покоя: локальная = inv(мир родителя) * мир. Масштаб тула - только
    // в переносах (кости остаются без лишнего масштаба).
    out.bones.resize(order.size());
    std::unordered_map<std::string, int> names;
    for (size_t i = 0; i < order.size(); ++i) {
        ImportBone& b = out.bones[i];
        b.name   = order[i]->name.length ? Str(order[i]->name) : "Bone" + std::to_string(i);
        b.parent = parents[i];
        ufbx_matrix local = order[i]->node_to_world;
        if (b.parent >= 0) {
            const ufbx_matrix invParent = ufbx_matrix_invert(&order[size_t(b.parent)]->node_to_world);
            local = ufbx_matrix_mul(&invParent, &order[i]->node_to_world);
        }
        const ufbx_transform t = ufbx_matrix_to_transform(&local);
        for (int c = 0; c < 3; ++c) {
            b.position[c] = float(t.translation.v[c]) * scale;
            b.scale[c]    = float(t.scale.v[c]);
        }
        b.rotation[0] = float(t.rotation.x); b.rotation[1] = float(t.rotation.y);
        b.rotation[2] = float(t.rotation.z); b.rotation[3] = float(t.rotation.w);
        if (!names.try_emplace(b.name, int(i)).second)
            std::fprintf(stderr, "Fire2DMeshc: warning: duplicate bone name '%s' "
                                 "(animation by name will pick the first)\n", b.name.c_str());
    }

    // Привязка: кластер переводит вершины геометрии меша в кость; вершины уже
    // в пространстве модели (geometry_to_world), отсюда inv(geometry_to_world).
    std::vector<ufbx_matrix> bind(order.size());
    std::vector<bool>        hasBind(order.size(), false);
    size_t mismatches = 0;
    for (const ufbx_node* n : meshNodes) {
        const ufbx_matrix invGeometry = ufbx_matrix_invert(&n->geometry_to_world);
        for (const ufbx_skin_deformer* skin : n->mesh->skin_deformers)
            for (const ufbx_skin_cluster* cl : skin->clusters) {
                const int bi = BoneOf(cl->bone_node);
                if (bi < 0) continue;
                const ufbx_matrix ib = ufbx_matrix_mul(&cl->geometry_to_bone, &invGeometry);
                if (!hasBind[size_t(bi)]) { bind[size_t(bi)] = ib; hasBind[size_t(bi)] = true; }
                else if (MaxDifference(bind[size_t(bi)], ib) > 1e-3) ++mismatches;
            }
    }
    if (mismatches)
        std::fprintf(stderr, "Fire2DMeshc: warning: %zu clusters bind the same bone differently "
                             "in different meshes (the first binding is used)\n", mismatches);

    double restDeviation = 0.0;
    size_t restMoved = 0;
    for (size_t i = 0; i < order.size(); ++i) {
        if (!hasBind[i]) bind[i] = ufbx_matrix_invert(&order[i]->node_to_world);
        const ufbx_matrix skinAtRest = ufbx_matrix_mul(&order[i]->node_to_world, &bind[i]);
        const double d = DeviationFromIdentity(skinAtRest);
        restDeviation = std::max(restDeviation, d);
        if (d > 1e-3) {
            ++restMoved;
            if (verbose)
                std::printf("  bone %s: rest pose differs from the bind pose by %.4f\n",
                            out.bones[i].name.c_str(), d);
        }

        float* m = out.bones[i].inverseBind;   // по столбцам, перенос * scale
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 3; ++r)
                m[c * 4 + r] = float(bind[i].cols[c].v[r]) * (c == 3 ? scale : 1.0f);
            m[c * 4 + 3] = c == 3 ? 1.0f : 0.0f;
        }
    }
    if (restMoved)
        std::fprintf(stderr, "Fire2DMeshc: warning: %zu bones are not in their bind pose "
                             "(max deviation %.4f) - the rest pose deforms the mesh\n",
                     restMoved, restDeviation);
    if (verbose) {
        std::printf("  skeleton: %zu bones (%zu skinned), %zu root(s), rest == bind within %.2g\n",
                    order.size(), used.size(), roots.size(), restDeviation);
        for (size_t i = 0; i < order.size(); ++i) {
            int depth = 0;
            for (int p = out.bones[i].parent; p >= 0; p = out.bones[size_t(p)].parent) ++depth;
            std::printf("    %*s%s\n", depth * 2, "", out.bones[i].name.c_str());
        }
    }
    return true;
}

void UfbxSkeleton::VertexWeights(const ufbx_node* meshNode, uint32_t vertex, ImportVertex& v) const {
    const ufbx_mesh* mesh = meshNode->mesh;
    float sum = 0.0f;
    int   k   = 0;
    if (mesh->skin_deformers.count > 0) {
        const ufbx_skin_deformer* skin = mesh->skin_deformers.data[0];
        if (vertex < skin->vertices.count) {
            const ufbx_skin_vertex sv = skin->vertices.data[vertex];
            // Веса ufbx уже по убыванию - берём четыре старших.
            for (uint32_t j = 0; j < sv.num_weights && k < 4; ++j) {
                const ufbx_skin_weight w = skin->weights.data[sv.weight_begin + j];
                const int bi = BoneOf(skin->clusters.data[w.cluster_index]->bone_node);
                if (bi < 0 || !(w.weight > 0.0)) continue;
                v.bones[k]   = uint16_t(bi);
                v.weights[k] = float(w.weight);
                sum += v.weights[k];
                ++k;
            }
        }
    }
    if (sum > 0.0f) {
        for (int i = 0; i < k; ++i) v.weights[i] /= sum;
        return;
    }
    for (int i = 0; i < 4; ++i) { v.bones[i] = 0; v.weights[i] = 0.0f; }
    if (const int rb = RigidBoneOf(meshNode); rb >= 0) { v.bones[0] = uint16_t(rb); v.weights[0] = 1.0f; }
}

void ImportUfbxBlendShapes(const ufbx_node* meshNode, uint32_t pointBase,
                           const ImportOptions& opts, ImportScene& out,
                           std::unordered_map<std::string, int>& byName) {
    constexpr float kMinOffset = 1e-5f;    // м
    constexpr float kMinNormal = 1e-4f;
    const ufbx_mesh*  mesh       = meshNode->mesh;
    const ufbx_matrix toWorld    = meshNode->geometry_to_world;
    const ufbx_matrix forNormals = ufbx_matrix_for_normals(&toWorld);
    for (const ufbx_blend_deformer* deformer : mesh->blend_deformers) {
        for (const ufbx_blend_channel* channel : deformer->channels) {
            const ufbx_blend_shape* shape = channel->target_shape;
            if (!shape && channel->keyframes.count > 0)
                shape = channel->keyframes.data[channel->keyframes.count - 1].shape;
            if (!shape) continue;
            const std::string name = channel->name.length ? Str(channel->name) : Str(shape->name);
            if (std::any_of(opts.excludeShapes.begin(), opts.excludeShapes.end(),
                            [&](const std::string& p) { return MatchesPattern(name, p); }))
                continue;
            if (opts.verbose && channel->keyframes.count > 1)
                std::printf("  blend shape '%s': %zu in-between targets ignored\n",
                            name.c_str(), channel->keyframes.count - 1);

            const auto [it, inserted] = byName.try_emplace(name, int(out.blendShapes.size()));
            if (inserted) out.blendShapes.push_back({ name, {} });
            auto& deltas = out.blendShapes[size_t(it->second)].deltas;

            for (size_t k = 0; k < shape->num_offsets; ++k) {
                const uint32_t vi = shape->offset_vertices.data[k];
                if (vi >= mesh->num_vertices) continue;
                ufbx_vec3 d = shape->position_offsets.data[k];
                if (k < shape->offset_weights.count) {
                    const ufbx_real w = shape->offset_weights.data[k];
                    d.x *= w; d.y *= w; d.z *= w;
                }
                const ufbx_vec3 p = ufbx_transform_direction(&toWorld, d);
                ufbx_vec3 n = { 0, 0, 0 };
                if (k < shape->normal_offsets.count)
                    n = ufbx_transform_direction(&forNormals, shape->normal_offsets.data[k]);
                ImportBlendShapeDelta delta;
                delta.point = pointBase + vi;
                for (int c = 0; c < 3; ++c) {
                    delta.position[c] = float(p.v[c]) * opts.scale;
                    delta.normal[c]   = float(n.v[c]);
                }
                const float len2 = delta.position[0] * delta.position[0] + delta.position[1] * delta.position[1]
                                 + delta.position[2] * delta.position[2];
                const float nrm2 = delta.normal[0] * delta.normal[0] + delta.normal[1] * delta.normal[1]
                                 + delta.normal[2] * delta.normal[2];
                if (len2 < kMinOffset * kMinOffset && nrm2 < kMinNormal * kMinNormal) continue;
                deltas.push_back(delta);
            }
        }
    }
}

} // namespace Fire2D::Meshc
