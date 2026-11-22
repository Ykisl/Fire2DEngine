#include "Fire2D/Graphics/Skinning.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Fire2D::Graphics {

void ApplyBlendShape(std::span<VertexLit> vertices, std::span<const BlendShapeDelta> deltas, float weight) {
    if (weight == 0.0f) return;
    for (const BlendShapeDelta& d : deltas) {
        if (d.vertex >= vertices.size()) continue;
        VertexLit& v = vertices[d.vertex];
        v.position += d.deltaPosition * weight;
        v.normal   += d.deltaNormal * weight;
    }
}

void SkinVertices(std::span<const VertexLit> in, std::span<const BoneWeight> weights,
                  std::span<const Math::Mat4> skin, std::span<VertexLit> out, Math::Bounds* bounds) {
    const size_t n = std::min({ in.size(), out.size(), weights.size() });
    const size_t boneCount = skin.size();
    constexpr float kMax = std::numeric_limits<float>::max();
    Math::Vec3 mn{ kMax, kMax, kMax }, mx{ -kMax, -kMax, -kMax };

    for (size_t i = 0; i < n; ++i) {
        const VertexLit&  src = in[i];
        const BoneWeight& bw  = weights[i];
        VertexLit&        dst = out[i];
        dst = src;

        // Смесь матриц 3x4 (последняя строка у аффинных - 0 0 0 1).
        float m[12] = {};
        float total = 0.0f;
        for (int k = 0; k < 4; ++k) {
            const float w = bw.weight[k];
            if (w <= 0.0f || bw.boneIndex[k] >= boneCount) continue;
            const float* s = skin[bw.boneIndex[k]].m;
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 3; ++r) m[c * 3 + r] += s[c * 4 + r] * w;
            total += w;
        }
        if (total > 0.0f) {
            const Math::Vec3 p = src.position, nr = src.normal;
            dst.position = { m[0] * p.x + m[3] * p.y + m[6] * p.z + m[9],
                             m[1] * p.x + m[4] * p.y + m[7] * p.z + m[10],
                             m[2] * p.x + m[5] * p.y + m[8] * p.z + m[11] };
            Math::Vec3 nn{ m[0] * nr.x + m[3] * nr.y + m[6] * nr.z,
                           m[1] * nr.x + m[4] * nr.y + m[7] * nr.z,
                           m[2] * nr.x + m[5] * nr.y + m[8] * nr.z };
            const float len = std::sqrt(nn.x * nn.x + nn.y * nn.y + nn.z * nn.z);
            dst.normal = len > 1e-12f ? nn * (1.0f / len) : src.normal;
            // Тангент - направление по поверхности: той же матрицей (знак w - как был).
            const Math::Vec4 t = src.tangent;
            Math::Vec3 tt{ m[0] * t.x + m[3] * t.y + m[6] * t.z,
                           m[1] * t.x + m[4] * t.y + m[7] * t.z,
                           m[2] * t.x + m[5] * t.y + m[8] * t.z };
            const float tl = std::sqrt(tt.x * tt.x + tt.y * tt.y + tt.z * tt.z);
            if (tl > 1e-12f) dst.tangent = { tt.x / tl, tt.y / tl, tt.z / tl, t.w };
        }
        const Math::Vec3 p = dst.position;
        mn = { std::min(mn.x, p.x), std::min(mn.y, p.y), std::min(mn.z, p.z) };
        mx = { std::max(mx.x, p.x), std::max(mx.y, p.y), std::max(mx.z, p.z) };
    }
    if (bounds) *bounds = n ? Math::Bounds::FromMinMax(mn, mx) : Math::Bounds{};
}

} // namespace Fire2D::Graphics
