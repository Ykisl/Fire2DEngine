#include "Fire2D/Audio/Spatializer/PanSpatializer.h"

#include "Fire2D/Audio/ListenerState.h"
#include "Fire2D/Audio/RolloffCurve.h"
#include "Fire2D/Audio/VoiceSpatial.h"
#include "Fire2D/Math/Vec3.h"

#include <algorithm>
#include <cmath>

namespace Fire2D {

namespace {

// Equal-power пан из pan[-1..1] -> (L,R). center (pan=0) -> (~0.707, ~0.707):
// L^2 + R^2 == 1 на любом пане (постоянная мощность).
void EqualPowerPan(float pan, float& L, float& R) {
    constexpr float kHalfPi = 1.57079632679489662f;
    const float a = (std::clamp(pan, -1.0f, 1.0f) * 0.5f + 0.5f) * kHalfPi; // [0, pi/2]
    L = std::cos(a);
    R = std::sin(a);
}

// Множитель затухания по дистанции для текущего rolloff-режима.
float Attenuation(const VoiceSpatial& s, float distance) {
    const float mn = s.minDistance;
    const float mx = s.maxDistance > mn ? s.maxDistance : mn + 1e-4f;

    if (distance <= mn) return 1.0f;

    if (distance >= mx) {
        // За maxDistance громкость замирает на значении в maxDistance (Unity).
        switch (s.rolloffMode) {
            case AudioRolloffMode::Linear:      return 0.0f;
            case AudioRolloffMode::Logarithmic: return mn / mx;
            case AudioRolloffMode::Custom:      return s.rolloffCurve ? s.rolloffCurve->Evaluate(1.0f) : 1.0f;
        }
        return 0.0f;
    }

    switch (s.rolloffMode) {
        case AudioRolloffMode::Linear:
            return 1.0f - (distance - mn) / (mx - mn);  // 1 в min, 0 в max
        case AudioRolloffMode::Logarithmic:
            return mn / distance;                        // Unity log: ~min/dist
        case AudioRolloffMode::Custom: {
            const float t = (distance - mn) / (mx - mn);
            return s.rolloffCurve ? s.rolloffCurve->Evaluate(t) : 1.0f;
        }
    }
    return 1.0f;
}

} // namespace

void PanSpatializer::ComputeGains(const VoiceSpatial& s, const ListenerState& l,
                                  float& g2L, float& g2R,
                                  float& g3L, float& g3R) const {
    // --- 2D-доля: panStereo, линейный, центр = 0 dB (как legacy one-shot) ---
    const float p = std::clamp(s.panStereo, -1.0f, 1.0f);
    g2L = p <= 0.0f ? 1.0f : (1.0f - p);
    g2R = p >= 0.0f ? 1.0f : (1.0f + p);

    // --- 3D-доля: equal-power пан по направлению * затухание ----------------
    if (!l.valid) {
        // Нет listener'а -> центр без затухания (слышно, но не позиционировано).
        EqualPowerPan(0.0f, g3L, g3R);
        return;
    }

    const Math::Vec3 dir = s.position - l.position;
    const float dist = Math::Length(dir);

    float pan3d = 0.0f;  // источник на listener'е -> центр
    if (dist > 1e-4f) {
        const Math::Vec3 nd = dir * (1.0f / dist);
        pan3d = std::clamp(Math::Dot(nd, l.right), -1.0f, 1.0f);
    }

    EqualPowerPan(pan3d, g3L, g3R);
    const float atten = Attenuation(s, dist);
    g3L *= atten;
    g3R *= atten;
}

} // namespace Fire2D
