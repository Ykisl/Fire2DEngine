#pragma once
#include "Fire2D/Graphics/LightConstants.h"
#include "Fire2D/IO/Texture/TextureData.h"
#include "Fire2D/Math/Vec3.h"
#include <memory>
#include <vector>

namespace Fire2D {
struct RenderSettings;
namespace Graphics {
class Texture;

// Bounded snapshot of the linear source taken during SH integration. The
// derived textures are shared by all cameras referencing this environment.
class FIRE2D_EXPORT ReflectionProbe {
public:
    ReflectionProbe(unsigned w,unsigned h) : width(w),height(h),pixels(size_t(w)*h) {}
    void Set(unsigned x,unsigned y,Math::Vec3 rgb) { pixels[size_t(y)*width+x]=rgb; }
    IO::TextureData Prefilter(bool high) const;
    static IO::TextureData IntegrateBRDF();
    bool Prepare(bool high);
    unsigned Resolution(bool high) const;
    std::shared_ptr<Texture> maps[2],brdf;
private:
    unsigned width,height;
    std::vector<Math::Vec3> pixels;
};

// Scope global bindings to one scene render, including nested preview draws.
class ReflectionBinding {
public:
    void Bind(const RenderSettings& settings,LightConstantsLayout& constants);
    ~ReflectionBinding();
private:
    std::shared_ptr<Texture> previousMap,previousBrdf;
    bool bound=false;
};
}
}
