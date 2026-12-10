#include "Fire2D/UI/NineSlice.h"

#include <algorithm>

namespace Fire2D::UI {

NineSlicePatches MakeNineSlicePatches(Math::Rect target, Math::Rect uv,
                                      Math::Vec2 sourcePixels, Math::Vec4 border,
                                      float borderScale, bool fillCenter) {
    NineSlicePatches patches{};
    if (target.width <= 0.0f || target.height <= 0.0f) return patches;

    const float left = std::max(0.0f, border.x);
    const float bottom = std::max(0.0f, border.y);
    const float right = std::max(0.0f, border.z);
    const float top = std::max(0.0f, border.w);
    borderScale = std::max(0.0001f, borderScale);

    float targetFit = 1.0f;
    if (left + right > 0.0f) targetFit = std::min(targetFit, target.width / (left + right));
    if (bottom + top > 0.0f) targetFit = std::min(targetFit, target.height / (bottom + top));
    const float scale = borderScale * std::min(1.0f, targetFit);

    const float tx[] = {
        target.x,
        target.x + left * scale,
        target.x + target.width - right * scale,
        target.x + target.width,
    };
    const float ty[] = {
        target.y,
        target.y + bottom * scale,
        target.y + target.height - top * scale,
        target.y + target.height,
    };

    const float sourceW = std::max(1.0f, sourcePixels.x);
    const float sourceH = std::max(1.0f, sourcePixels.y);
    float sourceFit = 1.0f;
    if (left + right > 0.0f) sourceFit = std::min(sourceFit, sourceW / (left + right));
    if (bottom + top > 0.0f) sourceFit = std::min(sourceFit, sourceH / (bottom + top));

    const float ux[] = {
        uv.x,
        uv.x + uv.width * left * sourceFit / sourceW,
        uv.x + uv.width - uv.width * right * sourceFit / sourceW,
        uv.x + uv.width,
    };
    const float uy[] = {
        uv.y,
        uv.y + uv.height * top * sourceFit / sourceH,
        uv.y + uv.height - uv.height * bottom * sourceFit / sourceH,
        uv.y + uv.height,
    };

    for (std::size_t row = 0; row < 3; ++row) {
        const std::size_t sourceRow = 2 - row;
        for (std::size_t column = 0; column < 3; ++column) {
            const std::size_t index = row * 3 + column;
            patches[index].target = {
                tx[column], ty[row], tx[column + 1] - tx[column], ty[row + 1] - ty[row]
            };
            patches[index].uv = {
                ux[column], uy[sourceRow], ux[column + 1] - ux[column],
                uy[sourceRow + 1] - uy[sourceRow]
            };
        }
    }
    if (!fillCenter) patches[4] = {};
    return patches;
}

} // namespace Fire2D::UI
