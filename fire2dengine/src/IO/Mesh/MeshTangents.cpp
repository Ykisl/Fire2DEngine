// MikkTSpace - своя реализация алгоритма M. Mikkelsen ("Simulation of Wrinkled Surfaces
// Revisited", 2008) с порогом угла по умолчанию (одна касательная на группу углов):
//   1. углы с одинаковыми позицией, нормалью и UV - одна вершина;
//   2. треугольник, у которого совпали позиции двух вершин, - вырожденный (берёт тангент
//      той же вершины у нормального треугольника);
//   3. на треугольнике - направления роста s и t (единичные, со знаком ориентации
//      развёртки) и ориентация: площадь в UV > 0 - не зеркальная; площадь 0 - треугольник
//      "примыкает к любой группе" и сам в касательную не вкладывается;
//   4. группа - углы одной вершины, связанные общими рёбрами, с одной ориентацией
//      (зеркальные половины развёртки - разные группы, у них разный знак битангента);
//   5. касательная группы - сумма направлений s её треугольников, каждое спроецировано на
//      плоскость нормали и взвешено углом треугольника при вершине, нормированная.

#include "Fire2D/IO/Mesh/MeshTangents.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <unordered_map>
#include <vector>

namespace Fire2D::IO {

namespace {

using Math::Vec2;
using Math::Vec3;
using Math::Vec4;

constexpr float kTiny = std::numeric_limits<float>::min();

bool NotZero(float x) { return std::fabs(x) > kTiny; }
bool NotZero(Vec3 v)  { return NotZero(v.x) || NotZero(v.y) || NotZero(v.z); }

// Ключ сварки - точные значения (-0 и +0 - одно).
struct WeldKey {
    float f[8];
    bool operator==(const WeldKey& o) const { return std::memcmp(f, o.f, sizeof f) == 0; }
};
struct WeldHash {
    size_t operator()(const WeldKey& k) const {
        uint64_t h = 1469598103934665603ull;   // FNV-1a
        const auto* p = reinterpret_cast<const uint8_t*>(k.f);
        for (size_t i = 0; i < sizeof k.f; ++i) { h ^= p[i]; h *= 1099511628211ull; }
        return size_t(h);
    }
};

struct Vertex { Vec3 position, normal; Vec2 uv; };   // uv - снизу вверх

struct Triangle {
    int  v[3]        = { -1, -1, -1 };   // сваренные вершины
    Vec3 s{ 0, 0, 0 };                   // направление роста U (единичное, со знаком ориентации)
    bool orient      = false;            // развёртка не зеркальна
    bool anyGroup    = true;             // вырожден в UV - примыкает к любой группе
    int  neighbor[3] = { -1, -1, -1 };   // через ребро (i, i+1)
    int  group[3]    = { -1, -1, -1 };
};

struct Group {
    int              vertex;
    bool             orient;
    std::vector<int> triangles;
};

class Builder {
public:
    Builder(std::span<const Vec3> positions, std::span<const Vec3> normals, std::span<const Vec2> uvs)
        : m_Positions(positions), m_Normals(normals), m_Uvs(uvs) {}

