#include "Fire2D/Graphics/HDRColor.h"

#include "Fire2D/Graphics/ColorPipeline.h"

#include <algorithm>
#include <cmath>

namespace Fire2D {

float HDRColor::Scale() const { return std::exp2(intensity); }

Color HDRColor::ToRender() const {
    const Color base = Graphics::ColorPipeline::ToRender(color);
    const float k = Scale();
    return { base.r * k, base.g * k, base.b * k, base.a };
}

Color HDRColor::Value() const {
    const float k = Scale();
    return { color.r * k, color.g * k, color.b * k, color.a };
}

HDRColor HDRColor::FromLinear(Color linear) {
    const float peak = std::max({ linear.r, linear.g, linear.b });
    float stops = 0.0f;
    if (peak > 1.0f) stops = std::log2(peak);
    const float k = std::exp2(-stops);
    const Color base{ std::clamp(linear.r * k, 0.0f, 1.0f), std::clamp(linear.g * k, 0.0f, 1.0f),
                      std::clamp(linear.b * k, 0.0f, 1.0f), linear.a };
    return { LinearToSrgb(base), stops };
}

} // namespace Fire2D
