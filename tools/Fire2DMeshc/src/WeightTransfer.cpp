// Перенос весов скина с поверхности одного меша на вершины другого (одежда
// по коже) - см. WeightTransfer в ImportScene.h.

#include "ImportScene.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>
#include <vector>

namespace Fire2D::Meshc {

namespace {

struct V3 { float x, y, z; };
V3    Sub(V3 a, V3 b)   { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
float Dot(V3 a, V3 b)   { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3    Pos(const ImportVertex& v) { return { v.position[0], v.position[1], v.position[2] }; }

struct SourceTriangle {
    const ImportVertex* v[3];
    V3 lo, hi;   // AABB - быстрый отказ
};

// Ближайшая точка треугольника (Ericson, Real-Time Collision Detection 5.1.5):
// барицентрические координаты по вершинам a, b, c.
void ClosestBarycentric(V3 p, V3 a, V3 b, V3 c, float bary[3]) {
    const V3 ab = Sub(b, a), ac = Sub(c, a), ap = Sub(p, a);
    const float d1 = Dot(ab, ap), d2 = Dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) { bary[0] = 1; bary[1] = 0; bary[2] = 0; return; }
    const V3 bp = Sub(p, b);
    const float d3 = Dot(ab, bp), d4 = Dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) { bary[0] = 0; bary[1] = 1; bary[2] = 0; return; }
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
        const float t = d1 / (d1 - d3);
        bary[0] = 1 - t; bary[1] = t; bary[2] = 0; return;
    }
    const V3 cp = Sub(p, c);
    const float d5 = Dot(ab, cp), d6 = Dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) { bary[0] = 0; bary[1] = 0; bary[2] = 1; return; }
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
        const float t = d2 / (d2 - d6);
        bary[0] = 1 - t; bary[1] = 0; bary[2] = t; return;
    }
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
        const float t = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        bary[0] = 0; bary[1] = 1 - t; bary[2] = t; return;
    }
    const float denom = 1.0f / (va + vb + vc);
    bary[1] = vb * denom;
    bary[2] = vc * denom;
    bary[0] = 1.0f - bary[1] - bary[2];
}

std::vector<const ImportMesh*> MatchMeshes(const ImportScene& scene, const std::string& pattern) {
    std::vector<const ImportMesh*> out;
    for (const ImportMesh& m : scene.meshes)
        if (MatchesPattern(m.name, pattern)) out.push_back(&m);
    return out;
}

bool InMeshes(uint32_t point, const std::vector<const ImportMesh*>& meshes) {
    for (const ImportMesh* m : meshes)
        if (point >= m->firstPoint && point < m->firstPoint + m->pointCount) return true;
    return false;
}

// Итог для точки: новые веса (applied) или причина оставить свои.
struct Result {
    enum Kind { Applied, OwnBones, TooFar } kind = TooFar;
    uint16_t bones[4]   = { 0, 0, 0, 0 };
    float    weights[4] = { 0, 0, 0, 0 };
};

Result Transfer(const ImportVertex& v, const std::vector<SourceTriangle>& source,
                const std::vector<bool>& sourceBone, float maxDistance) {
    Result r;
    float total = 0.0f, onSource = 0.0f;
    for (int k = 0; k < 4; ++k) {
        total += v.weights[k];
        if (v.weights[k] > 0.0f && v.bones[k] < sourceBone.size() && sourceBone[v.bones[k]])
            onSource += v.weights[k];
    }
    if (total > 0.0f && onSource < 0.5f * total) { r.kind = Result::OwnBones; return r; }

    const V3 p = Pos(v);
    float best = maxDistance * maxDistance;
    const SourceTriangle* bestTri = nullptr;
    float bestBary[3] = { 1, 0, 0 };
    for (const SourceTriangle& t : source) {
        if (p.x < t.lo.x - maxDistance || p.x > t.hi.x + maxDistance ||
            p.y < t.lo.y - maxDistance || p.y > t.hi.y + maxDistance ||
            p.z < t.lo.z - maxDistance || p.z > t.hi.z + maxDistance) continue;
        float bary[3];
        const V3 a = Pos(*t.v[0]), b = Pos(*t.v[1]), c = Pos(*t.v[2]);
        ClosestBarycentric(p, a, b, c, bary);
        const V3 q{ a.x * bary[0] + b.x * bary[1] + c.x * bary[2],
                    a.y * bary[0] + b.y * bary[1] + c.y * bary[2],
                    a.z * bary[0] + b.z * bary[1] + c.z * bary[2] };
        const V3 d = Sub(p, q);
        const float dist2 = Dot(d, d);
        if (dist2 <= best) {
            best = dist2;
            bestTri = &t;
            std::copy(bary, bary + 3, bestBary);
        }
    }
    if (!bestTri) { r.kind = Result::TooFar; return r; }

    // Веса трёх вершин, смешанные барицентрически; 4 крупнейших, сумма 1.
    std::vector<std::pair<uint16_t, float>> acc;
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 4; ++k) {
            const float w = bestTri->v[i]->weights[k] * bestBary[i];
            if (w <= 0.0f) continue;
            const uint16_t b = bestTri->v[i]->bones[k];
            auto it = std::find_if(acc.begin(), acc.end(), [&](const auto& e) { return e.first == b; });
            if (it != acc.end()) it->second += w;
            else acc.emplace_back(b, w);
        }
    std::sort(acc.begin(), acc.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    if (acc.size() > 4) acc.resize(4);
    float sum = 0.0f;
    for (const auto& e : acc) sum += e.second;
    if (sum <= 0.0f) { r.kind = Result::TooFar; return r; }   // кожа без весов - нечего переносить
    r.kind = Result::Applied;
    for (size_t k = 0; k < acc.size(); ++k) {
        r.bones[k]   = acc[k].first;
        r.weights[k] = acc[k].second / sum;
    }
    return r;
}

} // namespace

