#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/Math/Vec2.h"
#include "Fire2D/Math/Vec4.h"

#include <array>

namespace Fire2D::UI {

struct NineSlicePatch {
    Math::Rect target;
    Math::Rect uv;
};

using NineSlicePatches = std::array<NineSlicePatch, 9>;

FIRE2D_EXPORT NineSlicePatches MakeNineSlicePatches(
    Math::Rect target, Math::Rect uv, Math::Vec2 sourcePixels,
    Math::Vec4 border, float borderScale = 1.0f, bool fillCenter = true);

} // namespace Fire2D::UI
