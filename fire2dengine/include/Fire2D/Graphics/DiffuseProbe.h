#pragma once
#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Vec3.h"
#include <array>
#include <memory>

namespace Fire2D::IO { struct TextureData; }
namespace Fire2D::Graphics {

// Irradiance / pi, expressed as nine real SH basis polynomials.
// Independent of the camera, environment rotation, exposure and tint.
class ReflectionProbe;
struct FIRE2D_EXPORT DiffuseProbe {
    std::shared_ptr<ReflectionProbe> reflections;
    std::array<Math::Vec3,9> coefficients{};
    static DiffuseProbe Project(const IO::TextureData& source);
    Math::Vec3 Evaluate(Math::Vec3 unitNormal) const;
};

}