    void Run(std::span<Vec4> out) {
        Weld();
        std::vector<int> good;   // невырожденные, в исходном порядке
        for (size_t t = 0; t < m_Tris.size(); ++t) {
            Triangle& tri = m_Tris[t];
            const Vec3 a = m_Verts[tri.v[0]].position, b = m_Verts[tri.v[1]].position,
                       c = m_Verts[tri.v[2]].position;
            if (a == b || a == c || b == c) continue;
            InitTriangle(tri);
            good.push_back(int(t));
        }
        BuildNeighbors(good);
        for (int t : good)
            for (int i = 0; i < 3; ++i) {
                Triangle& tri = m_Tris[t];
                if (tri.anyGroup || tri.group[i] >= 0) continue;
                const int g = int(m_Groups.size());
                m_Groups.push_back({ tri.v[i], tri.orient, {} });
                AddToGroup(t, i, g);
                if (tri.neighbor[i] >= 0)           Assign(tri.neighbor[i], g);
                if (tri.neighbor[(i + 2) % 3] >= 0) Assign(tri.neighbor[(i + 2) % 3], g);
            }

        std::vector<Vec3> groupTangent(m_Groups.size());
        for (size_t g = 0; g < m_Groups.size(); ++g) groupTangent[g] = Evaluate(m_Groups[g]);

        // Угол без группы (треугольник с UV-площадью 0 вдали от нормальных) - как у
        // эталона: (1, 0, 0), знак -1.
        auto cornerOf = [&](int t, int i) -> Vec4 {
            const int g = m_Tris[t].group[i];
            if (g < 0) return { 1.0f, 0.0f, 0.0f, -1.0f };
            const Vec3 s = groupTangent[size_t(g)];
            return { s.x, s.y, s.z, m_Groups[size_t(g)].orient ? 1.0f : -1.0f };
        };
        std::vector<char> isGood(m_Tris.size(), 0);
        for (int t : good) isGood[size_t(t)] = 1;
        for (size_t t = 0; t < m_Tris.size(); ++t)
            for (int i = 0; i < 3; ++i) {
                if (isGood[t]) { out[t * 3 + i] = cornerOf(int(t), i); continue; }
                // Вырожденный: первый угол нормального треугольника с той же вершиной.
                out[t * 3 + i] = { 1.0f, 0.0f, 0.0f, -1.0f };
                for (int g : good) {
                    const Triangle& src = m_Tris[size_t(g)];
                    const int k = src.v[0] == m_Tris[t].v[i] ? 0 : src.v[1] == m_Tris[t].v[i] ? 1
                                : src.v[2] == m_Tris[t].v[i] ? 2 : -1;
                    if (k >= 0) { out[t * 3 + i] = cornerOf(g, k); break; }
                }
            }
    }

private:
    void Weld() {
        std::unordered_map<WeldKey, int, WeldHash> index;
        const size_t corners = m_Positions.size();
        m_Tris.resize(corners / 3);
        for (size_t c = 0; c < corners; ++c) {
            const Vec3 p = m_Positions[c], n = m_Normals[c];
            const Vec2 uv{ m_Uvs[c].x, 1.0f - m_Uvs[c].y };   // движок - сверху вниз, MikkTSpace - снизу вверх
            WeldKey key{ { p.x, p.y, p.z, n.x, n.y, n.z, uv.x, uv.y } };
            for (float& f : key.f) if (f == 0.0f) f = 0.0f;
            auto [it, inserted] = index.try_emplace(key, int(m_Verts.size()));
            if (inserted) m_Verts.push_back({ p, n, uv });
            m_Tris[c / 3].v[c % 3] = it->second;
        }
    }

    void InitTriangle(Triangle& tri) const {
        const Vertex& a = m_Verts[tri.v[0]];
        const Vertex& b = m_Verts[tri.v[1]];
        const Vertex& c = m_Verts[tri.v[2]];
        const Vec3  d1 = b.position - a.position, d2 = c.position - a.position;
        const Vec2  t21 = b.uv - a.uv, t31 = c.uv - a.uv;
        const float area = t21.x * t31.y - t21.y * t31.x;
        const Vec3  s = d1 * t31.y - d2 * t21.y;
        const Vec3  t = d2 * t21.x - d1 * t31.x;
        tri.orient = area > 0.0f;
        if (!NotZero(area)) return;
        const float sign  = tri.orient ? 1.0f : -1.0f;
        const float lenS  = Math::Length(s), lenT = Math::Length(t);
        if (NotZero(lenS)) tri.s = s * (sign / lenS);
        if (NotZero(lenS / std::fabs(area)) && NotZero(lenT / std::fabs(area))) tri.anyGroup = false;
    }

    // Соседи - треугольники с тем же ребром в обратном направлении. Ребро, общее у трёх и
    // больше треугольников (Сюзанна: грань в плоскости симметрии), спаривается как у
    // эталона: рёбра по возрастанию (меньшая вершина, большая, треугольник), каждому
    // свободному - следующий свободный с обратным направлением.
    void BuildNeighbors(const std::vector<int>& good) {
        struct Edge { int lo, hi, tri, edge; };
        std::vector<Edge> edges;
        edges.reserve(good.size() * 3);
        for (int t : good)
            for (int i = 0; i < 3; ++i) {
                const int a = m_Tris[t].v[i], b = m_Tris[t].v[(i + 1) % 3];
                edges.push_back({ std::min(a, b), std::max(a, b), t, i });
            }
        std::sort(edges.begin(), edges.end(), [](const Edge& x, const Edge& y) {
            return x.lo != y.lo ? x.lo < y.lo : x.hi != y.hi ? x.hi < y.hi : x.tri < y.tri;
        });
        for (size_t e = 0; e < edges.size(); ++e) {
            const Edge& a = edges[e];
            Triangle& ta = m_Tris[size_t(a.tri)];
            if (ta.neighbor[a.edge] >= 0) continue;
            for (size_t f = e + 1; f < edges.size() && edges[f].lo == a.lo && edges[f].hi == a.hi; ++f) {
                const Edge& b = edges[f];
                Triangle& tb = m_Tris[size_t(b.tri)];
                if (tb.neighbor[b.edge] >= 0 || tb.v[b.edge] != ta.v[(a.edge + 1) % 3]) continue;
                ta.neighbor[a.edge] = b.tri;
                tb.neighbor[b.edge] = a.tri;
                break;
            }
        }
    }

    void AddToGroup(int t, int corner, int g) {
        m_Tris[t].group[corner] = g;
        m_Groups[size_t(g)].triangles.push_back(t);
    }

