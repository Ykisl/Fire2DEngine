#include "Fire2D/Graphics/ShadowCascades.h"

#include "Fire2D/Graphics/BaseCamera.h"

#include <algorithm>
#include <cmath>

namespace Fire2D::Graphics {

namespace {

int ClampCascadeCount(int n) {
    if (n >= 4) return 4;
    if (n >= 2) return 2;
    return 1;
}

// Тексели запаса по краю плитки: сдвиг центра к сетке (до 1.42) + фильтр 3x3
// (1 тексель) + билинейная выборка (1) - с округлением вверх.
constexpr float kMarginTexels = 4.0f;

} // namespace

int ComputeShadowCascades(const BaseCamera& camera, const Math::Quat& lightRotation,
                          const ShadowCascadeSettings& settings,
                          std::span<ShadowCascade, kMaxShadowCascades> out) {
    const int   count = ClampCascadeCount(settings.cascadeCount);
    const float res   = float(std::max<uint32_t>(settings.resolution, 64u));
    const bool  persp = camera.projectionType == BaseCamera::ProjectionType::Perspective;

    // Ортокамера видит от себя; перспективная - с ближней плоскости.
    const float nearest = persp ? std::max(camera.nearClipPlane, 0.0f) : 0.0f;
    const float maxDist = std::max(settings.shadowDistance, nearest + 1e-3f);

    // Границы срезов: доли shadowDistance (2 каскада - первая, 4 - три).
    float bounds[kMaxShadowCascades + 1];
    bounds[0] = nearest;
    for (int i = 1; i < count; ++i) {
        const float split = count == 2 ? settings.splits[0] : settings.splits[i - 1];
        bounds[i] = std::clamp(split * maxDist, bounds[i - 1], maxDist);
    }
    bounds[count] = maxDist;

    // Поперечный размер среза на дистанции d: d * k (перспектива) или
    // постоянный h (орто). k^2 = tan^2(fov/2) * (1 + aspect^2) - полудиагональ.
    const float aspect = camera.Aspect();
    const float tanHalf = std::tan(camera.fov * 0.5f);
    const float k2 = tanHalf * tanHalf * (1.0f + aspect * aspect);
    const float orthoHalfH = camera.ViewSize() * 0.5f / std::max(camera.zoom, 1e-6f);
    const float ortho2 = orthoHalfH * orthoHalfH * (1.0f + aspect * aspect);

    const Math::Vec3 camPos = camera.Position();
    const Math::Vec3 camFwd = camera.Forward();
    const Math::Quat toLight = lightRotation.Conjugate();

    for (int i = 0; i < count; ++i) {
        const float n = bounds[i], f = bounds[i + 1];
        float c, r2;
        if (persp) {
            // Центр на оси взгляда, равноудалённый от колец ближних и дальних
            // углов: c = (1 + k^2)(n + f) / 2; дальше f - кольцо дальних углов
            // охватывает всё (сфера с центром в f).
            c = (1.0f + k2) * (n + f) * 0.5f;
            if (c > f) {
                c  = f;
                r2 = std::max((f - n) * (f - n) + n * n * k2, f * f * k2);
            } else {
                r2 = (c - n) * (c - n) + n * n * k2;
            }
        } else {
            c  = (n + f) * 0.5f;
            r2 = (f - n) * (f - n) * 0.25f + ortho2;
        }
        const float sliceRadius = std::sqrt(std::max(r2, 1e-8f));

        // Половина стороны ортокамеры - срез + запас: texel = 2 * half / res,
        // half = slice + margin * texel.
        const float texel = 2.0f * sliceRadius / std::max(res - 2.0f * kMarginTexels, 1.0f);
        const float half  = sliceRadius + kMarginTexels * texel;

        // Центр - к целым текселям в плоскости света (xy пространства света).
        const Math::Vec3 center = camPos + camFwd * c;
        Math::Vec3 lc = toLight * center;
        lc.x = std::floor(lc.x / texel + 0.5f) * texel;
        lc.y = std::floor(lc.y / texel + 0.5f) * texel;

        ShadowCascade& sc = out[size_t(i)];
        sc.center       = lightRotation * lc;
        sc.halfSize     = half;
        sc.texelSize    = texel;
        sc.selectRadius = half - 2.5f * texel;   // >= срез + сдвиг к сетке
        sc.nearDistance = n;
        sc.farDistance  = f;
    }
    return count;
}

ShadowAtlasLayout MakeShadowAtlasLayout(int cascadeCount, uint32_t tileResolution) {
    ShadowAtlasLayout l;
    const int n = ClampCascadeCount(cascadeCount);
    l.columns = n >= 2 ? 2 : 1;
    l.rows    = n >= 4 ? 2 : 1;
    l.tile    = tileResolution;
    return l;
}

RHI::Viewport ShadowAtlasLayout::TileViewport(int cascade) const {
    const uint32_t col = uint32_t(cascade) % columns;
    const uint32_t row = uint32_t(cascade) / columns;
    return { int32_t(col * tile), int32_t(row * tile), int32_t(tile), int32_t(tile) };
}

Math::Mat4 ShadowAtlasLayout::ClipToAtlas(int cascade, bool clipZeroToOne) const {
    const float sx = 1.0f / float(columns), sy = 1.0f / float(rows);
    const float ox = float(uint32_t(cascade) % columns) * sx;
    const float oy = float(uint32_t(cascade) / columns) * sy;
    Math::Mat4 m;   // Identity
    m(0, 0) = 0.5f * sx;  m(3, 0) = 0.5f * sx + ox;   // u = (x * 0.5 + 0.5) * sx + ox
    m(1, 1) = 0.5f * sy;  m(3, 1) = 0.5f * sy + oy;   // v - так же, снизу вверх
    if (!clipZeroToOne) { m(2, 2) = 0.5f; m(3, 2) = 0.5f; }   // GL: z [-1,1] -> [0,1]
    return m;
}

} // namespace Fire2D::Graphics