bool WeightTransfer::Parse(const std::string& text, WeightTransfer& out) {
    const size_t eq = text.find('=');
    if (eq == std::string::npos || eq == 0 || eq + 1 >= text.size()) return false;
    out.mesh = text.substr(0, eq);
    std::string rest = text.substr(eq + 1);
    const size_t comma = rest.find(',');
    if (comma != std::string::npos) {
        const std::string dist = rest.substr(comma + 1);
        char* end = nullptr;
        out.maxDistance = std::strtof(dist.c_str(), &end);
        if (dist.empty() || *end != '\0' || !(out.maxDistance > 0.0f)) return false;
        rest = rest.substr(0, comma);
    }
    out.source = rest;
    return !out.source.empty();
}

bool TransferWeights(const ImportOptions& opts, ImportScene& scene) {
    if (opts.weightTransfers.empty()) return true;
    if (scene.bones.empty() || scene.meshes.empty()) {
        std::fprintf(stderr, "Fire2DMeshc: --weights-from needs a skinned FBX model\n");
        return false;
    }
    for (const WeightTransfer& rule : opts.weightTransfers) {
        const auto targets = MatchMeshes(scene, rule.mesh);
        const auto sources = MatchMeshes(scene, rule.source);
        if (targets.empty() || sources.empty()) {
            std::fprintf(stderr, "Fire2DMeshc: --weights-from %s=%s: '%s' matches no imported mesh\n",
                         rule.mesh.c_str(), rule.source.c_str(),
                         (targets.empty() ? rule.mesh : rule.source).c_str());
            return false;
        }

        // Поверхность источника и его кости.
        std::vector<SourceTriangle> source;
        std::vector<bool> sourceBone(scene.bones.size(), false);
        for (const auto& tris : scene.triangles)
            for (size_t i = 0; i + 2 < tris.size(); i += 3) {
                if (!InMeshes(tris[i].point, sources)) continue;
                SourceTriangle t{ { &tris[i], &tris[i + 1], &tris[i + 2] }, Pos(tris[i]), Pos(tris[i]) };
                for (const ImportVertex* v : t.v) {
                    const V3 p = Pos(*v);
                    t.lo = { std::min(t.lo.x, p.x), std::min(t.lo.y, p.y), std::min(t.lo.z, p.z) };
                    t.hi = { std::max(t.hi.x, p.x), std::max(t.hi.y, p.y), std::max(t.hi.z, p.z) };
                    for (int k = 0; k < 4; ++k)
                        if (v->weights[k] > 0.0f && v->bones[k] < sourceBone.size()) sourceBone[v->bones[k]] = true;
                }
                source.push_back(t);
            }

        // Точки цели (у точки несколько копий-углов треугольников - итог один).
        std::unordered_map<uint32_t, Result> done;
        size_t applied = 0, ownBones = 0, tooFar = 0;
        for (auto& tris : scene.triangles)
            for (ImportVertex& v : tris) {
                if (!InMeshes(v.point, targets)) continue;
                auto it = done.find(v.point);
                if (it == done.end()) {
                    it = done.emplace(v.point, Transfer(v, source, sourceBone, rule.maxDistance)).first;
                    if (it->second.kind == Result::Applied)       ++applied;
                    else if (it->second.kind == Result::OwnBones) ++ownBones;
                    else                                          ++tooFar;
                }
                if (it->second.kind != Result::Applied) continue;
                std::copy(it->second.bones, it->second.bones + 4, v.bones);
                std::copy(it->second.weights, it->second.weights + 4, v.weights);
            }
        if (opts.verbose || applied == 0)
            std::printf("  %sweights %s <- %s: %zu of %zu points (%zu on own bones, %zu farther than %g m)\n",
                        applied == 0 ? "warning: " : "", rule.mesh.c_str(), rule.source.c_str(),
                        applied, applied + ownBones + tooFar, ownBones, tooFar, double(rule.maxDistance));
    }
    return true;
}

} // namespace Fire2D::Meshc