    // Обход веера вокруг вершины группы по общим рёбрам.
    void Assign(int t, int g) {
        Triangle& tri = m_Tris[t];
        Group& group  = m_Groups[size_t(g)];
        const int i = tri.v[0] == group.vertex ? 0 : tri.v[1] == group.vertex ? 1
                    : tri.v[2] == group.vertex ? 2 : -1;
        if (i < 0 || tri.group[i] == g || tri.group[i] >= 0) return;
        // Треугольник без своей ориентации берёт её у первой группы, к которой примкнул.
        if (tri.anyGroup && tri.group[0] < 0 && tri.group[1] < 0 && tri.group[2] < 0)
            tri.orient = group.orient;
        if (tri.orient != group.orient) return;
        AddToGroup(t, i, g);
        if (tri.neighbor[i] >= 0)           Assign(tri.neighbor[i], g);
        if (tri.neighbor[(i + 2) % 3] >= 0) Assign(tri.neighbor[(i + 2) % 3], g);
    }

    Vec3 Evaluate(const Group& group) const {
        Vec3 sum{ 0, 0, 0 };
        for (int t : group.triangles) {
            const Triangle& tri = m_Tris[size_t(t)];
            if (tri.anyGroup) continue;
            const int i = tri.v[0] == group.vertex ? 0 : tri.v[1] == group.vertex ? 1 : 2;
            const Vec3 n = m_Verts[size_t(group.vertex)].normal;
            Vec3 s = Math::ProjectOnPlane(tri.s, n);
            if (NotZero(s)) s = Math::Normalize(s);
            const Vec3 p  = m_Verts[size_t(tri.v[i])].position;
            Vec3 e0 = Math::ProjectOnPlane(m_Verts[size_t(tri.v[(i + 2) % 3])].position - p, n);
            Vec3 e1 = Math::ProjectOnPlane(m_Verts[size_t(tri.v[(i + 1) % 3])].position - p, n);
            if (NotZero(e0)) e0 = Math::Normalize(e0);
            if (NotZero(e1)) e1 = Math::Normalize(e1);
            const float angle = std::acos(std::clamp(Math::Dot(e0, e1), -1.0f, 1.0f));
            sum += s * angle;
        }
        return NotZero(sum) ? Math::Normalize(sum) : sum;
    }

    std::span<const Vec3> m_Positions, m_Normals;
    std::span<const Vec2> m_Uvs;
    std::vector<Vertex>   m_Verts;
    std::vector<Triangle> m_Tris;
    std::vector<Group>    m_Groups;
};

// Любой единичный вектор, перпендикулярный n.
Vec3 AnyPerpendicular(Vec3 n) {
    const Vec3 a = std::fabs(n.x) < 0.9f ? Vec3{ 1, 0, 0 } : Vec3{ 0, 1, 0 };
    return Math::Normalize(Math::Cross(Math::Cross(n, a), n));
}

} // namespace

void ComputeMikkTangents(std::span<const Vec3> positions, std::span<const Vec3> normals,
                         std::span<const Vec2> uvs, std::span<Vec4> tangents) {
    const size_t corners = positions.size() - positions.size() % 3;
    if (corners == 0 || normals.size() < corners || uvs.size() < corners || tangents.size() < corners) return;
    Builder(positions.first(corners), normals.first(corners), uvs.first(corners)).Run(tangents.first(corners));
}

void RecalculateTangents(std::span<Graphics::VertexLit> vertices, std::span<const uint32_t> indices) {
    const size_t corners = indices.size() - indices.size() % 3;
    std::vector<Vec3> positions(corners), normals(corners);
    std::vector<Vec2> uvs(corners);
    std::vector<Vec4> tangents(corners);
    for (size_t i = 0; i < corners; ++i) {
        const uint32_t v = indices[i] < vertices.size() ? indices[i] : 0;
        positions[i] = vertices[v].position;
        normals[i]   = vertices[v].normal;
        uvs[i]       = vertices[v].uv;
    }
    if (corners > 0 && !vertices.empty()) ComputeMikkTangents(positions, normals, uvs, tangents);

    // Среднее углов по вершине; знак - большинством.
    std::vector<Vec3>  sum(vertices.size(), Vec3{ 0, 0, 0 });
    std::vector<float> sign(vertices.size(), 0.0f);
    for (size_t i = 0; i < corners; ++i) {
        const uint32_t v = indices[i];
        if (v >= vertices.size()) continue;
        sum[v]  += Vec3{ tangents[i].x, tangents[i].y, tangents[i].z };
        sign[v] += tangents[i].w;
    }
    for (size_t v = 0; v < vertices.size(); ++v) {
        const Vec3 n = vertices[v].normal;
        Vec3 t = Math::ProjectOnPlane(sum[v], n);
        t = Math::LengthSq(t) > 1e-12f ? Math::Normalize(t) : AnyPerpendicular(n);
        vertices[v].tangent = { t.x, t.y, t.z, sign[v] < 0.0f ? -1.0f : 1.0f };
    }
}

} // namespace Fire2D::IO
